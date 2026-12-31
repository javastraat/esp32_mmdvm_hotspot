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
 * web_handlers_setup.cpp - Setup wizard routes (see web_handlers_setup.h)
 */

#include "src/web/handlers/web_handlers_setup.h"
#include "src/web/handlers/web_handlers_wifi.h"   // sendWifiScanJson()
#include "src/system/system_dmrhostdir.h"   // dmrServerFind()
#include "src/system/system_wifi.h"             // wifiSlotFor(), WIFI_SLOT_COUNT
#include "src/system/system_webserver.h"
#include "src/system/system_logger.h"
#include "src/web/include/board_presets.h"
#include "src/boards/board.h"
#include "src/mmdvm/mmdvm_mode.h"           // the mode for the next boot
#include "src/mmdvm/mmdvm_nxdn.h"           // RAN
#include "src/mmdvm/mmdvm_p25.h"            // NAC
#include "include/config.h"

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>

extern String   userCallsign;
extern uint32_t userDmrId;
extern uint8_t  userDmrSsid;
extern String   hotspotCallsign;
extern String   dmrServer;
extern String   dmrServer2;
extern String   dmrPassword;
extern bool     dmrServerEspNow;
extern bool     modeDmrEnabled;
extern uint32_t dmrRxFreq;
extern uint32_t dmrTxFreq;
extern uint8_t  dmrColorCode;
extern String   hotspotLatitude;
extern String   hotspotLongitude;
extern String   hotspotLocation;
extern int      mmdvmRxPin, mmdvmTxPin, mmdvmBootPin, mmdvmResetPin, mmdvmWakeupPin;
extern bool     tftFlip;
extern int      encoderAPin, encoderBPin;
extern uint16_t dmrApiTimeout;
extern String   ntpTimezone;
extern bool     ntpEnabled;
extern void     saveSettings();
extern String   wifiSlotLabel[WIFI_SLOT_COUNT];
extern String   wifiSlotSsid[WIFI_SLOT_COUNT];
extern String   wifiSlotPass[WIFI_SLOT_COUNT];

bool setupNeeded() { return userCallsign == DMR_CALLSIGN; }

static bool validCoordinate(const String &s, float limit) {
  if (s.isEmpty()) return true;
  char *end = nullptr;
  float v = strtof(s.c_str(), &end);
  return end && *end == '\0' && v >= -limit && v <= limit;
}

