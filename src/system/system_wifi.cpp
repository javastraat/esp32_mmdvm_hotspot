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
 * WiFi System Module Implementation
 */

#include "src/system/system_wifi.h"
#include "src/system/system_logger.h"
#include "include/config.h"
#include "src/services/service_mqtt.h"
#include "esp_netif.h"
#include "lwip/dns.h"

#include <ESPmDNS.h>
#include <esp_wifi.h>
#include <esp_heap_caps.h>
#include <atomic>

DNSServer dnsServer;

// External: Ethernet connection status
extern volatile bool ethConnected;
extern bool mdnsEnabled;
extern String mdnsHostname;
extern bool dnsFallbackEnabled;
extern String dnsFallbackIp;
extern String mqttWifiTaskTopic;

// External: WiFi slot arrays
#define WIFI_SLOT_COUNT 6
extern String wifiSlotLabel[WIFI_SLOT_COUNT];
extern String wifiSlotSsid[WIFI_SLOT_COUNT];
extern String wifiSlotPass[WIFI_SLOT_COUNT];

TaskHandle_t wifiTaskHandle = NULL;
bool softAPActive = false; // Track if Soft AP is running

extern void saveSettings();

// New credentials to try (Improv). Single writer (serial task) while IDLE, single reader (WiFi task)
// once REQUESTED; the atomic state is the hand-over, so no lock is needed.
static std::atomic<uint8_t> tryState{WIFI_TRY_IDLE};
static char trySsid[33];
static char tryPass[65];
static int trySaveSlot = 0;        // 0 = Default (Improv), WIFI_SAVE_ANY = wifiSlotFor(), else that slot
static int trySavedSlot = -1;
static char tryLabel[21];          // slot name chosen on the screen, "" = keep

bool wifiRequestTry(const String &ssid, const String &pass, int saveSlot, const String &label)
{
  uint8_t st = tryState.load();
  if (st == WIFI_TRY_REQUESTED || st == WIFI_TRY_BUSY)
    return false;
  strlcpy(trySsid, ssid.c_str(), sizeof(trySsid));
  strlcpy(tryPass, pass.c_str(), sizeof(tryPass));
  strlcpy(tryLabel, label.c_str(), sizeof(tryLabel));
  trySaveSlot = saveSlot;
  trySavedSlot = -1;
  tryState.store(WIFI_TRY_REQUESTED);
  return true;
}

int wifiTrySavedSlot() { return trySavedSlot; }

// Joined from the screen with WIFI_SAVE_ASK: connected, not saved yet (slot + name are chosen next)
static String joinedSsid, joinedPass;

static void saveToSlot(int slot, const String &ssid, const String &pass, const char *label)
{
  if (slot < 0 || slot >= WIFI_SLOT_COUNT) slot = 0;
  bool replaced = !wifiSlotSsid[slot].isEmpty() && wifiSlotSsid[slot] != ssid;
  wifiSlotSsid[slot] = ssid;
  wifiSlotPass[slot] = pass;
  if (label && label[0]) wifiSlotLabel[slot] = label;  // name chosen on the screen
  else if (replaced && slot != 0) wifiSlotLabel[slot] = "";  // old label belonged to the network replaced
  saveSettings();
  trySavedSlot = slot;
  addLogMessage("[WiFi Task] New WiFi settings saved as slot " + String(slot) + (slot == 0 ? " (Default)" : ""));
}

bool wifiJoinedPending() { return joinedSsid.length() > 0; }

bool wifiSaveJoined(int slot, const String &label)
{
  if (!joinedSsid.length()) return false;
  saveToSlot(slot, joinedSsid, joinedPass, label.c_str());
  joinedSsid = ""; joinedPass = "";
  return true;
}

void wifiForgetJoined()
{
  if (joinedSsid.length()) addLogMessage("[WiFi Task] " + joinedSsid + " not saved (connected until reboot)");
  joinedSsid = ""; joinedPass = "";
}

