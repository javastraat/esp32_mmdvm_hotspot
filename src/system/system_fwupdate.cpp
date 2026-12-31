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
 * system_fwupdate.cpp - Online firmware download into the OTA partition (see system_fwupdate.h)
 *
 * Moved out of the /download-update web handler so the TFT menu can use the same code.
 */

#include "src/system/system_fwupdate.h"
#include "src/system/system_logger.h"
#include "src/system/system_heapdebug.h"
#include "src/system/fw_board_check.h"
#include "include/config.h"
#include <WiFi.h>        // WiFiClient (download stream)
#include <HTTPClient.h>
#include <Update.h>
#include <LittleFS.h>
#include <esp_heap_caps.h>

extern String firmwareVersion;

// Progress / state flags shared with the displays and the web page (defined in modem_flasher.cpp
// and system_oled.cpp)
extern volatile bool espFirmwareUpdateActive;
extern volatile int espFirmwareUpdateProgress;
extern volatile unsigned long espFirmwareBytesTotal;
extern volatile unsigned long espFirmwareBytesWritten;
extern volatile bool espFirmwareReadyToFlash;
extern volatile bool firmwareReadyMessageActive;

static String updateErrorText(uint8_t error) {
  switch (error) {
    case 1: return "Flash write failed";
    case 2: return "Flash erase failed";
    case 3: return "Flash read failed";
    case 4: return "Bad partition";
    case 5: return "Bad size";
    case 6: return "Bad MD5";
    case 7: return "Insufficient space";
    case 8: return "Partition size mismatch";
    case 9: return "MD5 validation failed";
    default: return "Unknown error";
  }
}

static int lastHttpCode = 0;
static const char *BOOT_UPDATE_FILE = "/fw_boot_update.txt";

int fwLastHttpCode() { return lastHttpCode; }

FwStageResult fwDownloadAndStage(const String &url, String &message, void (*progress)(int percent)) {
  addLogMessage("[OTA] URL: " + url);

  espFirmwareUpdateActive = true;
  espFirmwareUpdateProgress = 0;
  espFirmwareBytesTotal = 0;
  espFirmwareBytesWritten = 0;

  const int maxRetries = 3;
  String lastError = "";

  for (int attempt = 1; attempt <= maxRetries; attempt++) {
    if (attempt > 1) {
      addLogMessage("[OTA] Retry attempt " + String(attempt) + " of " + String(maxRetries));
      delay(1000);
    }

    HTTPClient http;
    http.begin(url);
    http.setTimeout(OTA_TIMEOUT);
    http.setFollowRedirects(HTTPC_FORCE_FOLLOW_REDIRECTS);
    int httpCode = http.GET();
    lastHttpCode = httpCode;
    HEAP_MARK("after GET ota #1");

    addLogMessage("[OTA] HTTP Response: " + String(httpCode));

    if (httpCode != HTTP_CODE_OK) {
      lastError = "Failed to download (HTTP " + String(httpCode) + ")";
      addLogMessage("[OTA] Download failed, HTTP " + String(httpCode));
      http.end();
      continue;
    }

    int contentLength = http.getSize();
    addLogMessage("[OTA] Content Length: " + String(contentLength) + " bytes");
    espFirmwareBytesTotal = contentLength;

    if (contentLength <= 0) {
      lastError = "Invalid content length";
      addLogMessage("[OTA] Invalid content length");
      http.end();
      continue;
    }

    if (!Update.begin(contentLength)) {
      lastError = "Not enough space for update";
      addLogMessage("[OTA] Update.begin failed: " + String(Update.getError()));
      http.end();
      continue;
    }

    WiFiClient *client = http.getStreamPtr();
    FwBoardScanner boardScan;                    // refuse firmware for another board
    boardScan.reset();
    uint8_t buff[1024];
    size_t written = 0;
    unsigned long lastProgressMs = millis();
    unsigned long lastCallMs = millis();
    int lastCallPercent = 0;
    bool writeError = false;

    while (http.connected() && (written < (size_t)contentLength) && !writeError) {
      size_t available = client->available();
      if (available) {
        size_t toRead = min(available, sizeof(buff));
        size_t bytesRead = client->read(buff, toRead);
        if (bytesRead > 0) {
          boardScan.feed(buff, bytesRead);
          if (Update.write(buff, bytesRead) != bytesRead) {
            addLogMessage("[OTA] Write failed at " + String(written) + " bytes");
            writeError = true;
            break;
          }
          written += bytesRead;
          espFirmwareBytesWritten = written;
          espFirmwareUpdateProgress = (written * 100) / contentLength;

          if (millis() - lastProgressMs > 2000) {
            addLogMessage("[OTA] Progress: " + String(written) + "/" + String(contentLength) + " bytes");
            lastProgressMs = millis();
          }
          if (progress && espFirmwareUpdateProgress != lastCallPercent && millis() - lastCallMs >= 500) {
            lastCallMs = millis();
            lastCallPercent = espFirmwareUpdateProgress;
            progress(lastCallPercent);
          }
        }
      }
      delay(1);
    }

    if (writeError) {
      Update.abort();
      lastError = "Write failed during download";
      http.end();
      continue;
    }

    addLogMessage("[OTA] Download complete. Written: " + String(written) + ", Expected: " + String(contentLength));

    if (written != (size_t)contentLength) {
      Update.abort();
      lastError = "Download incomplete (" + String(written) + "/" + String(contentLength) + " bytes)";
      addLogMessage("[OTA] Download incomplete: " + String(written) + "/" + String(contentLength));
      http.end();
      continue;
    }

    String boardProblem = fwBoardCheckResult(boardScan);
    if (boardProblem.length()) {
      Update.abort();
      espFirmwareUpdateActive = false;
      addLogMessage("[OTA] REFUSED: " + boardProblem);
      message = "Wrong firmware - " + boardProblem;
      http.end();
      return FW_STAGE_REFUSED;
    }

    if (Update.end(true)) {
      espFirmwareUpdateProgress = 100;
      delay(1000);
      espFirmwareUpdateActive = false;
      espFirmwareReadyToFlash = true;
      firmwareReadyMessageActive = true;
      addLogMessage("[OTA] Download successful: " + String(contentLength) + " bytes");
      message = "Firmware ready for flash (" + String(contentLength) + " bytes)";
      http.end();
      return FW_STAGE_OK;
    }

    uint8_t error = Update.getError();
    Update.abort();
    lastError = updateErrorText(error) + " (code " + String(error) + ")";
    addLogMessage("[OTA] Update.end failed: Error " + String(error) + " - " + updateErrorText(error));
    http.end();
  }

  espFirmwareUpdateActive = false;
  addLogMessage("[OTA] All " + String(maxRetries) + " download attempts failed");
  message = lastError + " - Failed after " + String(maxRetries) + " attempts";
  return FW_STAGE_FAILED;
}

