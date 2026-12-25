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
 * web_handlers_wifi.cpp - WiFi Scan & Slot Routes
 *
 * All routes registered here use the global `server` object (extern WebServer server).
 *
 * Routes:
 *   /api/wifiscan        - scan WiFi networks (JSON)
 *   /api/get-wifi-slot   - read one WiFi credential slot
 *   /api/save-wifi-slot  - write one WiFi credential slot
 *   /api/reset-wifi-slot - reset one slot to config.h defaults
 *   /api/wifi-connect-now    - try a network now (no reboot), saved in the slot only when it connects
 *   /api/wifi-connect-status - result of that try (polled by the page)
 *   /api/wifi-leave-setup    - end the setup access point, try the saved networks again
 *
 * NVS utilities (list-nvs-namespaces, prefs-reset) → web_handlers_nvs.cpp
 */

#include "src/web/handlers/web_handlers_wifi.h"
#include "src/system/system_webserver.h"   // extern WebServer server
#include "include/config.h"            // compile-time defaults + WIFI_SLOT_* constants
#include "src/system/system_wifi.h"
#include "src/system/system_logger.h"   // addLogMessage()
#include "src/system/sdcard_handlers.h"  // jsonEscape()
#include <WiFi.h>                      // WiFi.scanNetworks() etc.

#define WIFI_SLOT_COUNT 6
extern String wifiSlotLabel[WIFI_SLOT_COUNT];
extern String wifiSlotSsid[WIFI_SLOT_COUNT];
extern String wifiSlotPass[WIFI_SLOT_COUNT];
extern void saveSettings();