// Where a network typed on the screen is saved: the slot that already has this name (new password),
// else the first free one, else the last slot that is neither Default (0) nor the network in use.
// From fernandofatech's Community Edition fork (github.com/fernandofatech/esp32-mmdvm-hotspot-ce).
int wifiSlotFor(const String &ssid, bool *replaces)
{
  if (replaces) *replaces = false;
  for (int i = 0; i < WIFI_SLOT_COUNT; i++)
    if (wifiSlotUsed(wifiSlotSsid[i]) && wifiSlotSsid[i] == ssid) return i;
  for (int i = 1; i < WIFI_SLOT_COUNT; i++)
    if (!wifiSlotUsed(wifiSlotSsid[i])) return i;
  if (!wifiSlotUsed(wifiSlotSsid[0])) return 0;
  if (replaces) *replaces = true;
  for (int i = WIFI_SLOT_COUNT - 1; i > 0; i--)
    if (WiFi.status() != WL_CONNECTED || WiFi.SSID() != wifiSlotSsid[i]) return i;
  return WIFI_SLOT_COUNT - 1;
}

WifiTryState wifiTryState() { return (WifiTryState)tryState.load(); }

void wifiTryClear()
{
  uint8_t st = tryState.load();
  if (st == WIFI_TRY_OK || st == WIFI_TRY_FAILED)
    tryState.store(WIFI_TRY_IDLE);
}

static bool tryRequested() { return tryState.load() == WIFI_TRY_REQUESTED; }

// Switch to a different saved slot (TFT Wi-Fi networks screen, idea from fernandofatech's
// Community Edition fork). Same hand-over pattern as the Improv try above, just a slot index
// instead of new credentials.
static std::atomic<uint8_t> switchState{WIFI_SWITCH_IDLE};
static int switchSlot = -1;

bool wifiRequestSwitch(int slot)
{
  uint8_t st = switchState.load();
  if (st == WIFI_SWITCH_REQUESTED || st == WIFI_SWITCH_BUSY)
    return false;
  switchSlot = slot;
  switchState.store(WIFI_SWITCH_REQUESTED);
  return true;
}

WifiSwitchState wifiSwitchState() { return (WifiSwitchState)switchState.load(); }

void wifiSwitchClear()
{
  uint8_t st = switchState.load();
  if (st == WIFI_SWITCH_OK || st == WIFI_SWITCH_FAILED)
    switchState.store(WIFI_SWITCH_IDLE);
}

static bool switchRequested() { return switchState.load() == WIFI_SWITCH_REQUESTED; }

bool wifiConnectBusy()
{
  uint8_t t = tryState.load(), w = switchState.load();
  return t == WIFI_TRY_REQUESTED || t == WIFI_TRY_BUSY || w == WIFI_SWITCH_REQUESTED || w == WIFI_SWITCH_BUSY;
}

// A network was chosen while a scan still runs (the TFT Wi-Fi page starts one when it opens): let it
// finish before WiFi.begin(), so scan and connect never drive the Wi-Fi driver at the same time.
static void waitForScan()
{
  for (int i = 0; i < 60 && WiFi.scanComplete() == WIFI_SCAN_RUNNING; i++)
    vTaskDelay(pdMS_TO_TICKS(100));
}

// Setup access point started by hand (screen "Set up with phone"). Written by the screen task, read by
// the WiFi task: one 32-bit value, end time | 1 (0 = off), so no lock is needed.
static volatile unsigned long setupApUntil = 0;
void wifiSetupApStart(uint32_t ms) { setupApUntil = (millis() + ms) | 1; }
void wifiSetupApStop() { setupApUntil = 0; }
bool wifiSetupApOn() { return setupApUntil != 0; }
uint32_t wifiSetupApLeftMs()
{
  unsigned long until = setupApUntil;
  if (!until) return 0;
  long left = (long)(until - millis());
  return left > 0 ? (uint32_t)left : 1;   // run out but a phone is still on it: "on", the task extends it
}
static volatile unsigned long leaveSetupAt = 0;   // wifiLeaveSetup(): when, | 1 (0 = not asked)
void wifiLeaveSetup() { leaveSetupAt = (millis() + 2000UL) | 1; }
// Asked for, but the WiFi task has not started the AP yet: a connection attempt in progress gives way
static bool setupApWaiting() { return setupApUntil && !softAPActive; }

