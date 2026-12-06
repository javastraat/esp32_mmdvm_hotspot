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
 * system_improv.cpp - Improv Wi-Fi over USB serial (see system_improv.h)
 */

#include "src/system/system_improv.h"
#include "src/system/system_wifi.h"
#include "src/system/system_origin.h"
#include "src/system/system_logger.h"
#include "src/web/handlers/web_handlers_setup.h"

#include <WiFi.h>
#include <vector>

extern String firmwareVersion;
extern String mdnsHostname;

namespace {

// Protocol constants (improv-wifi.com/serial)
const uint8_t IMPROV_VERSION = 1;

enum : uint8_t { TYPE_STATE = 0x01, TYPE_ERROR = 0x02, TYPE_RPC = 0x03, TYPE_RPC_RESULT = 0x04 };
enum : uint8_t { STATE_READY = 0x02, STATE_PROVISIONING = 0x03, STATE_PROVISIONED = 0x04 };
enum : uint8_t { ERR_NONE = 0x00, ERR_INVALID_RPC = 0x01, ERR_UNKNOWN_RPC = 0x02,
                 ERR_UNABLE_TO_CONNECT = 0x03, ERR_UNKNOWN = 0xFF };
enum : uint8_t { CMD_WIFI_SETTINGS = 0x01, CMD_GET_STATE = 0x02, CMD_GET_INFO = 0x03,
                 CMD_GET_NETWORKS = 0x04 };

const char HEADER[6] = { 'I', 'M', 'P', 'R', 'O', 'V' };

// Receive buffer: header (6) + version + type + length + up to 255 data bytes + checksum
uint8_t rx[6 + 3 + 255 + 1];
size_t  rxLen = 0;

bool     provisioning = false;      // waiting for the WiFi task's result
uint32_t provisioningSince = 0;
const uint32_t PROVISION_TIMEOUT_MS = 40000;   // WiFi task tries for WIFI_CONNECT_TIMEOUT (15 s)

void sendPacket(uint8_t type, const uint8_t *data, uint8_t len) {
  uint8_t buf[6 + 3 + 255 + 2];
  size_t n = 0;
  memcpy(buf, HEADER, 6); n = 6;
  buf[n++] = IMPROV_VERSION;
  buf[n++] = type;
  buf[n++] = len;
  memcpy(buf + n, data, len); n += len;
  uint8_t sum = 0;
  for (size_t i = 0; i < n; i++) sum += buf[i];
  buf[n++] = sum;
  buf[n++] = '\n';
  Serial.write(buf, n);              // one write, so log lines from other tasks do not split it
  Serial.flush();
}

void sendState(uint8_t state) { sendPacket(TYPE_STATE, &state, 1); }
void sendError(uint8_t err)   { sendPacket(TYPE_ERROR, &err, 1); }

// RPC result: command | total length | (string length | string)...
void sendResult(uint8_t cmd, const std::vector<String> &strings) {
  uint8_t data[255];
  size_t n = 2;
  for (const String &s : strings) {
    if (n + 1 > sizeof(data)) break;
    size_t len = min((size_t)s.length(), sizeof(data) - n - 1);   // cut a string that does not fit
    data[n++] = (uint8_t)len;
    memcpy(data + n, s.c_str(), len);
    n += len;
  }
  data[0] = cmd;
  data[1] = (uint8_t)(n - 2);
  sendPacket(TYPE_RPC_RESULT, data, (uint8_t)n);
}

// Where "Visit device" in the web flasher goes: the setup wizard while the hotspot is not set up yet
String deviceUrl() {
  return "http://" + WiFi.localIP().toString() + (setupNeeded() ? "/setup" : "/");
}

void handleRpc(const uint8_t *data, uint8_t len) {
  if (len < 2 || data[1] != len - 2) { sendError(ERR_INVALID_RPC); return; }
  const uint8_t cmd = data[0];
  const uint8_t *p = data + 2;
  const uint8_t plen = data[1];

  switch (cmd) {
    case CMD_WIFI_SETTINGS: {
      // ssid length | ssid | password length | password
      if (plen < 1 || p[0] == 0 || p[0] > 32 || 1 + p[0] + 1 > plen) { sendError(ERR_INVALID_RPC); return; }
      uint8_t ssidLen = p[0];
      uint8_t passLen = p[1 + ssidLen];
      if (passLen > 64 || 1 + ssidLen + 1 + passLen > plen) { sendError(ERR_INVALID_RPC); return; }
      String ssid, pass;
      ssid.reserve(ssidLen);
      pass.reserve(passLen);
      for (uint8_t i = 0; i < ssidLen; i++) ssid += (char)p[1 + i];
      for (uint8_t i = 0; i < passLen; i++) pass += (char)p[2 + ssidLen + i];
      if (!wifiRequestTry(ssid, pass)) { sendError(ERR_UNKNOWN); return; }   // previous try still running
      addLogMessage("[Improv] WiFi settings received for \"" + ssid + "\", connecting...");
      provisioning = true;
      provisioningSince = millis();
      sendState(STATE_PROVISIONING);
      break;
    }

    case CMD_GET_STATE:
      if (provisioning) {
        sendState(STATE_PROVISIONING);
      } else if (WiFi.status() == WL_CONNECTED) {
        sendState(STATE_PROVISIONED);
        sendResult(CMD_GET_STATE, { deviceUrl() });
      } else {
        sendState(STATE_READY);
      }
      break;

    case CMD_GET_INFO:
      // firmware name, firmware version, chip, device name
      sendResult(CMD_GET_INFO, { ORIGIN_PROJECT, firmwareVersion, ESP.getChipModel(), mdnsHostname });
      break;

    case CMD_GET_NETWORKS: {
      // One result per network (ssid, rssi, "YES"/"NO" secured), then an empty result.
      // Fails (no list) while the WiFi task is connecting; the browser then lets you type the name.
      int count = WiFi.scanNetworks();
      std::vector<String> seen;
      for (int i = 0; i < count && (int)seen.size() < 20; i++) {
        String ssid = WiFi.SSID(i);
        if (ssid.isEmpty()) continue;
        bool dup = false;
        for (const String &s : seen) if (s == ssid) { dup = true; break; }
        if (dup) continue;
        seen.push_back(ssid);
        sendResult(CMD_GET_NETWORKS, { ssid, String(WiFi.RSSI(i)),
                                       WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? "NO" : "YES" });
      }
      WiFi.scanDelete();
      sendResult(CMD_GET_NETWORKS, {});
      break;
    }

    default:
      sendError(ERR_UNKNOWN_RPC);
      break;
  }
}

void handlePacket() {
  const uint8_t type = rx[7];
  const uint8_t len = rx[8];
  if (type == TYPE_RPC) handleRpc(rx + 9, len);
  // other types are only sent by the device; ignore them
}

// Feeds one byte; returns true while the byte belongs to an (possible) Improv packet
bool feed(uint8_t c) {
  if (rxLen < 6) {
    if (c == (uint8_t)HEADER[rxLen]) { rx[rxLen++] = c; return true; }
    rxLen = (c == (uint8_t)HEADER[0]) ? 1 : 0;
    if (rxLen) rx[0] = c;
    return rxLen > 0;
  }
  rx[rxLen++] = c;
  if (rxLen == 7 && c != IMPROV_VERSION) { rxLen = 0; return false; }
  if (rxLen <= 9) return true;                         // version, type, length
  const size_t total = 9 + rx[8] + 1;                  // ... data + checksum
  if (rxLen < total) return true;
  uint8_t sum = 0;
  for (size_t i = 0; i < total - 1; i++) sum += rx[i];
  if (sum == rx[total - 1]) handlePacket();
  else sendError(ERR_INVALID_RPC);
  rxLen = 0;
  return true;
}

// Reports the WiFi task's result for a running provisioning request
void checkProvisioning() {
  if (!provisioning) return;
  WifiTryState st = wifiTryState();
  if (st == WIFI_TRY_OK) {
    provisioning = false;
    addLogMessage("[Improv] Connected, " + deviceUrl());
    sendState(STATE_PROVISIONED);
    sendResult(CMD_WIFI_SETTINGS, { deviceUrl() });
    wifiTryClear();
  } else if (st == WIFI_TRY_FAILED || millis() - provisioningSince > PROVISION_TIMEOUT_MS) {
    provisioning = false;
    addLogMessage("[Improv] Could not connect, WiFi settings not saved");
    sendError(ERR_UNABLE_TO_CONNECT);
    sendState(STATE_READY);
    wifiTryClear();
  }
}

void serialTask(void *) {
  for (;;) {
    while (Serial.available() > 0) {
      uint8_t c = (uint8_t)Serial.read();
      if (!feed(c)) originSerialByte((char)c);        // normal text: hidden origin command
    }
    checkProvisioning();
    vTaskDelay(pdMS_TO_TICKS(20));
  }
}

} // namespace

void initImprovTask() {
  xTaskCreatePinnedToCore(serialTask, "Serial Task", 4096, nullptr, 1, nullptr, 1);
}
