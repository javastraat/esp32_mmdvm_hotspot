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
#include <WiFiClientSecure.h>
#include <esp_heap_caps.h>
#include "src/system/system_dirgate.h"   // dirGateQuietForMs(): radio and list downloads quiet
#include "src/system/time_mark.h"

extern String firmwareVersion;

static const unsigned long CHECK_DELAY_MS      = 1500;  // let the requesting page go out first
static const int32_t       CONNECT_TIMEOUT_MS  = 5000;
static const uint16_t      RESPONSE_TIMEOUT_MS = 8000;

static SemaphoreHandle_t fwMutex = nullptr;
static RemoteFirmwareInfo fwInfo = { false, false, "N/A", 0, 0 };
static volatile bool          checkPending  = false;
static volatile unsigned long requestedAtMs = 0;
static const char            *checkWhy      = "";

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

void requestRemoteFirmwareCheck(bool force, unsigned long maxAgeMs, const char *why) {
  ensureMutex();
  xSemaphoreTake(fwMutex, portMAX_DELAY);
  bool stale = !fwInfo.checked || (millis() - fwInfo.checkedAtMs > maxAgeMs);
  if (!fwInfo.running && (force || stale)) {
    fwInfo.running = true;
    requestedAtMs  = millis();
    checkPending   = true;
    checkWhy       = why ? why : "";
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
  size_t blockBefore = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
  {
    // Both files are on raw.githubusercontent.com: one TLS connection (keep-alive) carries both requests,
    // so one handshake instead of two - the handshake is what churns internal RAM. If the server closes
    // after the first answer, HTTPClient simply connects again. No certificate check, as before.
    WiFiClientSecure client;
    client.setInsecure();
    HTTPClient http;
    http.setReuse(true);
    http.setConnectTimeout(CONNECT_TIMEOUT_MS);
    http.setTimeout(RESPONSE_TIMEOUT_MS);

    http.begin(client, otaUrl);
    int headCode = http.sendRequest("HEAD");
    if (headCode > 0) otaSize = http.getSize();
    http.end();

    http.begin(client, versionUrl);
    int httpCode = http.GET();
    HEAP_MARK("after GET firmware check");
    if (httpCode == 200) {
      latest = http.getString();
      latest.trim();
    }
    http.end();
    client.stop();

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

  // Largest internal block before and after: shows in the log whether a check fragments internal RAM
  size_t blockAfter = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
  addLogMessage("[FW Check] Latest: " + latest + ", OTA size: " + String((unsigned)otaSize) + " bytes" +
                (checkWhy[0] ? String(" (") + checkWhy + ")" : String("")) +
                " - internal largest block " + String(blockBefore / 1024) + " KB -> " + String(blockAfter / 1024) + " KB");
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

// ===== Automatic check (update banner) =====
// Once after boot (not before AUTO_FIRST_MS: the boot-time list downloads and the network login first),
// then every fwCheckHours. Only when quiet: no call and no list download for AUTO_QUIET_MS, and no web
// page loaded for AUTO_QUIET_MS (the 1 s polls of an open dashboard do not count, see webLastPageMs).
// A talkgroup that never rests for 30 s would hold it off for ever: after AUTO_RELAX_MS of waiting
// a gap of AUTO_QUIET_SHORT_MS between two overs is enough.
extern bool fwBannerEnabled;
extern uint8_t fwCheckHours;
extern volatile unsigned long webLastPageMs;
static const unsigned long AUTO_FIRST_MS       = 3UL * 60000;
static const unsigned long AUTO_QUIET_MS       = 30000;
static const unsigned long AUTO_QUIET_SHORT_MS = 5000;
static const unsigned long AUTO_RELAX_MS       = 10UL * 60000;

static void autoCheckTick() {
  static unsigned long lastTick = 0, waitingSince = 0;
  unsigned long now = millis();
  if (now - lastTick < 1000) return;
  lastTick = now;
  if (!fwBannerEnabled || !fwCheckHours) { waitingSince = 0; return; }

  xSemaphoreTake(fwMutex, portMAX_DELAY);
  bool busy = fwInfo.running || checkPending, checked = fwInfo.checked;
  unsigned long age = now - fwInfo.checkedAtMs;
  xSemaphoreGive(fwMutex);
  if (busy) return;
  bool first = !checked;
  bool due = first ? now >= AUTO_FIRST_MS : age >= (unsigned long)fwCheckHours * 3600000UL;
  if (!due) { waitingSince = 0; return; }

  if (!waitingSince) waitingSince = timeMark(now);
  unsigned long need = now - waitingSince > AUTO_RELAX_MS ? AUTO_QUIET_SHORT_MS : AUTO_QUIET_MS;
  if (dirGateQuietForMs() < need) return;
  if (webLastPageMs && now - webLastPageMs < need) return;
  waitingSince = 0;
  static char why[24];
  if (first) strlcpy(why, "after boot", sizeof(why));
  else snprintf(why, sizeof(why), "every %u h", (unsigned)fwCheckHours);
  requestRemoteFirmwareCheck(true, 0, why);
}

void processRemoteFirmwareCheck() {
  ensureMutex();
  autoCheckTick();
  if (!checkPending || millis() - requestedAtMs < CHECK_DELAY_MS) return;
  checkPending = false;
  runCheck();
}