/*
 * Add fallback DNS server (called after DHCP completes)
 */
void addFallbackDNS()
{
  if (!dnsFallbackEnabled)
    return;
  ip_addr_t dns_fallback;
  ipaddr_aton(dnsFallbackIp.c_str(), &dns_fallback);
  dns_setserver(2, &dns_fallback); // Index 2 = tertiary/fallback DNS
  addLogMessage("[Network] Fallback DNS added: " + dnsFallbackIp);
  publishMqtt(mqttWifiTaskTopic.c_str(),
              "{\"event\":\"dns_fallback_added\",\"ip\":\"" + dnsFallbackIp + "\"}");
}

void initWiFiTask()
{
  BaseType_t result = xTaskCreatePinnedToCore(
      wifiTask,
      "WiFi Task",
      WIFI_TASK_STACK,
      NULL,
      WIFI_TASK_PRIORITY,
      &wifiTaskHandle,
      0 // Run on core 0 (network stack)
  );
  if (result != pdPASS)
    log_e("[WiFi] Task creation FAILED! Free heap: %u", ESP.getFreeHeap());
}

/*
 * Start Soft AP fallback mode
 */
void startSoftAP()
{
  if (softAPActive)
    return;

  extern String wifiApSsid;
  extern String wifiApPassword;
  extern uint8_t wifiApChannel;

  addLogMessage("[WiFi Task] Starting Soft AP fallback...");
  publishMqtt(mqttWifiTaskTopic.c_str(), "{\"event\":\"softap_starting\"}");
  WiFi.mode(WIFI_AP_STA); // Allow both AP and STA
  WiFi.softAP(wifiApSsid.c_str(), wifiApPassword.c_str(), wifiApChannel);

  softAPActive = true;
  String apIp = WiFi.softAPIP().toString();

  // Start captive portal DNS: redirect every domain to the AP IP
  dnsServer.start(53, "*", WiFi.softAPIP());
  addLogMessage("[WiFi Task] Captive portal DNS started");

  addLogMessage("[WiFi Task] Soft AP started: " + wifiApSsid);
  addLogMessage("[WiFi Task] AP IP: " + apIp);
  publishMqtt(mqttWifiTaskTopic.c_str(),
              "{\"event\":\"softap_started\",\"ssid\":\"" + wifiApSsid + "\",\"ip\":\"" + apIp + "\"}");

  // Start mDNS on AP (connected already - setup AP by hand - it runs for the station and covers the AP too)
  if (mdnsEnabled && WiFi.status() != WL_CONNECTED)
  {
    if (MDNS.begin(mdnsHostname.c_str()))
    {
      addLogMessage("[WiFi Task] mDNS started on AP: " + mdnsHostname + ".local");
      publishMqtt(mqttWifiTaskTopic.c_str(),
                  "{\"event\":\"mdns_started\",\"hostname\":\"" + mdnsHostname + ".local\",\"interface\":\"ap\"}");
      MDNS.addService("http", "tcp", WEB_SERVER_PORT);
    }
  }
}

/*
 * Stop Soft AP when regular connection is available
 */
void stopSoftAP()
{
  if (!softAPActive)
    return;

  addLogMessage("[WiFi Task] Stopping Soft AP (network available)");
  publishMqtt(mqttWifiTaskTopic.c_str(), "{\"event\":\"softap_stopped\"}");
  dnsServer.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  softAPActive = false;
}

static volatile unsigned long scanHoldUntil = 0;

bool wifiScanHeld() { return scanHoldUntil && (long)(scanHoldUntil - millis()) > 0; }

