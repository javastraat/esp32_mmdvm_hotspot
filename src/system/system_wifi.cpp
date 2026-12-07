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

bool wifiRequestTry(const String &ssid, const String &pass)
{
  uint8_t st = tryState.load();
  if (st == WIFI_TRY_REQUESTED || st == WIFI_TRY_BUSY)
    return false;
  strlcpy(trySsid, ssid.c_str(), sizeof(trySsid));
  strlcpy(tryPass, pass.c_str(), sizeof(tryPass));
  tryState.store(WIFI_TRY_REQUESTED);
  return true;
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

  // Start mDNS on AP
  if (mdnsEnabled)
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

/*
 * Try connecting to a single WiFi slot. Returns true if connected.
 * Checks for Ethernet connection and respects timeout.
 */
bool tryConnectSlot(int slot)
{
  if (wifiSlotSsid[slot].isEmpty())
    return false;

  extern uint8_t wifiMaxRetries;
  String label = wifiSlotLabel[slot].isEmpty() ? String(slot) : wifiSlotLabel[slot];
  addLogMessage("[WiFi Task] Trying slot " + String(slot) + " (" + label + "): " + wifiSlotSsid[slot]);
  publishMqtt(mqttWifiTaskTopic.c_str(),
              "{\"event\":\"connecting\",\"slot\":" + String(slot) +
              ",\"label\":\"" + label + "\",\"ssid\":\"" + wifiSlotSsid[slot] + "\"}");

  WiFi.disconnect();
  WiFi.begin(wifiSlotSsid[slot].c_str(), wifiSlotPass[slot].c_str());

  unsigned long startTime = millis();
  while (WiFi.status() != WL_CONNECTED)
  {
    if (tryRequested())
      return false; // new credentials (Improv) go first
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
    if (ethConnected || tryRequested())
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

  addLogMessage("[WiFi Task] Trying new WiFi settings (Improv): " + ssid);
  publishMqtt(mqttWifiTaskTopic.c_str(), "{\"event\":\"improv_connecting\",\"ssid\":\"" + ssid + "\"}");
  if (!softAPActive)
    WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  WiFi.begin(ssid.c_str(), pass.c_str());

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

  // Works: becomes slot 0 (Default) and is saved
  wifiSlotSsid[0] = ssid;
  wifiSlotPass[0] = pass;
  saveSettings();
  addLogMessage("[WiFi Task] New WiFi settings saved as slot 0 (Default)");

  if (softAPActive)
  {
    stopSoftAP();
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
  bool ok = tryConnectSlot(slot);
  if (ok) onWiFiConnected();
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

  WiFi.mode(WIFI_STA);

  // Initial connection - try all slots
  if (tryAllSlots())
  {
    onWiFiConnected();
    retryCount = 0;
  }
  else if (!ethConnected)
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

    // Check if we should start Soft AP (no WiFi, no Ethernet, max retries reached)
    if (WiFi.status() != WL_CONNECTED && !ethConnected && retryCount >= wifiMaxRetries)
    {
      startSoftAP();
    }

    // Stop Soft AP if we have network connectivity
    if (softAPActive && (WiFi.status() == WL_CONNECTED || ethConnected))
    {
      stopSoftAP();
      retryCount = 0;
    }

    // Reconnect if WiFi lost and no AP/Ethernet
    if (WiFi.status() != WL_CONNECTED && !softAPActive && !ethConnected)
    {
      addLogMessage("[WiFi Task] Connection lost! Trying all slots...");
      publishMqtt(mqttWifiTaskTopic.c_str(), "{\"event\":\"connection_lost\"}");

      if (tryAllSlots())
      {
        onWiFiConnected();
        retryCount = 0;
      }
      else if (!ethConnected)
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