static void handleSetupSave() {
  String cs = server.arg("callsign");
  cs.trim();
  cs.toUpperCase();
  uint32_t id   = strtoul(server.arg("dmrid").c_str(), nullptr, 10);
  long     ssid = server.arg("ssid").toInt();
  String   srv  = server.arg("server");
  srv.trim();
  String   pass = server.arg("password");
  uint32_t freq = strtoul(server.arg("freq").c_str(), nullptr, 10);
  long     cc   = server.arg("cc").toInt();
  int      board = server.hasArg("board") ? server.arg("board").toInt() : -1;
  String   lat = server.arg("lat"), lon = server.arg("lon"), loc = server.arg("loc");
  lat.trim(); lon.trim(); loc.trim();
  // The radio + where to talk, as a mode key (old pages without it: DMR on BrandMeister)
  uint8_t  mode = server.hasArg("mode") ? mmdvmModeFromName(server.arg("mode").c_str()) : (uint8_t)MMDVM_MODE_DMR;
  // DMR talkgroups: the modes whose network is the DMR one (BrandMeister / TGIF)
  bool     dmrNet = mode == MMDVM_MODE_DMR || mode == MMDVM_MODE_YSF2DMR || mode == MMDVM_MODE_NXDN2DMR;
  long     ran = server.hasArg("ran") ? server.arg("ran").toInt() : -1;
  String   nacArg = server.arg("nac");
  nacArg.trim();
  char    *nacEnd = nullptr;
  long     nac = nacArg.length() ? strtol(nacArg.c_str(), &nacEnd, 16) : -1;
  if (nacArg.length() && *nacEnd) nac = -2;
  // Wi-Fi (the wizard opened over the setup AP shows this step; empty = keep the saved networks)
  String   wSsid = server.arg("wifi_ssid"), wPass = server.arg("wifi_pass");

  bool csOk = cs.length() >= 3 && cs.length() <= 10;
  for (size_t i = 0; i < cs.length(); i++) if (!isalnum((unsigned char)cs[i])) csOk = false;
  const char *err = nullptr;
  if (!csOk || cs == DMR_CALLSIGN)               err = "Enter your own callsign (3-10 letters/digits).";
  else if (id < 1 || id > 9999999)               err = "DMR ID must be 1-7 digits.";
  else if (server.arg("ssid").isEmpty() || ssid < 0 || ssid > 99) err = "ESSID must be 0-99.";
  else if (mode == MMDVM_MODE_NONE || !mmdvmModeImplemented(mode)) err = "Pick your radio and where you want to talk.";
  else if (dmrNet && srv.isEmpty())              err = "Choose a BrandMeister server.";
  else if (dmrNet && pass.isEmpty())             err = "Enter your BrandMeister hotspot password.";
  else if (freq < 100000000UL || freq > 1000000000UL) err = "Frequency out of range.";
  else if (cc < 1 || cc > 15)                    err = "Colour code must be 1-15.";
  else if (ran < -1 || ran > 63)                 err = "RAN must be 0-63.";
  else if (nac < -1 || nac > 0xFFF)              err = "NAC is 3 hex digits (000-FFF).";
  else if (!validCoordinate(lat, 90) || !validCoordinate(lon, 180)) err = "Latitude/longitude: decimal degrees, e.g. 51.5000 / -0.1200.";
  else if (board >= PIN_PRESET_COUNT)            err = "Unknown board.";
  else if (board >= 0 && PIN_PRESETS[board].tft != (bool)BOARD_HAS_TFT)
                                                 err = "This board needs the other firmware (web flasher).";
  else if (wSsid.length() > 32)                  err = "Wi-Fi network name: at most 32 characters.";
  else if (wSsid.length() && (wPass.length() > 63 || (wPass.length() && wPass.length() < 8)))
                                                 err = "Wi-Fi password: 8-63 characters (empty for an open network).";
  if (err) { server.send(400, "text/plain", err); return; }

  // Station: the callsign goes everywhere a callsign is used
  userCallsign    = cs;
  hotspotCallsign = cs;
  userDmrId       = id;
  userDmrSsid     = (uint8_t)ssid;

  // The active mode after the reboot (the legacy "DMR on" flag follows it at boot)
  modeDmrEnabled = mmdvmModemMode(mode) == MMDVM_MODE_DMR;
  mmdvmSaveBootMode(mode);

  // BrandMeister: only for DMR talkgroups (a reflector mode keeps the DMR settings as they are)
  if (dmrNet) {
    dmrServerEspNow = false;
    // The backup server belongs to the network of the old server: keep it only when that stays the same
    const BMServer *was = dmrServerFind(dmrServer), *is = dmrServerFind(srv);
    if (srv.equalsIgnoreCase(dmrServer2) ||
        !(srv.equalsIgnoreCase(dmrServer) || (was && is && !strcmp(was->network, is->network)))) dmrServer2 = "";
    dmrServer       = srv;
    dmrPassword     = pass;
  }

  // Radio (simplex)
  dmrRxFreq    = freq;
  dmrTxFreq    = freq;
  dmrColorCode = (uint8_t)cc;
  if (ran >= 0 && ran != (long)(nxdnLink.s.code & 0x3F)) { nxdnLink.s.code = (uint16_t)ran; nxdnLink.save(); }
  if (nac >= 0 && nac != (long)(p25Link.s.code & 0xFFF)) { p25Link.s.code = (uint16_t)nac; p25Link.save(); }

  // Board preset (-1 = keep the current pins)
  if (board >= 0) {
    const PinPreset &p = PIN_PRESETS[board];
    mmdvmRxPin = p.rx; mmdvmTxPin = p.tx; mmdvmBootPin = p.boot; mmdvmResetPin = p.reset; mmdvmWakeupPin = p.wakeup;
    tftFlip = p.flip != 0;
    encoderAPin = p.encA; encoderBPin = p.encB;
  }

  // Location (only what was filled in)
  if (!lat.isEmpty()) hotspotLatitude = lat;
  if (!lon.isEmpty()) hotspotLongitude = lon;
  if (!loc.isEmpty()) hotspotLocation = loc;

  // Time zone (POSIX rule from the list; "" = custom offsets, kept as they are)
  if (server.hasArg("tz")) {
    String tz = server.arg("tz");
    tz.trim();
    if (tz.length() <= 60 && tz.indexOf('\'') < 0 && tz.indexOf('"') < 0) ntpTimezone = tz;
  }

  // Wi-Fi: the slot that has this network already (new password), else a free one (as the TFT screen does)
  int wSlot = -1;
  if (wSsid.length()) {
    bool replaces = false;
    wSlot = wifiSlotFor(wSsid, &replaces);
    if (replaces || wifiSlotSsid[wSlot] != wSsid || wifiSlotLabel[wSlot].isEmpty()) wifiSlotLabel[wSlot] = wSsid.substring(0, 20);
    wifiSlotSsid[wSlot] = wSsid;
    wifiSlotPass[wSlot] = wPass;
  }

  saveSettings();
  if (wSlot >= 0) addLogMessage("[Setup] Wi-Fi: " + wSsid + " saved in slot " + String(wSlot));
  addLogMessage("[Setup] Saved: " + cs + "-" + String(ssid) + " / " + String(id) + ", " + mmdvmModeName(mode) + ", " +
                (dmrNet ? srv + ", " : String("")) +
                String(freq) + " Hz CC" + String(cc) + (board >= 0 ? String(", board: ") + PIN_PRESETS[board].name : String("")));
  server.send(200, "text/plain", "Saved for " + cs + ". Rebooting...");
  vTaskDelay(pdMS_TO_TICKS(500));
  ESP.restart();
}