void wifiScanHold(uint32_t ms)
{
  if (!ms) { scanHoldUntil = 0; return; }
  // A network chosen on the screen / Improv is being joined: that connect goes first, a hold would
  // make it give up (tryConnectSlot) and a disconnect from this task would cut it off
  if (wifiConnectBusy()) return;
  scanHoldUntil = (millis() + ms) | 1;
  // Not connected: a connection attempt may be running, and it would abort the scan
  if (WiFi.status() != WL_CONNECTED) WiFi.disconnect(false, false);
}

int wifiScanSync()
{
  wifiScanHold(15000);
  vTaskDelay(pdMS_TO_TICKS(200));
  int n = WiFi.scanNetworks(false, false);
  for (int i = 0; i < 2 && n < 0; i++) {                    // failed: try again, now nothing competes
    vTaskDelay(pdMS_TO_TICKS(300));
    n = WiFi.scanNetworks(false, false);
  }
  wifiScanHold(2000);                                       // a moment to read the results
  return n < 0 ? 0 : n;
}

/*
 * A network with several access points under one name (mesh pods, repeaters): by default the
 * ESP32 stops at the first one it hears, often a far, weak one, and the attempt times out. Scan
 * every channel and join the strongest.
 */
static void strongestAp()
{
  WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
  WiFi.setSortMethod(WIFI_CONNECT_AP_BY_SIGNAL);
}

/*
 * WiFi.begin() right after a disconnect or a scan: the driver may still be busy and refuse the
 * connect at once (WL_CONNECT_FAILED). Nothing is then attempted and the caller waits the whole
 * timeout for nothing (the "does not join a saved network after boot" bug). Ask again.
 */
static wl_status_t beginStation(const char *ssid, const char *pass)
{
  strongestAp();
  wl_status_t r = WiFi.begin(ssid, pass);
  if (r != WL_CONNECT_FAILED) return r;
  // begin() stored the network but its connect call was refused; a plain connect now goes through.
  // Only when the driver really holds this network (begin() may have refused before storing it,
  // e.g. an SSID over 32 characters, and a connect would then join the previous network).
  wifi_config_t held;
  if (esp_wifi_get_config(WIFI_IF_STA, &held) != ESP_OK ||
      strncmp((const char *)held.sta.ssid, ssid, sizeof(held.sta.ssid)) != 0) {
    addLogMessage("[WiFi Task] The Wi-Fi driver refused this network (name or password too long?)");
    return r;
  }
  for (int i = 0; i < 4; i++) {
    if (esp_wifi_connect() == ESP_OK) return WL_IDLE_STATUS;
    vTaskDelay(pdMS_TO_TICKS(250));
  }
  addLogMessage("[WiFi Task] The Wi-Fi driver refused the connection request");
  return r;
}

/*
 * Try connecting to a single WiFi slot. Returns true if connected.
 * Checks for Ethernet connection and respects timeout.
 */
bool tryConnectSlot(int slot)
{
  if (wifiSlotSsid[slot].isEmpty() || wifiScanHeld())
    return false;

  extern uint8_t wifiMaxRetries;
  String label = wifiSlotLabel[slot].isEmpty() ? String(slot) : wifiSlotLabel[slot];
  addLogMessage("[WiFi Task] Trying slot " + String(slot) + " (" + label + "): " + wifiSlotSsid[slot]);
  publishMqtt(mqttWifiTaskTopic.c_str(),
              "{\"event\":\"connecting\",\"slot\":" + String(slot) +
              ",\"label\":\"" + label + "\",\"ssid\":\"" + wifiSlotSsid[slot] + "\"}");

  WiFi.disconnect();
  // Own copies: the web page may save this slot (a new String) while the driver reads it
  String ssid = wifiSlotSsid[slot], pass = wifiSlotPass[slot];
  beginStation(ssid.c_str(), pass.c_str());

  unsigned long startTime = millis();
  while (WiFi.status() != WL_CONNECTED)
  {
    if (tryRequested())
      return false; // new credentials (Improv) go first
    if (setupApWaiting())
      return false; // setup AP asked for on the screen: it goes first
    if (wifiScanHeld())
      return false; // a scan was asked for: it goes first, the loop tries again after it
    if (ethConnected)
    {
      addLogMessage("[WiFi Task] Ethernet connected - WiFi optional");
      publishMqtt(mqttWifiTaskTopic.c_str(), "{\"event\":\"eth_connected_wifi_optional\"}");
      return false;
    }
    if (millis() - startTime > WIFI_CONNECT_TIMEOUT)
    {
      addLogMessage("[WiFi Task] Slot " + String(slot) + " (" + label + ") timeout");
      publishMqtt(mqttWifiTaskTopic.c_str(),
                  "{\"event\":\"connect_timeout\",\"slot\":" + String(slot) +
                  ",\"label\":\"" + label + "\"}");
      return false;
    }
    vTaskDelay(500 / portTICK_PERIOD_MS);
  }
  return true;
}

