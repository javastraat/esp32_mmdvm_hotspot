/*
 * ESP32 MMDVM Hotspot
 * Copyright (c) 2025-2026 PD2EMC and PD8JO
 *
 * Amateur Radio Non-Commercial License: free for licensed radio amateurs,
 * no commercial use without the written consent of the authors.
 * See LICENSE in the project root:
 * https://github.com/javastraat/esp32_mmdvm_hotspot
 */

/*
 * DAPNET Network Client Task — TCP transmitter protocol
 *
 * Protocol (TCP port 43434):
 *   Client → "[<software> v<ver> <callsign> <authkey>]\n"
 *   Server → "2:<hex>"  (5×)   Client → "2:<hex>:0000\n+\n"
 *   Server → "3:+<hex>"         Client → "+\n"
 *   Server → "4:<hex>"          Client → "+\n"
 *   Server → "#<ctr_hex> 6:1:<RIC_hex>:<func>:<message>"
 *   Client → "#<ctr_hex+1> +\n"
 *   (login failure: "7 Invalid credentials")
 *
 * Counter is 8-bit hex, wraps 0xFF → 0x00.
 * RIC field in page lines is hexadecimal.
 */

#include "include/config.h"
#include "src/system/net_resolve.h"   // netHostByName(): WiFi.hostByName is not task-safe (CE f78a48a)
#include "src/system/system_logger.h"
#include "src/mmdvm/mmdvm_dapnet.h"
#include <lwip/sockets.h>
#include <time.h>
#include "src/mmdvm/mmdvm_pocsag.h"
#include <WiFi.h>
#include <WiFiClient.h>
#include "src/services/service_mqtt.h"
#include "src/system/system_eth.h"
#include "src/services/system_espnow.h"
#include <new>              // placement new (message history in PSRAM)
#include <esp_heap_caps.h>
#include "src/system/psram_task.h"
#include "src/system/time_mark.h"

String jsonEscape(const String &s);          // sdcard_handlers.cpp

extern String firmwareVersion;
extern String dapnetServer;
extern uint16_t dapnetPort;
extern String dapnetNodeCs;
extern String dapnetAuthKey;
extern String userCallsign;
extern String mqttDapnetTaskTopic;
extern bool   pocsagServerEspNow;
extern bool   modePocsagEnabled;
extern bool   dapnetEnabled;

TaskHandle_t dapnetTaskHandle = nullptr;
volatile bool dapnetLoggedIn = false;

// Settings changed on the web page: drop the connection and log in again with the new
// server / callsign / key, or go idle when DAPNET (or POCSAG) was switched off. No reboot.
static volatile bool reconnectWanted = false;

// The server takes a new connection only about 40 s after the last one (seen in the logs), so each needless login costs
// pages: wait until the last save is a moment ago, then log in once, and only when the login itself changed.
static const uint32_t SETTLE_MS = 1500;
static volatile uint32_t changedMs = 0;          // timeMark of the last save, 0 = none

void dapnetRequestReconnect() { changedMs = timeMark(millis()); reconnectWanted = true; }

static bool dapnetWanted() { return modePocsagEnabled && dapnetEnabled; }

static String dapnetCallsign() {
    String cs = (dapnetNodeCs.length() > 0) ? dapnetNodeCs : userCallsign;
    cs.toUpperCase();
    return cs;
}

// All that the login uses; the same = no need to log in again
static String loginSettings() {
    return dapnetServer + "\n" + String(dapnetPort) + "\n" + dapnetCallsign() + "\n" + dapnetAuthKey;
}
static String usedLogin;                         // of the present connection (DAPNET task only)

// Something was saved, and this connection can't be kept: switched off, or another server / callsign / key
static bool mustReconnect() { return reconnectWanted && (!dapnetWanted() || loginSettings() != usedLogin); }