// ---- On-device update (TFT menu) ----------------------------------------------------------------

static volatile DeviceFwState devState = DeviceFwState::Idle;
static String devError;                    // only written by the web task while Running

void requestDeviceFirmwareUpdate() {
  if (devState == DeviceFwState::Pending || devState == DeviceFwState::Running) return;
  if (espFirmwareUpdateActive) return;     // a download from the web page is running
  devState = DeviceFwState::Pending;
}

DeviceFwState deviceFwState() { return devState; }
String deviceFwError() { return devState == DeviceFwState::Failed ? devError : String(""); }

void deviceFwClear() {
  if (devState == DeviceFwState::Ready || devState == DeviceFwState::Failed) devState = DeviceFwState::Idle;
}

void processDeviceFirmwareUpdate() {
  if (devState != DeviceFwState::Pending) return;
  devState = DeviceFwState::Running;
  bool beta = firmwareVersion.indexOf("_BETA") != -1;
  addLogMessage(String("[OTA] Downloading ") + (beta ? "BETA" : "stable") + " firmware (device menu)...");
  String msg;
  String url = otaBoardUpdateUrl(beta);
  FwStageResult r = fwDownloadAndStage(url, msg);
  if (r == FW_STAGE_FAILED && fwLastHttpCode() < 0 && fwScheduleBootUpdate(url)) {
    delay(1500);
    ESP.restart();
  }
  devError = r == FW_STAGE_OK ? String("") : msg;
  devState = r == FW_STAGE_OK ? DeviceFwState::Ready : DeviceFwState::Failed;
}

// ---- Download right after a restart (see system_fwupdate.h) ---------------------------------------

bool fwScheduleBootUpdate(const String &url) {
  File f = LittleFS.open(BOOT_UPDATE_FILE, "w");
  if (!f) return false;
  size_t n = f.print(url);
  f.close();
  if (n != url.length()) return false;
  addLogMessage("[OTA] Not enough free memory for HTTPS now: restarting to download the update at startup");
  return true;
}

void fwBootUpdate() {
  if (!LittleFS.exists(BOOT_UPDATE_FILE)) return;
  File f = LittleFS.open(BOOT_UPDATE_FILE, "r");
  String url = f ? f.readString() : String("");
  if (f) f.close();
  LittleFS.remove(BOOT_UPDATE_FILE);       // removed first: a failure never loops through restarts
  url.trim();
  if (!url.startsWith("http")) return;
  addLogMessage("[OTA] Update at startup, internal RAM free " + String(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)) +
                ", largest block " + String(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL)));
  unsigned long t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 45000) delay(200);
  if (WiFi.status() != WL_CONNECTED) {
    addLogMessage("[OTA] No Wi-Fi for the update at startup, starting normally");
    return;
  }
  delay(500);                              // DHCP and DNS settle
  String msg;
  if (fwDownloadAndStage(url, msg) != FW_STAGE_OK) {
    addLogMessage("[OTA] Update at startup failed: " + msg + ", starting normally");
    return;
  }
  addLogMessage("[OTA] Update at startup done, restarting into the new firmware");
  delay(1000);
  ESP.restart();
}