/*
 * Try all WiFi slots in order (0=Default, 1-5). Returns true if any connected.
 */
bool tryAllSlots()
{
  for (int i = 0; i < WIFI_SLOT_COUNT; i++)
  {
    if (ethConnected || tryRequested() || wifiScanHeld() || setupApWaiting())
      return false;
    if (tryConnectSlot(i))
      return true;
  }
  return false;
}

/*
 * Handle post-connection setup (DNS, mDNS)
 */
void onWiFiConnected()
{
  String ip = WiFi.localIP().toString();
  addLogMessage("[WiFi Task] Connected! IP " + ip);
  // TEST (NXDN > DMR / mesh): internal RAM left once Wi-Fi is up
  addLogMessage("[WiFi Task] Internal RAM free " + String(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)) +
                ", largest block " + String(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL)) +
                ", lowest ever " + String(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL)));
  publishMqtt(mqttWifiTaskTopic.c_str(),
              "{\"event\":\"connected\",\"ip\":\"" + ip + "\"}");

  addFallbackDNS();

  if (mdnsEnabled)
  {
    if (MDNS.begin(mdnsHostname.c_str()))
    {
      addLogMessage("[WiFi Task] mDNS started: " + mdnsHostname + ".local");
      publishMqtt(mqttWifiTaskTopic.c_str(),
                  "{\"event\":\"mdns_started\",\"hostname\":\"" + mdnsHostname + ".local\",\"interface\":\"sta\"}");
      MDNS.addService("http", "tcp", WEB_SERVER_PORT);
    }
    else
    {
      addLogMessage("[WiFi Task] mDNS failed to start");
      publishMqtt(mqttWifiTaskTopic.c_str(), "{\"event\":\"mdns_failed\"}");
    }
  }
}

/*
 * Try the credentials from wifiRequestTry(). Keeps the Soft AP running while trying (AP+STA), so a
 * phone on the setup network is not kicked off when it fails. Saves them as slot 0 only on success.
 */
static void handleTryRequest()
{
  tryState.store(WIFI_TRY_BUSY);
  String ssid = trySsid;
  String pass = tryPass;
  memset(tryPass, 0, sizeof(tryPass));

  addLogMessage(String("[WiFi Task] Trying new WiFi settings (") + (trySaveSlot == 0 ? "Improv" : "screen") + "): " + ssid);
  publishMqtt(mqttWifiTaskTopic.c_str(), "{\"event\":\"improv_connecting\",\"ssid\":\"" + ssid + "\"}");
  if (!softAPActive)
    WiFi.mode(WIFI_STA);
  waitForScan();
  WiFi.disconnect();
  beginStation(ssid.c_str(), pass.c_str());

  unsigned long startTime = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - startTime < (unsigned long)WIFI_CONNECT_TIMEOUT)
    vTaskDelay(250 / portTICK_PERIOD_MS);

  if (WiFi.status() != WL_CONNECTED)
  {
    addLogMessage("[WiFi Task] New WiFi settings failed, keeping the old ones");
    publishMqtt(mqttWifiTaskTopic.c_str(), "{\"event\":\"improv_failed\"}");
    WiFi.disconnect(); // the monitor loop reconnects with the stored slots (or stays in AP mode)
    tryState.store(WIFI_TRY_FAILED);
    return;
  }

  // Works: saved (Improv: slot 0 / Default; screen: same name, else a free slot; or held back until the
  // screen has asked for the slot and name - WIFI_SAVE_ASK)
  if (trySaveSlot == WIFI_SAVE_ASK) {
    joinedSsid = ssid; joinedPass = pass;
    addLogMessage("[WiFi Task] Connected to " + ssid + " - slot and name are chosen on the screen");
  } else {
    saveToSlot(trySaveSlot == WIFI_SAVE_ANY ? wifiSlotFor(ssid) : trySaveSlot, ssid, pass, tryLabel);
  }

  if (softAPActive)
  {
    if (!setupApUntil) stopSoftAP(); // setup AP by hand: stays, the phone on it sees the result
    MDNS.end(); // was started on the AP; restarted for the station below
  }
  onWiFiConnected();
  tryState.store(WIFI_TRY_OK);
}