void registerWifiRoutes()
{
  // API: Scan for available WiFi networks
  server.on("/api/wifiscan", HTTP_GET, []()
            {
    int n = wifiScanSync();                      // pauses reconnect attempts, retries a failed scan
    String json = "{\"networks\":[";
    for (int i = 0; i < n; ++i) {
      if (i > 0) json += ",";
      String ssid = jsonEscape(WiFi.SSID(i));
      String enc = (WiFi.encryptionType(i) == WIFI_AUTH_OPEN) ? "Open" : "Secured";
      json += "{";
      json += "\"ssid\":\"" + ssid + "\",";
      json += "\"rssi\":" + String(WiFi.RSSI(i)) + ",";
      json += "\"encryption\":\"" + enc + "\"";
      json += "}";
    }
    json += "]}";
    server.send(200, "application/json", json);
    WiFi.scanDelete(); });

  // API: Get WiFi slot data (label, ssid, password) for a given slot index
  server.on("/api/get-wifi-slot", HTTP_GET, []()
            {
    int slot = 0;
    if (server.hasArg("slot")) {
      slot = server.arg("slot").toInt();
    }
    if (slot < 0 || slot >= WIFI_SLOT_COUNT) {
      server.send(400, "application/json", "{\"error\":\"Invalid slot\"}");
      return;
    }
    String json = "{";
    json += "\"label\":\"" + jsonEscape(wifiSlotLabel[slot]) + "\",";
    json += "\"ssid\":\"" + jsonEscape(wifiSlotSsid[slot]) + "\",";
    json += "\"password\":\"" + jsonEscape(wifiSlotPass[slot]) + "\"";
    json += "}";
    server.send(200, "application/json", json); });

  // Save WiFi slot
  server.on("/api/save-wifi-slot", HTTP_POST, []()
            {
    int slot = 0;
    if (server.hasArg("slot")) {
      slot = server.arg("slot").toInt();
    }
    if (slot < 0 || slot >= WIFI_SLOT_COUNT) {
      server.send(400, "text/plain", "Invalid slot");
      return;
    }
    if (server.hasArg("label")) wifiSlotLabel[slot] = server.arg("label");
    if (server.hasArg("ssid")) wifiSlotSsid[slot] = server.arg("ssid");
    if (server.hasArg("password")) wifiSlotPass[slot] = server.arg("password");
    saveSettings();
    server.send(200, "text/plain", "WiFi slot " + String(slot) + " saved"); });

  // Reset WiFi slot to config.h defaults
  server.on("/api/reset-wifi-slot", HTTP_POST, []()
            {
    int slot = 0;
    if (server.hasArg("slot")) {
      slot = server.arg("slot").toInt();
    }
    if (slot < 0 || slot >= WIFI_SLOT_COUNT) {
      server.send(400, "application/json", "{\"error\":\"Invalid slot\"}");
      return;
    }
    const char* defLabels[] = { WIFI_SLOT_LABEL, WIFI_SLOT1_LABEL, WIFI_SLOT2_LABEL, WIFI_SLOT3_LABEL, WIFI_SLOT4_LABEL, WIFI_SLOT5_LABEL };
    const char* defSsids[]  = { WIFI_SSID, WIFI_SSID1, WIFI_SSID2, WIFI_SSID3, WIFI_SSID4, WIFI_SSID5 };
    const char* defPasses[] = { WIFI_PASSWORD, WIFI_PASSWORD1, WIFI_PASSWORD2, WIFI_PASSWORD3, WIFI_PASSWORD4, WIFI_PASSWORD5 };
    wifiSlotLabel[slot] = defLabels[slot];
    wifiSlotSsid[slot]  = defSsids[slot];
    wifiSlotPass[slot]  = defPasses[slot];
    saveSettings();
    String json = "{\"label\":\"" + jsonEscape(wifiSlotLabel[slot]) + "\",\"ssid\":\"" + jsonEscape(wifiSlotSsid[slot]) + "\",\"password\":\"" + jsonEscape(wifiSlotPass[slot]) + "\"}";
    server.send(200, "application/json", json); });

  // Connect now: the WiFi task tries the network at once (wifiRequestTry, as the TFT screen and Improv
  // do). Only when it connects it is saved in the chosen slot; otherwise the old settings stay.
  server.on("/api/wifi-connect-now", HTTP_POST, []()
            {
    int slot = server.hasArg("slot") ? server.arg("slot").toInt() : 0;
    String ssid = server.arg("ssid"), pass = server.arg("password"), label = server.arg("label");
    if (slot < 0 || slot >= WIFI_SLOT_COUNT) { server.send(400, "text/plain", "Invalid slot"); return; }
    if (ssid.isEmpty() || ssid.length() > 32) { server.send(400, "text/plain", "The network name must be 1-32 characters"); return; }
    if (pass.length() > 63 || (pass.length() > 0 && pass.length() < 8)) {
      server.send(400, "text/plain", "The password must be 8-63 characters (or empty for an open network)");
      return;
    }
    if (label.length() > 20) label = label.substring(0, 20);
    // Asked over the setup AP: keep it up for a while, so the phone still sees the result after the
    // hotspot has connected (a connect would otherwise close it). Ends by itself as phone setup does.
    if (softAPActive && !wifiSetupApOn()) wifiSetupApStart(120000UL);
    if (!wifiRequestTry(ssid, pass, slot, label)) { server.send(409, "text/plain", "Already trying a network, wait a moment"); return; }
    addLogMessage("[WebServer] Connect now (Wi-Fi page): " + ssid + ", slot " + String(slot));
    server.send(200, "application/json", "{\"ok\":true}"); });

  server.on("/api/wifi-connect-status", HTTP_GET, []()
            {
    static const char *const NAMES[] = { "idle", "requested", "busy", "ok", "failed" };
    WifiTryState st = wifiTryState();
    bool up = WiFi.status() == WL_CONNECTED;
    String json = "{\"state\":\"" + String(NAMES[st <= WIFI_TRY_FAILED ? st : 0]) + "\"";
    json += ",\"slot\":" + String(wifiTrySavedSlot());
    json += ",\"ssid\":\"" + (up ? jsonEscape(WiFi.SSID()) : String("")) + "\"";
    json += ",\"ip\":\"" + (up ? WiFi.localIP().toString() : String("")) + "\"";
    json += ",\"ap\":" + String(softAPActive ? "true" : "false") + "}";
    server.send(200, "application/json", json); });

  // Save and leave setup: the page saved the slot first; this ends the setup AP (2 s from now, so this
  // answer still reaches the phone) and the hotspot tries the saved networks again, the new one included
  server.on("/api/wifi-leave-setup", HTTP_POST, []()
            {
    wifiLeaveSetup();
    addLogMessage("[WebServer] Save and leave setup (Wi-Fi page)");
    server.send(200, "text/plain", "Saved. The setup Wi-Fi closes now and the hotspot tries its saved networks again."); });
}
