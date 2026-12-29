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
 * system_telemetry.cpp - Optional usage report, see system_telemetry.h
 */

#include "src/system/system_telemetry.h"
#include "include/config.h"
#include "src/boards/board.h"
#include "src/mmdvm/mmdvm_mode.h"
#include "src/mmdvm/mmdvm_mode_logic.h"
#include "src/system/system_dirgate.h"       // radio quiet and enough internal RAM
#include "src/system/system_dmrhostdir.h"    // dmrNetworkName()
#include "src/system/system_logger.h"
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <esp_heap_caps.h>
#include <esp_random.h>
#include <esp_system.h>

extern String firmwareVersion, userCallsign, hotspotLatitude, hotspotLongitude;

static const char *const URL_REPORT = "https://hotspot.moretes.com/v1/ping";
static const char *const URL_FORGET = "https://hotspot.moretes.com/v1/forget";
static const char *const NVS_NS     = "telemetry";
static const unsigned long FIRST_MS = 60000UL;             // after boot, or after switching it on
static const unsigned long EVERY_MS = 6UL * 3600000UL;
static const unsigned long RETRY_MS = 30UL * 60000UL;      // no answer
static const unsigned long QUIET_MS = 5000UL;              // the radio has to be quiet for this long

static bool   on = false, onMap = false;
static bool   forget = false;                              // in NVS until the server has confirmed it
static String id;                                          // 32 hex digits, "" while off
static unsigned long lastTryMs = 0, waitMs = FIRST_MS;
static int    lastCode = 0;                                // 0 = nothing sent yet

static void save() {
  Preferences p;
  if (!p.begin(NVS_NS, false)) return;
  p.putBool("on", on);
  p.putBool("map", onMap);
  p.putBool("forget", forget);
  p.putString("id", id);
  p.end();
}

void telemetrySetup() {
  Preferences p;
  if (!p.begin(NVS_NS, true)) return;                      // never switched on
  on     = p.getBool("on", false);
  onMap  = p.getBool("map", false);
  forget = p.getBool("forget", false);
  id     = p.getString("id", "");
  p.end();
  if (id.length() != 32) on = forget = false;
}

void telemetryClear() {
  Preferences p;
  if (p.begin(NVS_NS, false)) { p.clear(); p.end(); }
}

bool telemetryOn()    { return on; }
bool telemetryOnMap() { return on && onMap; }

void telemetrySet(bool newOn, bool newMap) {
  if (newOn && id.length() != 32) {                        // also after "off": a new ID, no link with the old one
    char b[33];
    for (int i = 0; i < 4; i++) snprintf(b + i * 8, 9, "%08lx", (unsigned long)esp_random());
    id = b;
  }
  forget    = !newOn && id.length() == 32;
  on        = newOn;
  onMap     = newOn && newMap;
  lastTryMs = millis();
  waitMs    = newOn ? FIRST_MS : 0;
  lastCode  = 0;
  save();
  addLogMessage(String("[Telemetry] ") + (on ? (onMap ? "on, callsign on the map" : "on, anonymous") : "off"));
}

static const char *resetName() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON:  return "POWERON";
    case ESP_RST_SW:       return "SW";
    case ESP_RST_PANIC:    return "PANIC";
    case ESP_RST_INT_WDT:  return "INT_WDT";
    case ESP_RST_TASK_WDT: return "TASK_WDT";
    case ESP_RST_WDT:      return "WDT";
    case ESP_RST_BROWNOUT: return "BROWNOUT";
    default:               return "OTHER";
  }
}

String telemetryPayload() {
  if (!on) return "";
  JsonDocument d;
  d["id"]    = id;
  d["fw"]    = "original";                                 // this firmware; the server also has the CE edition
  d["v"]     = firmwareVersion;
  d["board"] = BOARD.id;
  d["up"]    = (uint32_t)(millis() / 1000);
  d["reset"] = resetName();
  d["heap"]  = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
  if (WiFi.status() == WL_CONNECTED) d["rssi"] = WiFi.RSSI();
  String mode = mmdvmModeKey(mmdvmActiveMode);
  mode.toUpperCase();
  d["modes"].to<JsonArray>().add(mode);
  String net = dmrNetworkName();                           // "" for a private server: its name stays here
  if (net.length()) d["nets"].to<JsonArray>().add(net);
  if (onMap && userCallsign.length()) {
    JsonObject m = d["map"].to<JsonObject>();
    m["call"] = userCallsign;
    float lat = hotspotLatitude.toFloat(), lon = hotspotLongitude.toFloat();
    if (lat != 0.0f || lon != 0.0f) {                      // rounded before it leaves: about 10 km
      m["lat"] = roundf(lat * 10.0f) / 10.0f;
      m["lon"] = roundf(lon * 10.0f) / 10.0f;
    }
  }
  String out;
  serializeJson(d, out);
  return out;
}

String telemetryState() {
  if (!on) return forget ? "off, the record on the server is being deleted" : "off";
  if (!lastCode) return "on, nothing sent yet";
  unsigned long min = (millis() - lastTryMs) / 60000UL;
  if (lastCode == 200) return "sent " + String(min) + " min ago";
  return "no answer from the server (" + String(lastCode) + "), tried " + String(min) + " min ago";
}

static int post(const char *url, const String &body) {
  WiFiClientSecure client;
  client.setInsecure();                                    // as the firmware check; nothing secret is in it
  HTTPClient http;
  http.setConnectTimeout(5000);
  http.setTimeout(8000);
  if (!http.begin(client, url)) return -1;
  http.addHeader("Content-Type", "application/json");
  int code = http.POST(body);
  http.end();
  return code;
}

void processTelemetry() {
  if (!on && !forget) return;
  if (millis() - lastTryMs < waitMs) return;
  // Not during a call, a list download or with little internal RAM: look again in the next loop
  if (dirGateQuietForMs() < QUIET_MS || dirGateWhyClosed().length()) return;

  int code = forget ? post(URL_FORGET, "{\"id\":\"" + id + "\"}") : post(URL_REPORT, telemetryPayload());
  lastTryMs = millis();
  waitMs    = code == 200 ? EVERY_MS : RETRY_MS;
  if (forget) {
    if (code == 200) { forget = false; id = ""; save(); }
    addLogMessage("[Telemetry] Delete my record (HTTP " + String(code) + ")");
    return;
  }
  lastCode = code;
  addLogMessage("[Telemetry] Report sent (HTTP " + String(code) + ")");
}
