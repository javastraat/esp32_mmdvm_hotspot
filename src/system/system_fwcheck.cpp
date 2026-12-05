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
#include <HTTPClient.h>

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

static void runCheck() {
  bool isBeta = firmwareVersion.indexOf("_BETA") != -1;
  String otaUrl     = isBeta ? String(OTA_BOARD_UPDATE_BETA_URL) : String(OTA_BOARD_UPDATE_URL);   // file for this board
  String versionUrl = isBeta ? String(OTA_VERSION_BETA_URL) : String(OTA_VERSION_URL);

  size_t otaSize = 0;
  String latest  = "N/A";
  {
    HTTPClient http;
    http.setConnectTimeout(CONNECT_TIMEOUT_MS);
    http.setTimeout(RESPONSE_TIMEOUT_MS);

    http.begin(otaUrl);
    int httpCode = http.sendRequest("HEAD");
    if (httpCode > 0) otaSize = http.getSize();
    http.end();

    http.begin(versionUrl);
    httpCode = http.GET();
    HEAP_MARK("after GET firmware check");
    if (httpCode == 200) {
      latest = http.getString();
      latest.trim();
    }
    http.end();
  }

  xSemaphoreTake(fwMutex, portMAX_DELAY);
  fwInfo.latestVersion = latest;
  fwInfo.otaSize       = otaSize;
  fwInfo.checked       = true;
  fwInfo.running       = false;
  fwInfo.checkedAtMs   = millis();
  xSemaphoreGive(fwMutex);

  addLogMessage("[FW Check] Latest: " + latest + ", OTA size: " + String((unsigned)otaSize) + " bytes");
}

void processRemoteFirmwareCheck() {
  if (!checkPending || millis() - requestedAtMs < CHECK_DELAY_MS) return;
  checkPending = false;
  runCheck();
}