static void handleSwitchRequest()
{
  switchState.store(WIFI_SWITCH_BUSY);
  int slot = switchSlot;
  addLogMessage("[WiFi Task] Switching to slot " + String(slot) + " (TFT menu)");
  waitForScan();
  bool ok = tryConnectSlot(slot);
  if (ok)
  {
    // From the setup AP (no saved network worked): close it the same way as a try does, before
    // mDNS is started for the station - it still ran on the AP, and the mode change took it away
    if (softAPActive)
    {
      if (!setupApUntil) stopSoftAP();   // setup AP by hand: stays until its time is up
      MDNS.end();
    }
    onWiFiConnected();
  }
  else addLogMessage("[WiFi Task] Switch to slot " + String(slot) + " failed, keeping the old connection");
  switchState.store(ok ? WIFI_SWITCH_OK : WIFI_SWITCH_FAILED);
}

/*
 * TASK: WiFi Connection Monitor
 * Priority: High - Network connectivity is important
 *
 * Tries all WiFi slots (Default, 1-5) in order.
 * Falls back to Soft AP if no slot connects after max retries.
 */
void wifiTask(void *parameter)
{
  addLogMessage("[WiFi Task] Started");
  publishMqtt(mqttWifiTaskTopic.c_str(), "{\"event\":\"started\"}");

  extern uint8_t wifiMaxRetries;
  int retryCount = 0;

  // Let the modem start first. Starting the Wi-Fi radio and associating draws current peaks of
  // several hundred mA; on a battery or a weak USB supply that lands on the modem reset and handshake
  // and the version read failed. The modem task sets mmdvmReady when its init is done (about 5 s,
  // 10 s at most here). Boards without a modem get there too: mmdvmReady is set even with no answer.
  // By Fernando Francisco Azevedo (fernandofatech), esp32-mmdvm-hotspot-ce issue #63.
  {
    extern bool mmdvmReady;
    unsigned long t0 = millis();
    while (!mmdvmReady && millis() - t0 < 10000) vTaskDelay(pdMS_TO_TICKS(100));
    addLogMessage("[WiFi Task] Starting after the modem init (" + String((millis() - t0) / 1000.0, 1) + " s)");
  }

  WiFi.mode(WIFI_STA);

  // Initial connection - try all slots
  if (tryAllSlots())
  {
    onWiFiConnected();
    retryCount = 0;
  }
  else if (!ethConnected && !setupApWaiting())
  {
    retryCount++;
    addLogMessage("[WiFi Task] All slots failed (attempt " + String(retryCount) + "/" + String(wifiMaxRetries) + ")");
    publishMqtt(mqttWifiTaskTopic.c_str(),
                "{\"event\":\"all_slots_failed\",\"attempt\":" + String(retryCount) +
                ",\"max\":" + String(wifiMaxRetries) + "}");
  }

  // Monitor connection
  while (true)
  {
    if (tryRequested() || switchRequested()) wifiScanHold(0);   // a network was chosen: no more waiting

    // New credentials from Improv (web flasher) go before everything else
    if (tryRequested())
    {
      handleTryRequest();
      if (WiFi.status() == WL_CONNECTED)
        retryCount = 0;
    }

    // Switch to a different saved slot (TFT Wi-Fi networks screen)
    if (switchRequested())
    {
      handleSwitchRequest();
      if (WiFi.status() == WL_CONNECTED)
        retryCount = 0;
    }

    // Leave setup (web Wi-Fi page): phone setup off, AP off when nothing is connected, retries from the start
    if (leaveSetupAt && (long)(millis() - leaveSetupAt) >= 0)
    {
      leaveSetupAt = 0;
      setupApUntil = 0;
      retryCount = 0;
      addLogMessage("[WiFi Task] Leaving setup (web page): trying the saved networks again");
      if (softAPActive && WiFi.status() != WL_CONNECTED && !ethConnected)
      {
        stopSoftAP();
        MDNS.end(); // was started on the AP; onWiFiConnected() starts it again for the station
      }
    }

    // Setup AP by hand (screen "Set up with phone"): start it now; at the end of its time keep it while
    // a phone is still on it, else back to normal - the AP goes off below, or stays as the usual fallback
    static bool setupApWasOn = false;
    if (setupApUntil)
    {
      if ((long)(millis() - setupApUntil) >= 0)
      {
        if (softAPActive && WiFi.softAPgetStationNum() > 0)
          setupApUntil = (millis() + 60000UL) | 1;
        else
          setupApUntil = 0;
      }
      else if (!softAPActive)
      {
        addLogMessage("[WiFi Task] Set up with phone: starting the setup access point (screen menu)");
        if (WiFi.status() != WL_CONNECTED)
          WiFi.disconnect(false, false); // a station still searching would pull the AP from channel to channel
        startSoftAP();
      }
      setupApWasOn = true;
    }
    if (setupApWasOn && !setupApUntil)
    {
      setupApWasOn = false;
      addLogMessage("[WiFi Task] Set up with phone: ended");
      // Not the normal fallback (saved networks were not all tried yet): AP off, so the retries go on
      if (softAPActive && WiFi.status() != WL_CONNECTED && !ethConnected && retryCount < wifiMaxRetries)
      {
        stopSoftAP();
        MDNS.end(); // was started on the AP; onWiFiConnected() starts it again for the station
      }
    }

    // Check if we should start Soft AP (no WiFi, no Ethernet, max retries reached)
    if (WiFi.status() != WL_CONNECTED && !ethConnected && retryCount >= wifiMaxRetries)
    {
      startSoftAP();
    }

    // Stop Soft AP if we have network connectivity (not the setup AP by hand: that has its own time)
    if (softAPActive && !setupApUntil && (WiFi.status() == WL_CONNECTED || ethConnected))
    {
      stopSoftAP();
      retryCount = 0;
    }

    // Reconnect if WiFi lost and no AP/Ethernet
    if (WiFi.status() != WL_CONNECTED && !softAPActive && !ethConnected && !wifiScanHeld())
    {
      addLogMessage("[WiFi Task] Connection lost! Trying all slots...");
      publishMqtt(mqttWifiTaskTopic.c_str(), "{\"event\":\"connection_lost\"}");

      if (tryAllSlots())
      {
        onWiFiConnected();
        retryCount = 0;
      }
      else if (!ethConnected && !wifiScanHeld() && !setupApWaiting())
      {
        retryCount++;
        addLogMessage("[WiFi Task] All slots failed (attempt " + String(retryCount) + "/" + String(wifiMaxRetries) + ")");
        publishMqtt(mqttWifiTaskTopic.c_str(),
                    "{\"event\":\"all_slots_failed\",\"attempt\":" + String(retryCount) +
                    ",\"max\":" + String(wifiMaxRetries) + "}");
      }
    }

    // Reset retry count if Ethernet is connected
    if (ethConnected && retryCount > 0)
    {
      retryCount = 0;
    }

    // Check every 5 seconds
    vTaskDelay(WIFI_CHECK_INTERVAL / portTICK_PERIOD_MS);
  }
}
