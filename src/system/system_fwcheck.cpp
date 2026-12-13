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
 * system_fwcheck.cpp - Remote firmware check, run from the web server task (see system_fwcheck.h)
 *
 * No separate task: a task of its own needs an extra stack in internal RAM, which together with
 * the ~45 KB of an HTTPS connection exhausted the internal heap (network buffers could no longer
 * be allocated and the device froze). The check runs in the web server's main loop instead,
 * ~1.5 s after the page that requested it, so it never overlaps with building that page.
 */

#include "src/system/system_fwcheck.h"
#include "include/config.h"
#include "src/system/system_logger.h"
#include "src/system/system_heapdebug.h"
#include "src/system/fw_board_check.h"
#include <HTTPClient.h>
#include <esp_heap_caps.h>

extern String firmwareVersion;

static const unsigned long CHECK_DELAY_MS      = 1500;  // let the requesting page go out first
static const int32_t       CONNECT_TIMEOUT_MS  = 5000;
static const uint16_t      RESPONSE_TIMEOUT_MS = 8000;

static SemaphoreHandle_t fwMutex = nullptr;
static RemoteFirmwareInfo fwInfo = { false, false, "N/A", 0, 0 };
static volatile bool          checkPending  = false;
static volatile unsigned long requestedAtMs = 0;

static void ensureMutex() {
  if (!fwMutex) fwMutex = xSemaphoreCreateMutex();
}

RemoteFirmwareInfo getRemoteFirmwareInfo() {
  ensureMutex();
  RemoteFirmwareInfo copy;
  xSemaphoreTake(fwMutex, portMAX_DELAY);
  copy = fwInfo;
  xSemaphoreGive(fwMutex);
  return copy;
}

void requestRemoteFirmwareCheck(bool force, unsigned long maxAgeMs) {
  ensureMutex();
  xSemaphoreTake(fwMutex, portMAX_DELAY);
  bool stale = !fwInfo.checked || (millis() - fwInfo.checkedAtMs > maxAgeMs);
  if (!fwInfo.running && (force || stale)) {
    fwInfo.running = true;
    requestedAtMs  = millis();
    checkPending   = true;
  }
  xSemaphoreGive(fwMutex);
}

// A negative HTTP code is no answer at all: the TLS handshake or TCP connect failed, mostly a moment
// without a large enough block of internal RAM (a DMR call, a page being built, Wi-Fi buffers). Such a
// check is tried twice more, 1.5 s apart, instead of showing "N/A" for an hour. A real HTTP answer
// (404, 403...) is not repeated. Idea from the CE edition by Fernando Francisco Azevedo (fernandofatech),
// CE commit 72ceab9; here without a blocking delay: the retry is scheduled like a new request.
static const uint8_t CHECK_RETRIES = 2;
static uint8_t       checkAttempt  = 0;

static void runCheck() {
  bool isBeta = firmwareVersion.indexOf("_BETA") != -1;
  String otaUrl     = otaBoardUpdateUrl(isBeta);   // file for this board
  String versionUrl = isBeta ? String(OTA_VERSION_BETA_URL) : String(OTA_VERSION_URL);

  size_t otaSize = 0;
  String latest  = "N/A";
  {
    HTTPClient http;
    http.setConnectTimeout(CONNECT_TIMEOUT_MS);
    http.setTimeout(RESPONSE_TIMEOUT_MS);

    http.begin(otaUrl);
    int headCode = http.sendRequest("HEAD");
    if (headCode > 0) otaSize = http.getSize();
    http.end();

    http.begin(versionUrl);
    int httpCode = http.GET();
    HEAP_MARK("after GET firmware check");
    if (httpCode == 200) {
      latest = http.getString();
      latest.trim();
    }
    http.end();

    if ((headCode < 0 || httpCode < 0) && checkAttempt < CHECK_RETRIES) {
      checkAttempt++;
      addLogMessage("[FW Check] No answer from GitHub (" + String(headCode < 0 ? headCode : httpCode) +
                    "), internal RAM free " + String(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)) +
                    ", largest block " + String(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL)) +
                    ": trying again (" + String(checkAttempt) + "/" + String(CHECK_RETRIES) + ")");
      xSemaphoreTake(fwMutex, portMAX_DELAY);   // still running: the page keeps showing "checking"
      requestedAtMs = millis();
      checkPending  = true;
      xSemaphoreGive(fwMutex);
      return;
    }
  }
  checkAttempt = 0;

  xSemaphoreTake(fwMutex, portMAX_DELAY);
  fwInfo.latestVersion = latest;
  fwInfo.otaSize       = otaSize;
  fwInfo.checked       = true;
  fwInfo.running       = false;
  fwInfo.checkedAtMs   = millis();
  xSemaphoreGive(fwMutex);

  addLogMessage("[FW Check] Latest: " + latest + ", OTA size: " + String((unsigned)otaSize) + " bytes");
}

// "20261213_ESP32_BETA" -> 20261213; 0 when it does not start with a date
static uint32_t versionDate(const String &v) {
  uint32_t d = 0; int n = 0;
  for (unsigned i = 0; i < v.length() && isdigit((unsigned char)v[i]) && n < 9; i++, n++) d = d * 10 + (v[i] - '0');
  return n == 8 ? d : 0;
}

FwUpdateKind firmwareUpdateKind(const RemoteFirmwareInfo &r) {
  if (!r.checked || r.running) return FW_UPDATE_PENDING;
  uint32_t latest = versionDate(r.latestVersion), mine = versionDate(firmwareVersion);
  if (!latest || !mine) return FW_UPDATE_NONE;                 // version file unreadable ("N/A")
  if (latest > mine) return FW_UPDATE_NEWER;
  if (latest == mine && r.otaSize > 0 && r.otaSize != ESP.getSketchSize()) return FW_UPDATE_REBUILD;
  return FW_UPDATE_NONE;
}

void processRemoteFirmwareCheck() {
  if (!checkPending || millis() - requestedAtMs < CHECK_DELAY_MS) return;
  checkPending = false;
  runCheck();
}