// Wait until nothing was saved for SETTLE_MS (not when DAPNET is switched off: log out at once)
static void waitForLastSave() {
    while (changedMs && dapnetWanted() && timeMarkWithin(changedMs, millis(), SETTLE_MS)) vTaskDelay(pdMS_TO_TICKS(50));
}

// Wait, but wake up early when the settings change
static void waitOrWake(uint32_t ms) {
    while (ms > 0 && !reconnectWanted) {
        uint32_t step = ms > 100 ? 100 : ms;
        vTaskDelay(pdMS_TO_TICKS(step));
        ms -= step;
    }
}

// ---------------------------------------------------------------------------
// Last 15 received DAPNET message history (newest overwrites oldest)
// ---------------------------------------------------------------------------
#define DAPNET_MSG_HISTORY 15
struct DapnetMsgEntry {
    uint32_t ric;
    uint8_t  func;
    String   msg;
    String   receivedTime; // "HH:MM:SS"
};
// In PSRAM, made on the first received message (it was a static array: 600 bytes of internal RAM on
// every hotspot, also without DAPNET). Written by the DAPNET task, read by the web page (as before).
static DapnetMsgEntry *dapnetMsgHistory = nullptr;
static DapnetMsgEntry *dapnetMsgHistoryAlloc() {
    if (!dapnetMsgHistory) {
        void *m = heap_caps_calloc(DAPNET_MSG_HISTORY, sizeof(DapnetMsgEntry), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!m) m = calloc(DAPNET_MSG_HISTORY, sizeof(DapnetMsgEntry));
        if (!m) return nullptr;
        DapnetMsgEntry *h = (DapnetMsgEntry *)m;
        for (int i = 0; i < DAPNET_MSG_HISTORY; i++) new (&h[i]) DapnetMsgEntry();
        dapnetMsgHistory = h;
    }
    return dapnetMsgHistory;
}
static int dapnetMsgHistoryCount = 0;
static int dapnetMsgHistoryHead  = 0; // next write slot
static uint32_t dapnetMsgCounter = 0; // all pages received since the start

// The DAPNET task writes the history, the web task reads it: a String replaced while it is read can crash
static SemaphoreHandle_t historyMutex() {
    static SemaphoreHandle_t m = xSemaphoreCreateMutex();
    return m;
}

static void addToMessageHistory(uint32_t ric, uint8_t func, const String& msg) {
    char timeBuf[9];
    time_t now = time(nullptr);
    struct tm* t = localtime(&now);
    snprintf(timeBuf, sizeof(timeBuf), "%02d:%02d:%02d", t->tm_hour, t->tm_min, t->tm_sec);
    if (!dapnetMsgHistoryAlloc()) return;
    xSemaphoreTake(historyMutex(), portMAX_DELAY);
    dapnetMsgHistory[dapnetMsgHistoryHead] = {ric, func, msg, String(timeBuf)};
    dapnetMsgHistoryHead = (dapnetMsgHistoryHead + 1) % DAPNET_MSG_HISTORY;
    if (dapnetMsgHistoryCount < DAPNET_MSG_HISTORY) dapnetMsgHistoryCount++;
    dapnetMsgCounter++;
    xSemaphoreGive(historyMutex());
}

uint32_t dapnetRxTotal() {
    xSemaphoreTake(historyMutex(), portMAX_DELAY);
    uint32_t n = dapnetMsgCounter;
    xSemaphoreGive(historyMutex());
    return n;
}

bool dapnetRxGet(int i, uint32_t &ric, String &message, String &time) {
    xSemaphoreTake(historyMutex(), portMAX_DELAY);
    bool ok = dapnetMsgHistory && i >= 0 && i < dapnetMsgHistoryCount;
    if (ok) {
        const DapnetMsgEntry &e = dapnetMsgHistory[(dapnetMsgHistoryHead - 1 - i + DAPNET_MSG_HISTORY) % DAPNET_MSG_HISTORY];
        ric = e.ric; message = e.msg; time = e.receivedTime;
    }
    xSemaphoreGive(historyMutex());
    return ok;
}

