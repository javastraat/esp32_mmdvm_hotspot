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
#include "src/mmdvm/mmdvm_ysf.h"       // ysfLinked()

// Forward declaration only — the page headers define functions in the header body,
// so including them in multiple .cpp files causes duplicate symbol errors at link time.
extern String getSystemStatusAPIJSON();

// Runtime mode flags (defined in esp32-rtos-mmdvm.ino)
extern bool modeDmrEnabled;
extern bool modeDstarEnabled;
extern bool modeYsfEnabled;
extern bool modeP25Enabled;
extern bool modeNxdnEnabled;
extern bool modePocsagEnabled;
extern bool dapnetEnabled;
extern bool mqttEnabled;
extern bool mqttConnected;
extern unsigned long lastMqttAttempt;
extern void saveSettings();

// Runtime connection status (defined in mmdvm task files)
extern volatile bool dmrLoggedIn;
extern volatile bool dapnetLoggedIn;
extern bool dmrServerEspNow;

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
  server.on("/api/restart-mmdvm", HTTP_POST, []()
            {
    extern TaskHandle_t dmrTaskHandle, dstarTaskHandle, ysfTaskHandle;
    extern TaskHandle_t p25TaskHandle, nxdnTaskHandle, pocsagTaskHandle;
    extern void initDmrTask(), initDstarTask();
    extern void initP25Task(), initNxdnTask(), initPocsagTask();

    // Stop all running mode tasks
    if (dmrTaskHandle != NULL) {
      vTaskDelete(dmrTaskHandle);
      dmrTaskHandle = NULL;
    }
    if (dstarTaskHandle != NULL) {
      vTaskDelete(dstarTaskHandle);
      dstarTaskHandle = NULL;
    }
    if (ysfTaskHandle != NULL) {
      vTaskDelete(ysfTaskHandle);
      ysfTaskHandle = NULL;
    }
    if (p25TaskHandle != NULL) {
      vTaskDelete(p25TaskHandle);
      p25TaskHandle = NULL;
    }
    if (nxdnTaskHandle != NULL) {
      vTaskDelete(nxdnTaskHandle);
      nxdnTaskHandle = NULL;
    }
    if (pocsagTaskHandle != NULL) {
      vTaskDelete(pocsagTaskHandle);
      pocsagTaskHandle = NULL;
    }
    addLogMessage("[Admin] All MMDVM mode tasks stopped");

    // Restart only enabled modes
    int started = 0;
    {                                  // always: the DMR task parks itself when another mode is active
      initDmrTask();
      started++;
    }
    if (modeDstarEnabled) {
      initDstarTask();
      started++;
    }
    if (modeYsfEnabled) started++;     // YSF runs in the multi-mode core task (never stopped here)
    if (modeP25Enabled) {
      initP25Task();
      started++;
    }
    if (modeNxdnEnabled) {
      initNxdnTask();
      started++;
    }
    if (modePocsagEnabled) {
      initPocsagTask();
      started++;
    }

    addLogMessage("[Admin] MMDVM restarted: " + String(started) + " mode(s) enabled");
    server.send(200, "text/plain", "MMDVM restarted: " + String(started) + " mode(s) started"); });

  // Restart MQTT task (only if enabled)
  server.on("/api/restart-mqtt", HTTP_POST, []()
            {
    extern TaskHandle_t mqttTaskHandle;
    extern void initMqttTask();
    extern PubSubClient mqttClient;
    extern bool mqttConnected;
    extern unsigned long lastMqttAttempt;

    // Always stop if running
    if (mqttTaskHandle != NULL) {
      vTaskDelete(mqttTaskHandle);
      mqttTaskHandle = NULL;
      mqttClient.disconnect();
      mqttConnected = false;
      addLogMessage("[Admin] MQTT task stopped");
    }

    if (mqttEnabled) {
      lastMqttAttempt = 0;
      initMqttTask();
      addLogMessage("[Admin] MQTT task restarted");
      server.send(200, "text/plain", "MQTT service restarted");
    } else {
      server.send(200, "text/plain", "MQTT is disabled - task not started");
    } });

  // Restart all services (MMDVM modes + MQTT)
  server.on("/api/restart-services", HTTP_POST, []()
            {
    extern TaskHandle_t dmrTaskHandle, dstarTaskHandle, ysfTaskHandle;
    extern TaskHandle_t p25TaskHandle, nxdnTaskHandle, pocsagTaskHandle;
    extern TaskHandle_t mqttTaskHandle;
    extern void initDmrTask(), initDstarTask();
    extern void initP25Task(), initNxdnTask(), initPocsagTask();
    extern void initMqttTask();
    extern PubSubClient mqttClient;
    extern bool mqttConnected;
    extern unsigned long lastMqttAttempt;

    // Stop all mode tasks
    if (dmrTaskHandle != NULL) {
      vTaskDelete(dmrTaskHandle);
      dmrTaskHandle = NULL;
    }
    if (dstarTaskHandle != NULL) {
      vTaskDelete(dstarTaskHandle);
      dstarTaskHandle = NULL;
    }
    if (ysfTaskHandle != NULL) {
      vTaskDelete(ysfTaskHandle);
      ysfTaskHandle = NULL;
    }
    if (p25TaskHandle != NULL) {
      vTaskDelete(p25TaskHandle);
      p25TaskHandle = NULL;
    }
    if (nxdnTaskHandle != NULL) {
      vTaskDelete(nxdnTaskHandle);
      nxdnTaskHandle = NULL;
    }
    if (pocsagTaskHandle != NULL) {
      vTaskDelete(pocsagTaskHandle);
      pocsagTaskHandle = NULL;
    }

    // Stop MQTT
    if (mqttTaskHandle != NULL) {
      vTaskDelete(mqttTaskHandle);
      mqttTaskHandle = NULL;
      mqttClient.disconnect();
      mqttConnected = false;
    }
    addLogMessage("[Admin] All services stopped");

    // Restart only enabled modes
    int started = 0;
    {                                  // always: the DMR task parks itself when another mode is active
      initDmrTask();
      started++;
    }
    if (modeDstarEnabled) {
      initDstarTask();
      started++;
    }
    if (modeYsfEnabled) started++;     // YSF runs in the multi-mode core task (never stopped here)
    if (modeP25Enabled) {
      initP25Task();
      started++;
    }
    if (modeNxdnEnabled) {
      initNxdnTask();
      started++;
    }
    if (modePocsagEnabled) {
      initPocsagTask();
      started++;
    }

    // Restart MQTT only if enabled
    if (mqttEnabled) {
      lastMqttAttempt = 0;
      initMqttTask();
    }

    addLogMessage("[Admin] Services restarted: " + String(started) + " mode(s)" + String(mqttEnabled ? " + MQTT" : ""));
    server.send(200, "text/plain", "Services restarted: " + String(started) + " mode(s)" + String(mqttEnabled ? " + MQTT" : "")); });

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
    else if (mode == "pocsag") modePocsagEnabled = enable;
    else if (mode == "dapnet") dapnetEnabled = enable;
    else {
      server.send(400, "text/plain", "ERROR: Unknown mode");
      return;
    }

    saveSettings();

    String action = enable ? "enabled" : "disabled";
    mode.toUpperCase();
    addLogMessage("[Settings] " + mode + " mode " + action);
    server.send(200, "text/plain", mode + " mode " + action + ". Reboot required for changes to take effect."); });

  // Reboot endpoint
  server.on("/api/reboot", HTTP_POST, []()
            {
    server.send(200, "text/plain", "Rebooting...");
    addLogMessage("[System] Reboot requested via web interface");
    delay(500);
    ESP.restart(); });

  // DMR activity: current call + last 15 history
  server.on("/api/dmr-activity", HTTP_GET, []()
            {
    server.send(200, "application/json", getDmrActivityJson()); });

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
    json += "{\"id\":\"mdns\",\"label\":\"mDNS\",\"enabled\":" + String(mdnsEnabled ? "true" : "false") + "}";
    json += "]";
    server.send(200, "application/json", json); });

  // Mode status: enabled flags + runtime connection state
  server.on("/api/mode-status", HTTP_GET, []()
            {
    String json = "[";
    // "nomodem": the mode is on but the modem gave no answer at init (see modemPresent)
    String noModem = modemPresent ? "" : ",\"nomodem\":true";
    json += "{\"id\":\"dmr\",\"label\":\"DMR\",\"enabled\":" + String(modeDmrEnabled ? "true" : "false") + ",\"connected\":" + String((dmrLoggedIn || dmrServerEspNow) ? "true" : "false") + (modeDmrEnabled ? noModem : "") + "},";
    json += "{\"id\":\"dstar\",\"label\":\"D-STAR\",\"enabled\":" + String(modeDstarEnabled ? "true" : "false") +
            ",\"implemented\":" + String(mmdvmModeImplemented(MMDVM_MODE_DSTAR) ? "true" : "false") + "},";
    json += "{\"id\":\"ysf\",\"label\":\"YSF\",\"enabled\":" + String(modeYsfEnabled ? "true" : "false") + ",\"connected\":" + String(ysfLinked() ? "true" : "false") + (modeYsfEnabled ? noModem : "") + "},";
    json += "{\"id\":\"p25\",\"label\":\"P25\",\"enabled\":" + String(modeP25Enabled ? "true" : "false") +
            ",\"implemented\":" + String(mmdvmModeImplemented(MMDVM_MODE_P25) ? "true" : "false") + "},";
    json += "{\"id\":\"nxdn\",\"label\":\"NXDN\",\"enabled\":" + String(modeNxdnEnabled ? "true" : "false") +
            ",\"implemented\":" + String(mmdvmModeImplemented(MMDVM_MODE_NXDN) ? "true" : "false") + "},";
    json += "{\"id\":\"pocsag\",\"label\":\"POCSAG\",\"enabled\":" + String(modePocsagEnabled ? "true" : "false") + (modePocsagEnabled ? noModem : "") + "}";
    json += "]";
    server.send(200, "application/json", json); });
}
