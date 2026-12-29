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
 * web_handlers_admin.cpp - Monitor & Service Control API Routes
 *
 * Extracted from system_webserver.cpp to keep that file manageable.
 * All routes registered here use the global `server` object (extern WebServer server).
 *
 * Routes:
 *   /api/status          - system status JSON
 *   /api/logs            - log messages JSON
 *   /api/logs/clear      - clear log buffer
 *   /api/factory-reset   - erase NVS mmdvm namespace + reboot
 *   /api/restart-mmdvm   - stop all mode tasks, restart enabled ones
 *   /api/restart-mqtt    - restart MQTT task
 *   /api/restart-services - restart all mode tasks + MQTT
 *   /api/mode-toggle     - enable/disable any radio mode
 *   /api/reboot          - graceful reboot
 *   /api/dmr-activity    - current DMR call + last 15 call history (JSON)
 *   /api/mode-status     - enabled flags + runtime connection state per mode (JSON)
 *   /api/service-status  - enabled flags + runtime status for system services (JSON)
 *
 * Config export/import → web_handlers_config.cpp
 * NVS viewer/repair    → web_handlers_nvs.cpp
 */

#include "src/web/handlers/web_handlers_admin.h"
#include "src/system/system_webserver.h"   // extern WebServer server
#include "src/system/system_logger.h"      // addLogMessage(), getLogMessagesJSON()
#include "src/system/system_oled.h"        // getDmrActivityJson(), oledTaskHandle
#include "include/config.h"
#include <Preferences.h>
#include <PubSubClient.h>
#include <WiFi.h>
#include "src/system/system_modem.h"   // mmdvmReady, modemPresent
#include "src/mmdvm/mmdvm_mode.h"      // multi-mode core: active mode, mode switch
#include "src/mmdvm/mmdvm_ysf2dmr.h"
#include "src/mmdvm/mmdvm_nxdn2dmr.h"
#include "src/mmdvm/mmdvm_dmr2nxdn.h"
#include "src/mmdvm/mmdvm_nxdn.h"
#include "src/mmdvm/mmdvm_p25.h"
#include "src/mmdvm/mmdvm_dmr2ysf.h"
#include "src/mmdvm/mmdvm_ysf.h"       // ysfLinked()
#include "src/mmdvm/mmdvm_dapnet.h"    // pocsagDapnetApply(): POCSAG / DAPNET on/off without a reboot
#include "src/display/tft_display.h"     // battery calibration (TFT boards)
#include "src/services/system_espnow.h"  // UniversalMesh row of the Services card

// Forward declaration only — the page headers define functions in the header body,
// so including them in multiple .cpp files causes duplicate symbol errors at link time.
extern String getSystemStatusAPIJSON();

// Runtime mode flags (defined in esp32-rtos-mmdvm.ino)
extern bool modeDmrEnabled;
extern bool modeDstarEnabled;
extern bool modeYsfEnabled;
extern bool modeP25Enabled;
extern bool modeNxdnEnabled;
extern bool modeM17Enabled;
extern bool modePocsagEnabled;
extern bool dapnetEnabled;
extern bool mqttEnabled;
extern bool mqttConnected;
extern unsigned long lastMqttAttempt;
extern void saveSettings();

// Runtime connection status (defined in mmdvm task files)
extern volatile bool dmrLoggedIn;
bool dmrAuthRefused();                    // mmdvm_dmr.cpp: master refused the hotspot password
extern volatile bool dapnetLoggedIn;
extern bool dmrServerEspNow;
extern bool pocsagServerEspNow;

// Service status variables
extern bool ethEnabled;
extern volatile bool ethConnected;
extern bool wgEnabled;
extern bool wireguardConnected;
extern bool oledEnabled;
extern bool ntpEnabled;
extern volatile bool ntpSynced;
extern bool mdnsEnabled;
extern bool telegramEnabled;

// API endpoint: Get logs as JSON
void handleApiLogs()
{
  String json = getLogMessagesJSON();
  server.send(200, "application/json", json);
}

// API endpoint: Clear log buffer
void handleApiLogsClear()
{
  // Clear the log buffer
  extern int logBufferCount;
  extern int logBufferIndex;
  extern SemaphoreHandle_t logMutex;

  if (logMutex != NULL && xSemaphoreTake(logMutex, pdMS_TO_TICKS(100)) == pdTRUE)
  {
    logBufferCount = 0;
    logBufferIndex = 0;
    xSemaphoreGive(logMutex);
  }

  server.send(200, "text/plain", "OK");
  addLogMessage("[WebServer] Log buffer cleared");
}