String getDapnetMessageHistoryJson() {
    xSemaphoreTake(historyMutex(), portMAX_DELAY);
    int count = dapnetMsgHistory ? dapnetMsgHistoryCount : 0;
    String json = "{\"count\":" + String(count) + ",\"items\":[";
    // Walk from oldest → newest
    int start = (count < DAPNET_MSG_HISTORY) ? 0 : dapnetMsgHistoryHead;
    for (int i = 0; i < count; i++) {
        int idx = (start + i) % DAPNET_MSG_HISTORY;
        if (i > 0) json += ",";
        String escapedMsg = jsonEscape(dapnetMsgHistory[idx].msg);   // also line breaks and other control characters
        json += "{\"ric\":" + String(dapnetMsgHistory[idx].ric) +
                ",\"func\":" + String(dapnetMsgHistory[idx].func) +
                ",\"msg\":\"" + escapedMsg + "\"" +
                ",\"time\":\"" + dapnetMsgHistory[idx].receivedTime + "\"}";
    }
    xSemaphoreGive(historyMutex());
    json += "]}";
    return json;
}

// ---------------------------------------------------------------------------
// Read one line (up to '\n') from TCP with a timeout.
// Returns "" on timeout or disconnect.
// ---------------------------------------------------------------------------
// Ends early after a save: any save (the receive loop looks at it), or during the login only one that changes the login
static String tcpReadLine(WiFiClient& client, unsigned long timeoutMs, bool loggingIn = false)
{
    unsigned long start = millis();
    while (client.connected() && !(loggingIn ? mustReconnect() : reconnectWanted) && (millis() - start) < timeoutMs) {
        if (client.available()) {
            String line = client.readStringUntil('\n');
            line.trim();
            return line;
        }
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    return "";
}

// ---------------------------------------------------------------------------
// Parse and queue a DAPNET page line.
//
// Format: "#<ctr_hex> 6:1:<RIC_hex>:<func>:<message>"
// Returns the counter byte so the caller can ACK it.
// Returns -1 if the line is not a recognisable page.
// ---------------------------------------------------------------------------
static int handlePageLine(const String& line)
{
    if (!line.startsWith("#")) return -1;

    int spacePos = line.indexOf(' ');
    if (spacePos < 2) return -1;
    String ctrStr = line.substring(1, spacePos);
    int counter = (int)strtol(ctrStr.c_str(), nullptr, 16);

    String rest = line.substring(spacePos + 1);
    int colon1 = rest.indexOf(':');
    if (colon1 < 0) return counter;
    int msgType = rest.substring(0, colon1).toInt();

    if (msgType != 6) {
        addLogMessage("[DAPNET Task] Received type-" + String(msgType) + " (not a page), ctr=" + ctrStr);
        publishMqtt(mqttDapnetTaskTopic.c_str(),
                    "{\"event\":\"timesync\",\"type\":" + String(msgType) + "}");
        return counter;
    }

    int colon2 = rest.indexOf(':', colon1 + 1);
    if (colon2 < 0) return counter;

    int colon3 = rest.indexOf(':', colon2 + 1);
    if (colon3 < 0) return counter;
    String ricHex = rest.substring(colon2 + 1, colon3);
    uint32_t ric = (uint32_t)strtoul(ricHex.c_str(), nullptr, 16);

    int colon4 = rest.indexOf(':', colon3 + 1);
    if (colon4 < 0) return counter;
    uint8_t functional = (uint8_t)rest.substring(colon3 + 1, colon4).toInt();

    String message = rest.substring(colon4 + 1);
    message.trim();

    addLogMessage("[DAPNET Task] Page ctr=" + ctrStr +
                  " RIC=" + String(ric) +
                  " func=" + String(functional) +
                  " msg=" + message);

    // Escape quotes in message before embedding in JSON
    String escapedMsg = jsonEscape(message);   // also line breaks and other control characters
    publishMqtt(mqttDapnetTaskTopic.c_str(),
                "{\"event\":\"page\""
                ",\"ric\":" + String(ric) +
                ",\"func\":" + String(functional) +
                ",\"msg\":\"" + escapedMsg + "\"}");

    queuePocsagMessage(ric, message, functional, false);   // after the user's own pages
    addToMessageHistory(ric, functional, message);
    return counter;
}

// ---------------------------------------------------------------------------
// DAPNET task
// ---------------------------------------------------------------------------
void dapnetTask(void* parameter)
{
    addLogMessage("[DAPNET Task] Task started");
    publishMqtt(mqttDapnetTaskTopic.c_str(), "{\"event\":\"started\"}");

#if ESPNOW_SENDER
    // ESP-NOW relay mode: skip DAPNET TCP entirely, drain ESP-NOW POCSAG queue
    // The source (server or ESP-NOW) is fixed at boot: the ESP-NOW receiver only starts at boot.
    if (pocsagServerEspNow) {
        addLogMessage("[DAPNET Task] UniversalMesh mode — skipping DAPNET server, receiving pages from the mesh");
        publishMqtt(mqttDapnetTaskTopic.c_str(), "{\"event\":\"espnow_relay_ready\"}");
        for (;;) {
            dapnetLoggedIn = dapnetWanted();
            if (espnowPocsagQueue) {
                EspNowPocsagPacket pkt;
                while (xQueueReceive(espnowPocsagQueue, &pkt, 0) == pdTRUE) {
                    if (pkt.type == ESPNOW_TYPE_POCSAG && dapnetLoggedIn) {   // DAPNET off: drop
                        pkt.message[POCSAG_MSG_MAX_LEN] = '\0';
                        String msg = String(pkt.message);
                        addLogMessage("[DAPNET Task] Mesh page RIC=" + String(pkt.ric) +
                                      " func=" + String(pkt.functional) + " msg=" + msg);
                        queuePocsagMessage(pkt.ric, msg, pkt.functional, false);
                        addToMessageHistory(pkt.ric, pkt.functional, msg);
                    }
                }
            }
            vTaskDelay(pdMS_TO_TICKS(50));
        }
    }
#endif

    bool idleLogged = false;
    for (;;) {
        waitForLastSave();
        reconnectWanted = false;                 // from here on the current settings are used

        if (!dapnetWanted()) {                   // switched off on the web page: stay idle
            dapnetLoggedIn = false;
            if (!idleLogged) {
                addLogMessage("[DAPNET Task] DAPNET off - idle");
                idleLogged = true;
            }
            waitOrWake(1000);
            continue;
        }
        idleLogged = false;

        while (WiFi.status() != WL_CONNECTED && !ethConnected && !reconnectWanted) {
            vTaskDelay(pdMS_TO_TICKS(500));
        }
        if (reconnectWanted) continue;

        String cs = dapnetCallsign();
        usedLogin = loginSettings();

        addLogMessage("[DAPNET Task] Connecting to " + dapnetServer +
                      ":" + String(dapnetPort) + " as " + cs);
        publishMqtt(mqttDapnetTaskTopic.c_str(),
                    "{\"event\":\"connecting\""
                    ",\"server\":\"" + dapnetServer + "\"" +
                    ",\"port\":" + String(dapnetPort) +
                    ",\"callsign\":\"" + cs + "\"}");

        // ── TCP connect ─────────────────────────────────────────────────────
        IPAddress serverIP;
        if (!netHostByName(dapnetServer.c_str(), serverIP)) {
            addLogMessage("[DAPNET Task] DNS resolve failed for " + dapnetServer + ", retry in 30s");
            publishMqtt(mqttDapnetTaskTopic.c_str(),
                        "{\"event\":\"dns_failed\",\"server\":\"" + dapnetServer + "\"}");
            waitOrWake(30000);
            continue;
        }
        addLogMessage("[DAPNET Task] Resolved " + dapnetServer + " -> " + serverIP.toString());
        publishMqtt(mqttDapnetTaskTopic.c_str(),
                    "{\"event\":\"resolved\""
                    ",\"server\":\"" + dapnetServer + "\"" +
                    ",\"ip\":\"" + serverIP.toString() + "\"}");

        WiFiClient tcp;
        addLogMessage("[DAPNET Task] TCP connect start (15s timeout) to " + serverIP.toString());
        unsigned long t0 = millis();
        bool tcpOk = tcp.connect(serverIP, dapnetPort, 15000);
        unsigned long elapsed = millis() - t0;

        addLogMessage("[DAPNET Task] TCP connect result=" + String(tcpOk) +
                      " elapsed=" + String(elapsed) + "ms");
        publishMqtt(mqttDapnetTaskTopic.c_str(),
                    "{\"event\":\"connect_result\""
                    ",\"success\":" + String(tcpOk ? "true" : "false") +
                    ",\"elapsed_ms\":" + String(elapsed) + "}");

        if (!tcpOk) {
            addLogMessage("[DAPNET Task] TCP connect failed, retry in 30s");
            publishMqtt(mqttDapnetTaskTopic.c_str(), "{\"event\":\"connect_failed\"}");
            waitOrWake(30000);
            continue;
        }
        addLogMessage("[DAPNET Task] TCP connected");
        // Notice a server or router that vanished without closing the connection (about 2 minutes): without
        // this the task stayed "logged in" and no page ever came again
        int on = 1, idle = 60, every = 15, count = 4;
        tcp.setSocketOption(SOL_SOCKET, SO_KEEPALIVE, &on, sizeof(on));
        tcp.setSocketOption(IPPROTO_TCP, TCP_KEEPIDLE, &idle, sizeof(idle));
        tcp.setSocketOption(IPPROTO_TCP, TCP_KEEPINTVL, &every, sizeof(every));
        tcp.setSocketOption(IPPROTO_TCP, TCP_KEEPCNT, &count, sizeof(count));
        publishMqtt(mqttDapnetTaskTopic.c_str(), "{\"event\":\"connected\"}");

        // ── Send login (auth key not published to MQTT) ─────────────────────
        String login = "[MMDVM v" + firmwareVersion + " " + cs + " " + dapnetAuthKey + "]\r\n";
        tcp.print(login);
        addLogMessage("[DAPNET Task] Sent login for " + cs);

        // ── Handshake ───────────────────────────────────────────────────────
        bool loginOk = false;
        for (int step = 0; step < 20 && tcp.connected(); step++) {
            String line = tcpReadLine(tcp, 5000, true);
            if (line.length() == 0) {
                if (mustReconnect()) break;      // settings changed during login
                addLogMessage("[DAPNET Task] Handshake timeout at step " + String(step));
                publishMqtt(mqttDapnetTaskTopic.c_str(),
                            "{\"event\":\"handshake_timeout\",\"step\":" + String(step) + "}");
                break;
            }
            addLogMessage("[DAPNET Task] Handshake rx: " + line);

            if (line.startsWith("7")) {
                addLogMessage("[DAPNET Task] Login rejected: " + line);
                publishMqtt(mqttDapnetTaskTopic.c_str(),
                            "{\"event\":\"login_rejected\",\"reason\":\"" + line + "\"}");
                break;
            }
            if (line.startsWith("2:")) {
                tcp.print(line + ":0000\r\n");
                tcp.print("+\r\n");
                addLogMessage("[DAPNET Task] Time challenge replied");
                continue;
            }
            if (line.startsWith("3:")) {
                tcp.print("+\r\n");
                continue;
            }
            if (line.startsWith("4:")) {
                tcp.print("+\r\n");
                String slots = line.substring(2); // strip "4:"
                addLogMessage("[DAPNET Task] Handshake complete, time slots: " + line);
                publishMqtt(mqttDapnetTaskTopic.c_str(),
                            "{\"event\":\"handshake_ok\",\"slots\":\"" + slots + "\"}");
                loginOk = true;
                break;
            }
        }

        if (!loginOk) {
            tcp.stop();
            if (mustReconnect()) continue;       // new settings: log in again right away
            addLogMessage("[DAPNET Task] Login failed, retry in 60s");
            publishMqtt(mqttDapnetTaskTopic.c_str(), "{\"event\":\"login_failed\"}");
            waitOrWake(60000);
            continue;
        }

        dapnetLoggedIn = true;
        addLogMessage("[DAPNET Task] Logged in — listening for pages");
        publishMqtt(mqttDapnetTaskTopic.c_str(), "{\"event\":\"logged_in\"}");

        // ── Page receive loop ───────────────────────────────────────────────
        while (tcp.connected()) {
            if (reconnectWanted) {               // something was saved
                waitForLastSave();
                reconnectWanted = false;         // before the check: a save from now on is seen next time
                if (!dapnetWanted() || loginSettings() != usedLogin) { reconnectWanted = true; break; }
                addLogMessage("[DAPNET Task] Same login settings: stays logged in");
            }
            String line = tcpReadLine(tcp, 30000);
            if (line.length() == 0) continue;

            addLogMessage("[DAPNET Task] RX: " + line);

            // Time-sync keepalives sent periodically by server — ACK them or
            // the server will drop the connection after ~60 minutes
            if (line.startsWith("2:")) { tcp.print(line + ":0000\r\n"); tcp.print("+\r\n"); continue; }
            if (line.startsWith("3:") || line.startsWith("4:") || line.startsWith("5:")) { tcp.print("+\r\n"); continue; }

            if (!line.startsWith("#")) continue;

            int counter = handlePageLine(line);
            if (counter < 0) continue;

            uint8_t nextCtr = (uint8_t)(counter + 1);
            char ack[16];
            snprintf(ack, sizeof(ack), "#%02X +\r\n", nextCtr);
            tcp.print(ack);
        }

        dapnetLoggedIn = false;
        if (reconnectWanted) {                   // settings saved on the web page
            tcp.stop();
            addLogMessage("[DAPNET Task] Settings changed: logged out of " + dapnetServer);
            publishMqtt(mqttDapnetTaskTopic.c_str(), "{\"event\":\"settings_changed\"}");
            continue;
        }
        addLogMessage("[DAPNET Task] TCP disconnected, retry in 30s");
        publishMqtt(mqttDapnetTaskTopic.c_str(), "{\"event\":\"disconnected\"}");
        tcp.stop();
        waitOrWake(30000);
    }
}

// ---------------------------------------------------------------------------
// Start the DAPNET task (once; it goes idle by itself when DAPNET is switched off)
// ---------------------------------------------------------------------------
void initDapnetTask()
{
    if (dapnetTaskHandle != nullptr) return;
    BaseType_t result = startPsramTask(          // stack in PSRAM: this task may not use the flash (psram_task.h)
        dapnetTask,
        "DAPNET Task",
        MMDVM_DAPNET_STACK,
        NULL,
        MMDVM_DAPNET_PRIORITY,
        &dapnetTaskHandle,
        0 // Pure TCP I/O — should be Core 0 (see M-10)
    );
    if (result != pdPASS)
        log_e("[DAPNET] Task creation FAILED! Free heap: %u", ESP.getFreeHeap());
}

// ---------------------------------------------------------------------------
// POCSAG / DAPNET switched on or off, or their settings saved, on the web page:
// start the tasks that are not running yet and let DAPNET log in again. No reboot.
// ---------------------------------------------------------------------------
void pocsagDapnetApply()
{
    if (modePocsagEnabled) initPocsagTask();
    if (dapnetWanted() && dapnetTaskHandle == nullptr) initDapnetTask();
    else if (dapnetTaskHandle != nullptr) dapnetRequestReconnect();
}