// DMR IDs registered for a callsign: {"results":[{"id":1234567,"name":"John"}, ...]} or {"error":"..."}
static void handleSetupLookup() {
  String cs = server.arg("callsign");
  cs.trim();
  cs.toUpperCase();
  bool ok = cs.length() >= 3 && cs.length() <= 10;
  for (size_t i = 0; i < cs.length(); i++) if (!isalnum((unsigned char)cs[i])) ok = false;
  if (!ok) { server.send(400, "application/json", "{\"error\":\"Invalid callsign\"}"); return; }
  if (WiFi.status() != WL_CONNECTED) {
    server.send(200, "application/json", "{\"error\":\"No internet connection (setup network). Type your DMR ID.\"}");
    return;
  }

  WiFiClientSecure client;
  client.setInsecure();   // public lookup, same as the DMR user lookup
  HTTPClient http;
  http.begin(client, "https://radioid.net/api/dmr/user/?callsign=" + cs);
  http.setTimeout(max<uint16_t>(dmrApiTimeout, 5000));
  int code = http.GET();
  if (code != 200) {
    http.end();
    server.send(200, "application/json", "{\"error\":\"radioid.net did not answer (HTTP " + String(code) + ")\"}");
    return;
  }
  JsonDocument filter;
  filter["results"][0]["id"] = true;
  filter["results"][0]["fname"] = true;
  filter["results"][0]["callsign"] = true;
  JsonDocument doc;
  DeserializationError e = deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter));
  http.end();
  if (e) { server.send(200, "application/json", "{\"error\":\"Unexpected answer from radioid.net\"}"); return; }

  JsonDocument out;
  JsonArray results = out["results"].to<JsonArray>();
  for (JsonObject r : doc["results"].as<JsonArray>()) {
    if (!cs.equalsIgnoreCase(r["callsign"] | "")) continue;
    JsonObject o = results.add<JsonObject>();
    o["id"] = r["id"] | 0;
    o["name"] = r["fname"] | "";
  }
  String body;
  serializeJson(out, body);
  server.send(200, "application/json", body);
}

void registerSetupRoutes() {
  // the page itself (/setup) is served by system_webserver.cpp, where all page headers live
  server.on("/api/setup", HTTP_POST, handleSetupSave);
  server.on("/api/setup/lookup", HTTP_GET, handleSetupLookup);
  // Wi-Fi scan for the wizard's Wi-Fi step: under /api/setup, so a new hotspot answers it without a login
  // (like the rest of the wizard; /api/wifiscan needs one)
  server.on("/api/setup/wifiscan", HTTP_GET, sendWifiScanJson);
}