void registerAdminRoutes()
{
  // API status and log endpoints
  server.on("/api/status", HTTP_GET, []()
            { server.send(200, "application/json", getSystemStatusAPIJSON()); });
  server.on("/api/logs", HTTP_GET, handleApiLogs);
  server.on("/api/logs/clear", HTTP_POST, handleApiLogsClear);

  // Factory Reset endpoint - clears OUR settings (NVS namespace "mmdvm") and reboots. Other namespaces
  // (WiFi stack data, namespaces of other firmware) stay: for those see /api/nvs-clean-start.
  server.on("/api/factory-reset", HTTP_POST, []()
            {
    extern Preferences preferences;
    addLogMessage("[System] Factory reset requested via web interface");
    preferences.begin("mmdvm", false);
    preferences.clear();
    preferences.end();
    server.send(200, "text/plain", "Factory reset complete. Rebooting...");
    addLogMessage("[System] NVS cleared - rebooting with defaults");
    delay(500);
    ESP.restart(); });

  // Clean start - erase the COMPLETE settings memory (NVS) on the next boot (see esp32_mmdvm_hotspot.ino):
  // our settings, WiFi data and namespaces left by other firmware. Starts in AP mode with defaults.
  server.on("/api/nvs-clean-start", HTTP_POST, []()
            {
    extern uint32_t nvsCleanStartMarker;
    extern const uint32_t NVS_CLEAN_START_MAGIC;
    addLogMessage("[System] Clean start requested via web interface - erasing NVS after reboot");
    nvsCleanStartMarker = NVS_CLEAN_START_MAGIC;
    server.send(200, "text/plain", "Clean start: rebooting, the settings memory is erased during startup.");
    delay(500);
    ESP.restart(); });

  // Restart MMDVM - stop all 6 mode tasks, restart only enabled ones
  // Restarting tasks one by one (vTaskDelete from here) could kill one while it held a lock, the
  // SD card or NVS, and hang the hotspot later. A clean reboot restarts MMDVM safely.
  server.on("/api/restart-mmdvm", HTTP_POST, []()
            {
    addLogMessage("[Admin] Restart of MMDVM requested: rebooting");
    server.send(200, "text/plain", "Restarting MMDVM: the hotspot reboots, back in a few seconds.");
    delay(500);
    ESP.restart(); });

  // Restart MQTT task (only if enabled)
  // Restarting tasks one by one (vTaskDelete from here) could kill one while it held a lock, the
  // SD card or NVS, and hang the hotspot later. A clean reboot restarts MQTT safely.
  server.on("/api/restart-mqtt", HTTP_POST, []()
            {
    addLogMessage("[Admin] Restart of MQTT requested: rebooting");
    server.send(200, "text/plain", "Restarting MQTT: the hotspot reboots, back in a few seconds.");
    delay(500);
    ESP.restart(); });

  // Restart all services (MMDVM modes + MQTT)
  // Restarting tasks one by one (vTaskDelete from here) could kill one while it held a lock, the
  // SD card or NVS, and hang the hotspot later. A clean reboot restarts MMDVM, MQTT and the services safely.
  server.on("/api/restart-services", HTTP_POST, []()
            {
    addLogMessage("[Admin] Restart of MMDVM, MQTT and the services requested: rebooting");
    server.send(200, "text/plain", "Restarting MMDVM, MQTT and the services: the hotspot reboots, back in a few seconds.");
    delay(500);
    ESP.restart(); });

  // Mode toggle - enable/disable any radio mode
  server.on("/api/mode-toggle", HTTP_POST, []()
            {
    if (!server.hasArg("mode") || !server.hasArg("enable")) {
      server.send(400, "text/plain", "ERROR: Missing parameters");
      return;
    }

    String mode = server.arg("mode");
    bool enable = server.arg("enable") == "true";

    // DMR and YSF: only one is active at a time and switching needs no reboot (multi-mode core)
    uint8_t voice = mmdvmModeFromName(mode.c_str());
    if (voice != MMDVM_MODE_NONE && mmdvmModeImplemented(voice)) {
      uint8_t target = enable ? voice : (mmdvmActiveMode == voice ? (uint8_t)MMDVM_MODE_NONE : (uint8_t)mmdvmActiveMode);
      mmdvmRequestMode(target, "web");
      mode.toUpperCase();
      server.send(200, "text/plain", enable ? mode + " is now the active mode (no reboot needed)."
                                            : mode + " switched off (no reboot needed).");
      return;
    }

    if (mode == "dstar") modeDstarEnabled = enable;
    else if (mode == "p25") modeP25Enabled = enable;
    else if (mode == "nxdn") modeNxdnEnabled = enable;
    else if (mode == "m17") modeM17Enabled = enable;
    else if (mode == "pocsag") modePocsagEnabled = enable;
    else if (mode == "dapnet") dapnetEnabled = enable;
    else {
      server.send(400, "text/plain", "ERROR: Unknown mode");
      return;
    }

    saveSettings();

    String action = enable ? "enabled" : "disabled";
    bool paging = (mode == "pocsag" || mode == "dapnet");
    mode.toUpperCase();
    addLogMessage("[Settings] " + mode + " mode " + action);
    if (paging) {                                  // POCSAG / DAPNET start and stop without a reboot
      pocsagDapnetApply();                         // the modem's POCSAG bit is set before every page anyway
      server.send(200, "text/plain", mode + " " + action + " (no reboot needed).");
      return;
    }
    server.send(200, "text/plain", mode + " mode " + action + ". Reboot required for changes to take effect."); });

  // Reboot endpoint
  server.on("/api/reboot", HTTP_POST, []()
            {
    server.send(200, "text/plain", "Rebooting...");
    addLogMessage("[System] Reboot requested via web interface");
    delay(500);
    ESP.restart(); });

  // DMR activity: current call + last 15 history.
  // Several screens (Home, Live View on a TV, a phone...) poll this about once a second: build it
  // at most every 700 ms and hand out the same copy. The web server runs in one task
  // (webServerTask), so the static cache needs no lock. Idea from fernandofatech's CE fork
  // (his liveJson()).
  server.on("/api/dmr-activity", HTTP_GET, []()
            {
    static String cache;
    static unsigned long builtMs = 0;
    if (!cache.length() || millis() - builtMs >= 700) { cache = getDmrActivityJson(); builtMs = millis(); }
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json", cache); });

#if BOARD_HAS_TFT
  // Battery calibration (System Info page, same as the TFT menu's Battery page): GET = status,
  // POST action=full (the battery is full now, USB unplugged), action=reset (back to 1.0) or
  // action=measured&volts=4.07 (a multimeter reading of the cell, on battery - DIY boards)
  server.on("/api/battery-cal", HTTP_ANY, []()
            {
    if (server.method() == HTTP_POST) {
      String a = server.arg("action");
      if (a == "full") tftBatteryCalStart();
      else if (a == "reset") tftBatteryCalReset();
      else if (a == "measured") {                        // multimeter reading of the cell, volts=4.07
        float mv = server.arg("volts").toFloat();
        if (mv < 3.0f || mv > 4.3f) { server.send(400, "application/json", "{\"error\":\"volts must be 3.00-4.30\"}"); return; }
        tftBatteryCalMeter(mv);
        a += " " + String(mv, 3) + " V";
      }
      else { server.send(400, "application/json", "{\"error\":\"action must be full, reset or measured\"}"); return; }
      addLogMessage("[Battery] Calibration " + a + " requested via web interface");
    }
    float v = 0, factor = 1, lastRaw = 0; int pct = 0, left = 0; bool usb = false;
    bool have = tftBatteryStatus(v, pct, usb);
    int st = tftBatteryCalState(factor, lastRaw, left);
    static const char *const NAMES[] = {"idle", "running", "done", "refused", "usb"};
    String json = "{\"battery\":" + String(have ? "true" : "false");
    json += ",\"volts\":" + String(v, 3) + ",\"percent\":" + String(pct) + ",\"usb\":" + String(usb ? "true" : "false");
    json += ",\"factor\":" + String(factor, 4) + ",\"lastRaw\":" + String(lastRaw, 3);
    json += ",\"state\":\"" + String(NAMES[st < 5 ? st : 0]) + "\",\"secondsLeft\":" + String(left);
    json += ",\"source\":\"" + String(tftBatteryCalSource()) + "\",\"auto\":" + String(tftBatteryCalAuto() ? "true" : "false") + "}";
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json", json); });
#endif

  // Service status: system services enabled + runtime state
  server.on("/api/service-status", HTTP_GET, []()
            {
    bool wifiStaConn = (WiFi.status() == WL_CONNECTED);
    bool wifiSoftAP = (WiFi.softAPIP() != IPAddress(0, 0, 0, 0));
    bool wifiConn = wifiStaConn || wifiSoftAP;
    bool oledRunning = (oledTaskHandle != NULL);
    String json = "[";
    json += "{\"id\":\"wifi\",\"label\":\"WiFi\",\"enabled\":true,\"connected\":" + String(wifiConn ? "true" : "false") + ",\"softap\":" + String((!wifiStaConn && wifiSoftAP) ? "true" : "false") + "},";
    json += "{\"id\":\"ethernet\",\"label\":\"Ethernet\",\"enabled\":" + String(ethEnabled ? "true" : "false") + ",\"connected\":" + String(ethConnected ? "true" : "false") + "},";
    json += "{\"id\":\"mqtt\",\"label\":\"MQTT\",\"enabled\":" + String(mqttEnabled ? "true" : "false") + ",\"connected\":" + String(mqttConnected ? "true" : "false") + "},";
    json += "{\"id\":\"ntp\",\"label\":\"NTP\",\"enabled\":" + String(ntpEnabled ? "true" : "false") + ",\"connected\":" + String(ntpSynced ? "true" : "false") + "},";
    json += "{\"id\":\"wireguard\",\"label\":\"WireGuard\",\"enabled\":" + String(wgEnabled ? "true" : "false") + ",\"connected\":" + String(wireguardConnected ? "true" : "false") + "},";
#if BOARD_HAS_TFT
    json += "{\"id\":\"tft\",\"label\":\"TFT\",\"enabled\":true},";     // this board has a colour TFT, not an OLED
#else
    json += "{\"id\":\"oled\",\"label\":\"OLED\",\"enabled\":" + String(oledEnabled ? "true" : "false") + "},";
#endif
    json += "{\"id\":\"dapnet\",\"label\":\"DAPNET\",\"enabled\":" + String(dapnetEnabled ? "true" : "false") + ",\"connected\":" + String(dapnetLoggedIn ? "true" : "false") + "},";
    json += "{\"id\":\"telegram\",\"label\":\"Telegram\",\"enabled\":" + String(telegramEnabled ? "true" : "false") + "},";
    json += "{\"id\":\"mdns\",\"label\":\"mDNS\",\"enabled\":" + String(mdnsEnabled ? "true" : "false") + "},";
    // UniversalMesh: on as at boot (sender or a relay), connected = registered in a Wijk; unread / unread112 / unreadHome
    // turn the badge into "N NEW" (orange, blue with a Home message) or "112 NEW" (red), as the envelope on the TFT
    {
      bool meshOn = espnowSenderEnabled || dmrServerEspNow || pocsagServerEspNow;
      MeshInfo mi;
      bool meshReg = espnowMeshInfo(mi) && mi.registered;
      json += "{\"id\":\"mesh\",\"label\":\"UniversalMesh\",\"enabled\":" + String(meshOn ? "true" : "false") +
              ",\"connected\":" + String(meshReg ? "true" : "false") +
              ",\"unread\":" + String(espnowInboxUnread()) + ",\"unread112\":" + String(espnowInboxUnread112() ? "true" : "false") +
              ",\"unreadHome\":" + String(espnowInboxUnreadHome() ? "true" : "false") + "}";
    }
    json += "]";
    server.send(200, "application/json", json); });

  // Mode status: enabled flags + runtime connection state
  server.on("/api/mode-status", HTTP_GET, []()
            {
    String json = "[";
    // "nomodem": the mode is on but the modem gave no answer at init (see modemPresent)
    String noModem = modemPresent ? "" : ",\"nomodem\":true";
    json += "{\"id\":\"dmr\",\"label\":\"DMR\",\"enabled\":" + String(mmdvmActiveMode == MMDVM_MODE_DMR ? "true" : "false") + ",\"connected\":" + String((dmrLoggedIn || dmrServerEspNow) ? "true" : "false") + (modeDmrEnabled ? noModem : "") +
            (modeDmrEnabled && dmrAuthRefused() ? ",\"badpass\":true" : "") + "},";
    json += "{\"id\":\"dstar\",\"label\":\"D-STAR\",\"enabled\":" + String(modeDstarEnabled ? "true" : "false") +
            ",\"implemented\":" + String(mmdvmModeImplemented(MMDVM_MODE_DSTAR) ? "true" : "false") + "},";
    // C4FM > DMR runs the modem in YSF (modeYsfEnabled) but has its own row
    bool xOn = mmdvmActiveMode == MMDVM_MODE_YSF2DMR, ynOn = mmdvmActiveMode == MMDVM_MODE_YSF2NXDN;   // C4FM > NXDN too
    bool ypOn = mmdvmActiveMode == MMDVM_MODE_YSF2P25;   // and C4FM > P25
    bool ysfOn = modeYsfEnabled && !xOn && !ynOn && !ypOn;
    bool dOn = mmdvmActiveMode == MMDVM_MODE_DMR2YSF;   // DMR > YSF runs the modem in DMR (modeDmrEnabled)
    json += "{\"id\":\"ysf\",\"label\":\"YSF / C4FM\",\"enabled\":" + String(ysfOn ? "true" : "false") + ",\"connected\":" + String(ysfLinked() ? "true" : "false") + (ysfOn ? noModem : "") + "},";
    json += "{\"id\":\"ysf2dmr\",\"label\":\"C4FM &gt; DMR\",\"enabled\":" + String(xOn ? "true" : "false") +
            ",\"connected\":" + String(dmrLoggedIn && ysf2dmrTg ? "true" : "false") + (xOn ? noModem : "") + "},";
    json += "{\"id\":\"dmr2ysf\",\"label\":\"DMR &gt; YSF\",\"enabled\":" + String(dOn ? "true" : "false") +
            ",\"connected\":" + String(ysfLinked() ? "true" : "false") + (dOn ? noModem : "") + "},";
    bool dnOn = mmdvmActiveMode == MMDVM_MODE_DMR2NXDN;   // DMR > NXDN runs the modem in DMR (modeDmrEnabled)
    json += "{\"id\":\"dmr2nxdn\",\"label\":\"DMR &gt; NXDN\",\"enabled\":" + String(dnOn ? "true" : "false") +
            ",\"connected\":" + String(nxdnLink.linked() ? "true" : "false") + (dnOn ? noModem : "") + "},";
    json += "{\"id\":\"ysf2nxdn\",\"label\":\"C4FM &gt; NXDN\",\"enabled\":" + String(ynOn ? "true" : "false") +
            ",\"connected\":" + String(nxdnLink.linked() ? "true" : "false") + (ynOn ? noModem : "") + "},";
    json += "{\"id\":\"ysf2p25\",\"label\":\"C4FM &gt; P25\",\"enabled\":" + String(ypOn ? "true" : "false") +
            ",\"connected\":" + String(p25Link.linked() ? "true" : "false") + (ypOn ? noModem : "") + "},";
    // P25 > YSF runs the modem in P25 (modeP25Enabled) but has its own row
    bool pyOn = mmdvmActiveMode == MMDVM_MODE_P252YSF;
    json += "{\"id\":\"p25\",\"label\":\"P25\",\"enabled\":" + String(modeP25Enabled && !pyOn ? "true" : "false") +
            ",\"implemented\":" + String(mmdvmModeImplemented(MMDVM_MODE_P25) ? "true" : "false") + "},";
    // NXDN > DMR runs the modem in NXDN (modeNxdnEnabled) but has its own row
    bool nOn = mmdvmActiveMode == MMDVM_MODE_NXDN2DMR, nyOn = mmdvmActiveMode == MMDVM_MODE_NXDN2YSF;   // NXDN > YSF too
    json += "{\"id\":\"nxdn\",\"label\":\"NXDN\",\"enabled\":" + String(modeNxdnEnabled && !nOn && !nyOn ? "true" : "false") +
            ",\"implemented\":" + String(mmdvmModeImplemented(MMDVM_MODE_NXDN) ? "true" : "false") + "},";
    json += "{\"id\":\"nxdn2dmr\",\"label\":\"NXDN &gt; DMR\",\"enabled\":" + String(nOn ? "true" : "false") +
            ",\"connected\":" + String(dmrLoggedIn && nxdn2dmrTg ? "true" : "false") + (nOn ? noModem : "") + "},";
    json += "{\"id\":\"nxdn2ysf\",\"label\":\"NXDN &gt; YSF\",\"enabled\":" + String(nyOn ? "true" : "false") +
            ",\"connected\":" + String(ysfLinked() ? "true" : "false") + (nyOn ? noModem : "") + "},";
    json += "{\"id\":\"p252ysf\",\"label\":\"P25 &gt; YSF\",\"enabled\":" + String(pyOn ? "true" : "false") +
            ",\"connected\":" + String(ysfLinked() ? "true" : "false") + (pyOn ? noModem : "") + "},";
    json += "{\"id\":\"m17\",\"label\":\"M17\",\"enabled\":" + String(modeM17Enabled ? "true" : "false") +
            ",\"implemented\":" + String(mmdvmModeImplemented(MMDVM_MODE_M17) ? "true" : "false") + "},";
    json += "{\"id\":\"pocsag\",\"label\":\"POCSAG\",\"enabled\":" + String(modePocsagEnabled ? "true" : "false") + (modePocsagEnabled ? noModem : "") + "}";
    json += "]";
    server.send(200, "application/json", json); });
}
