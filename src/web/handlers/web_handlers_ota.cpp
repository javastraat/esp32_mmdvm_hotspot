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
 * web_handlers_ota.cpp - OTA Firmware Update & Modem Flashing Routes
 *
 * Extracted from system_webserver.cpp to keep that file manageable.
 * All routes registered here use the global `server` object (extern WebServer server).
 */

#include <esp_ota_ops.h>
#include "src/web/handlers/web_handlers_ota.h"
#include "src/system/system_webserver.h"   // extern WebServer server
#include "src/system/system_logger.h"      // addLogMessage()
#include "src/system/system_oled.h"        // displayRebootMessage(), oledTaskHandle
#include "src/system/system_firmware.h"    // handleSwitchPartition(), modemFirmwareVersion
#include "src/system/modem_flasher.h"     // modem flash functions and state globals
#include "src/system/stm32_boot.h"        // stm32LooksLikeFirmware()
#include "src/system/fw_board_check.h"
#include "src/system/system_fwupdate.h"   // fwDownloadAndStage()
#include "include/config.h"            // OTA URLs, MMDVM_RX_PIN, OTA_TIMEOUT …
#include <HTTPClient.h>
#include <Update.h>
#include "src/system/system_heapdebug.h"

// Runtime MMDVM pin/baud variables (defined in esp32-rtos-mmdvm.ino)
extern int mmdvmRxPin;
extern int mmdvmTxPin;
extern int mmdvmBootPin;
extern int mmdvmResetPin;
extern int mmdvmWakeupPin;
extern int mmdvmBaudrate;
extern bool mmdvmDebug;
extern void saveSettings();

// ESP32 firmware update progress (defined in modem_flasher.cpp)
extern volatile bool espFirmwareUpdateActive;
extern volatile int espFirmwareUpdateProgress;
extern volatile unsigned long espFirmwareBytesTotal;
extern volatile unsigned long espFirmwareBytesWritten;
extern volatile bool espFirmwareReadyToFlash;

// OLED display flag: show "Firmware Ready" overlay (defined in system_oled.cpp)
extern volatile bool firmwareReadyMessageActive;

// Reason why the last uploaded file was refused (wrong board), empty = OK
static String uploadBoardProblem;

static const size_t MODEM_FILE_MAX = 256 * 1024;
static size_t modemFileRoom = 0;   // size of modemFirmwareBuffer during an upload, 0 = take nothing

static void freeModemFile()
{
  if (modemFirmwareBuffer) free(modemFirmwareBuffer);
  modemFirmwareBuffer = nullptr;
}

static void modemFlashStart(int progress, const char *status)
{
  modemFlashInProgress = true;
  modemFlashLocked = false;
  modemFlashProgress = progress;
  modemFlashStatus = status;
  modemFirmwareUpdateActive = true;
  modemFirmwareUpdateProgress = progress;
  modemFirmwareBytesTotal = 0;
  modemFirmwareBytesWritten = 0;
}

static void modemFlashStep(int progress, const char *status)
{
  modemFlashProgress = progress;
  modemFirmwareUpdateProgress = progress;
  modemFlashStatus = status;
  server.handleClient();
}

// The whole file in memory before the modem is touched: a lost connection can not leave half a firmware.
static bool modemDownload(const String &url)
{
  addLogMessage("[Modem] Downloading from: " + url);
  HTTPClient http;
  http.begin(url);
  http.setTimeout(30000);
  http.setFollowRedirects(HTTPC_FORCE_FOLLOW_REDIRECTS);
  int httpCode = http.GET();
  HEAP_MARK("after GET ota #2");
  if (httpCode != HTTP_CODE_OK) {
    http.end();
    modemFlashFailed("Download failed, HTTP " + String(httpCode));
    return false;
  }

  int fileSize = http.getSize();                  // -1 = the server does not say
  if (fileSize > (int)MODEM_FILE_MAX) {
    http.end();
    modemFlashFailed("This file is too large for the modem");
    return false;
  }
  size_t room = fileSize > 0 ? fileSize : MODEM_FILE_MAX;
  freeModemFile();
  modemFirmwareSize = 0;
  modemFirmwareBuffer = (uint8_t*)malloc(room);
  if (!modemFirmwareBuffer) {
    http.end();
    modemFlashFailed("Not enough memory");
    return false;
  }

  WiFiClient* stream = http.getStreamPtr();
  unsigned long lastData = millis();
  while (modemFirmwareSize < room && millis() - lastData < 15000) {
    size_t available = stream->available();
    if (available) {
      int n = stream->read(modemFirmwareBuffer + modemFirmwareSize, min(available, room - modemFirmwareSize));
      if (n > 0) { modemFirmwareSize += n; lastData = millis(); }
    } else if (!http.connected()) {
      break;
    } else {
      server.handleClient();
      delay(1);
    }
  }
  http.end();
  addLogMessage("[Modem] File size: " + String(modemFirmwareSize) + " bytes");
  if (modemFirmwareSize == 0 || (fileSize > 0 && modemFirmwareSize != (size_t)fileSize)) {
    freeModemFile();
    modemFlashFailed("The download stopped halfway, the modem is not changed");
    return false;
  }
  return true;
}

// Write modemFirmwareBuffer to the modem and free it. unlock = also remove a lock of the chip.
static bool modemFlashFile(bool unlock)
{
  if (!stm32LooksLikeFirmware(modemFirmwareBuffer, modemFirmwareSize)) {
    freeModemFile();
    modemFlashFailed("This is not a firmware file for the modem, the modem is not changed");
    return false;
  }
  modemFirmwareBytesTotal = modemFirmwareSize;

  modemFlashStep(10, "Entering bootloader mode...");
  initModemSerial();
  modemEnterBootloader();
  modemFlashStep(15, "Syncing with bootloader...");
  if (!modemSyncBootloader()) {
    freeModemFile();
    modemFlashFailed("Bootloader sync failed: check the BOOT and RESET wires to the modem");
    return false;
  }

  modemFlashStep(20, unlock ? "Unlocking and erasing the modem..." : "Erasing flash memory...");
  if (!modemEraseFlash(unlock)) {
    freeModemFile();
    return false;
  }

  modemFlashStep(30, "Flashing modem firmware...");
  uint8_t block[MAX_WRITE_SIZE];
  for (size_t done = 0; done < modemFirmwareSize; ) {
    size_t n = min((size_t)MAX_WRITE_SIZE, modemFirmwareSize - done);
    memcpy(block, modemFirmwareBuffer + done, n);
    memset(block + n, 0xFF, MAX_WRITE_SIZE - n);
    if (!modemWriteMemory(FLASH_START_ADDR + done, block, MAX_WRITE_SIZE)) {
      freeModemFile();
      modemFlashFailed("Write failed at 0x" + String(FLASH_START_ADDR + done, HEX) +
                       ". The modem has no firmware now: try again");
      return false;
    }
    done += n;
    modemFlashProgress = 30 + (done * 60) / modemFirmwareSize;
    modemFirmwareUpdateProgress = modemFlashProgress;
    modemFirmwareBytesWritten = done;
    if (done % (16 * 256) == 0) addLogMessage("[Modem] Progress: " + String(done) + " bytes");
    server.handleClient();
    yield();
  }
  freeModemFile();
  addLogMessage("[Modem] Flash complete! " + String(modemFirmwareSize) + " bytes written");
  return true;
}

static void serveFor(int quarterSeconds)
{
  for (int i = 0; i < quarterSeconds; i++) { server.handleClient(); delay(250); }
}

// Progress of /download-update: a line "43%" in the answer that is still open. The page may be closed by now: the
// download goes on without it.
static void sendDownloadPercent(int percent) {
  if (server.client().connected()) server.sendContent(String(percent) + "%\n");
}

void registerOtaRoutes()
{
  // ---------------------------------------------------------------------------
  // ESP32 OTA — download firmware from URL, stage it, then flash on confirm
  // ---------------------------------------------------------------------------

  server.on("/download-update", HTTP_POST, []()
            {
    String version = server.hasArg("version") ? server.arg("version") : "stable";

    String downloadUrl;
    if (version == "beta") {
      downloadUrl = otaBoardUpdateUrl(true);
      addLogMessage("[OTA] Downloading BETA firmware from GitHub...");
    } else if (version == "factory") {
#if BOARD_HAS_TFT
      server.send(400, "text/plain", "ERROR: Factory Setup is only for the ETH-Elite");
      return;
#endif
      downloadUrl = OTA_UPDATE_FACTORY_URL;
      addLogMessage("[OTA] Downloading Factory Setup firmware from GitHub...");
    } else if (version == "rtos") {
      downloadUrl = otaBoardUpdateUrl(true);
      addLogMessage("[OTA] Downloading RTOS Development firmware...");
    } else {
      downloadUrl = otaBoardUpdateUrl(false);
      addLogMessage("[OTA] Downloading stable firmware from GitHub...");
    }

    // The answer comes in parts: lines with the percentage while it downloads, then "SUCCESS: ..." or "ERROR: ..."
    server.sendHeader("Cache-Control", "no-store");
    server.setContentLength(CONTENT_LENGTH_UNKNOWN);
    server.send(200, "text/plain", "0%\n");

    String message;
    FwStageResult r = fwDownloadAndStage(downloadUrl, message, sendDownloadPercent);
    if (r == FW_STAGE_FAILED && fwLastHttpCode() < 0 && fwScheduleBootUpdate(downloadUrl)) {
      // connection error (low internal RAM for HTTPS): download at startup, see system_fwupdate.h
      server.sendContent("SUCCESS: Not enough free memory now. The hotspot restarts, downloads the update at startup and restarts again with it (about a minute).");
      server.sendContent("");   // end of the answer
      delay(1500);
      ESP.restart();
    }
    server.sendContent((r == FW_STAGE_OK ? "SUCCESS: " : "ERROR: ") + message);
    server.sendContent(""); });

  server.on("/flash-firmware", HTTP_POST, []()
            {
    addLogMessage("[OTA] Flashing firmware and rebooting...");
    server.send(200, "text/plain", "SUCCESS: Flashing firmware");

    espFirmwareReadyToFlash = false;

    displayRebootMessage();
    if (oledTaskHandle != NULL) {
      vTaskSuspend(oledTaskHandle);
    }

    delay(1000);
    ESP.restart(); });

  server.on("/cancel-flash", HTTP_POST, []()
            {
    // Update.end(true) already made the new firmware the boot one: point the boot back at the
    // firmware that is running, or the next power cycle would start the cancelled upload anyway
    if (espFirmwareReadyToFlash) {
      const esp_partition_t *running = esp_ota_get_running_partition();
      if (running) esp_ota_set_boot_partition(running);
    }
    espFirmwareReadyToFlash = false;
    espFirmwareUpdateActive = false;
    firmwareReadyMessageActive = false;
    server.send(200, "text/plain", "OK");
    addLogMessage("[OTA] Flash cancelled by user"); });

  server.on(
      "/upload-firmware", HTTP_POST, []()
      {
      if (uploadBoardProblem.length()) {
        server.send(400, "text/plain", "ERROR: Wrong firmware - " + uploadBoardProblem);
      } else if (Update.hasError()) {
        server.send(500, "text/plain", "ERROR: OTA Update Failed");
      } else {
        server.send(200, "text/plain", "SUCCESS: Firmware ready for flash (" + String(espFirmwareBytesTotal) + " bytes)");
      } },
      []()
      {
        static unsigned long espFirmwareExpectedSize = 0;
        static FwBoardScanner boardScan;              // refuse firmware for another board
        HTTPUpload &upload = server.upload();
        if (upload.status == UPLOAD_FILE_START)
        {
          boardScan.reset();
          uploadBoardProblem = "";
          addLogMessage("[OTA] Starting firmware upload: " + String(upload.filename));
          espFirmwareUpdateActive = true;
          espFirmwareUpdateProgress = 0;
          espFirmwareBytesTotal = 0;
          espFirmwareBytesWritten = 0;
          espFirmwareExpectedSize = 0;
          if (server.hasArg("size")) {
            espFirmwareExpectedSize = server.arg("size").toInt();
            espFirmwareBytesTotal = espFirmwareExpectedSize;
          }
          if (Update.isRunning()) Update.abort();   // an earlier upload that broke off
          if (!Update.begin(UPDATE_SIZE_UNKNOWN))
          {
            addLogMessage("[OTA] Error: Not enough space");
          }
        }
        else if (upload.status == UPLOAD_FILE_WRITE)
        {
          boardScan.feed(upload.buf, upload.currentSize);
          if (Update.write(upload.buf, upload.currentSize) != upload.currentSize)
          {
            addLogMessage("[OTA] Error: Write failed");
          }
          espFirmwareBytesWritten += upload.currentSize;
          if (espFirmwareExpectedSize > 0)
          {
            espFirmwareUpdateProgress = min(100, (int)((espFirmwareBytesWritten * 100) / espFirmwareExpectedSize));
          }
        }
        else if (upload.status == UPLOAD_FILE_END)
        {
          espFirmwareUpdateProgress = 100;
          espFirmwareBytesTotal = upload.totalSize;
          espFirmwareBytesWritten = upload.totalSize;
          uploadBoardProblem = fwBoardCheckResult(boardScan);
          if (uploadBoardProblem.length()) {
            Update.abort();
            addLogMessage("[OTA] Upload REFUSED: " + uploadBoardProblem);
            espFirmwareUpdateActive = false;
            return;                                   // not activated, nothing to flash
          }
          bool ok = Update.end(true);
          addLogMessage(ok ? "[OTA] Upload SUCCESS! (" + String(upload.totalSize) + " bytes)"
                           : String("[OTA] Upload FAILED: ") + Update.errorString());
          espFirmwareUpdateActive = false;
          espFirmwareReadyToFlash = ok;               // only a complete, verified image
          firmwareReadyMessageActive = ok;
        }
        else if (upload.status == UPLOAD_FILE_ABORTED)
        {
          // Browser closed or network dropped mid-upload: free the update, clear the screen
          Update.abort();
          espFirmwareUpdateActive = false;
          espFirmwareUpdateProgress = 0;
          addLogMessage("[OTA] Upload aborted (connection lost)");
        }
      });

  server.on("/switch-partition", HTTP_POST, []()
            {
    if (server.hasArg("partition")) {
      String partition = server.arg("partition");
      handleSwitchPartition(partition.c_str());
      server.send(200, "text/plain", "SUCCESS: Switching to " + partition);
    } else {
      server.send(400, "text/plain", "ERROR: No partition specified");
    } });

  // ---------------------------------------------------------------------------
  // Modem settings (serial pins / baud rate)
  // ---------------------------------------------------------------------------

  server.on("/api/reset-modem-settings", HTTP_POST, []()
            {
    mmdvmRxPin    = MMDVM_RX_PIN;
    mmdvmTxPin    = MMDVM_TX_PIN;
    mmdvmBootPin  = MMDVM_BOOT_PIN;
    mmdvmResetPin = MMDVM_RESET_PIN;
    mmdvmWakeupPin = MMDVM_WAKEUP_PIN;   // board default (ETH-Elite: 13, T-Display: none)
    mmdvmBaudrate  = MMDVM_SERIAL_BAUD;
    mmdvmDebug     = MMDVM_DEBUG;
    saveSettings();
    server.send(200, "text/plain", "SUCCESS: Modem settings reset to defaults"); });

  server.on("/api/save-modem-settings", HTTP_POST, []()
            {
    if (!server.hasArg("rxpin") || !server.hasArg("txpin") || !server.hasArg("bootpin") ||
        !server.hasArg("resetpin") || !server.hasArg("wakeuppin") || !server.hasArg("baudrate")) {
      server.send(400, "text/plain", "ERROR: Missing one or more parameters");
      return;
    }
    mmdvmRxPin    = server.arg("rxpin").toInt();
    mmdvmTxPin    = server.arg("txpin").toInt();
    mmdvmBootPin  = server.arg("bootpin").toInt();
    mmdvmResetPin = server.arg("resetpin").toInt();
    mmdvmWakeupPin = server.arg("wakeuppin").toInt();
    mmdvmBaudrate  = server.arg("baudrate").toInt();
    if (server.hasArg("debug")) mmdvmDebug = server.arg("debug") == "1";
    if (server.hasArg("tftflip")) {                // board preset: screen rotation of that board
      extern bool tftFlip;
      tftFlip = server.arg("tftflip") == "1";
    }
    if (server.hasArg("enca") && server.hasArg("encb")) {   // board preset: rotary encoder pins (-1 = none)
      extern int encoderAPin, encoderBPin;
      encoderAPin = server.arg("enca").toInt();
      encoderBPin = server.arg("encb").toInt();
    }
    saveSettings();
    server.send(200, "text/plain", "SUCCESS: Modem settings saved"); });

  server.on("/get-modem-version", HTTP_GET, []()
            {
    String version = modemFirmwareVersion;
    if (version == "Unknown" || version.length() == 0) {
      version = "Not detected";
    }
    server.send(200, "text/plain", version); });

  // ---------------------------------------------------------------------------
  // Modem flashing — URL-based (stream from HTTP directly to STM32)
  // ---------------------------------------------------------------------------

  server.on("/flash-modem-status", HTTP_GET, []()
            {
    String json = "{";
    json += "\"inProgress\":" + String(modemFlashInProgress ? "true" : "false") + ",";
    json += "\"progress\":" + String(modemFlashProgress) + ",";
    json += "\"locked\":" + String(modemFlashLocked ? "true" : "false") + ",";
    json += "\"restart\":" + String(modemNeedsRestart ? "true" : "false") + ",";
    json += "\"status\":\"" + modemFlashStatus + "\"";
    json += "}";
    server.send(200, "application/json", json); });

  server.on("/flash-modem-url", HTTP_POST, []()
            {
    if (!server.hasArg("url")) {
      server.send(400, "text/plain", "ERROR: Missing URL parameter");
      return;
    }

    if (modemFlashInProgress) {
      server.send(409, "text/plain", "ERROR: A modem update is already running");
      return;
    }

    String url = server.arg("url");
    bool unlock = server.arg("unlock") == "1";
    modemFlashStart(5, "Downloading firmware...");
    server.send(202, "text/plain", "Firmware flash started. Check status for progress.");

    if (!modemDownload(url) || !modemFlashFile(unlock)) return;

    modemFlashStep(95, "Flash complete! Rebooting...");
    serveFor(4);
    modemFlashStep(100, "Complete! Rebooting ESP32...");
    serveFor(2);
    modemFirmwareUpdateActive = false;

    displayRebootMessage();
    if (oledTaskHandle != NULL) {
      vTaskSuspend(oledTaskHandle);
    }

    modemFlashInProgress = false;
    modemExitBootloader();

    addLogMessage("[SYSTEM] Rebooting ESP32 to reinitialize...");
    delay(500);
    ESP.restart(); });

  // ---------------------------------------------------------------------------
  // Modem flashing — upload-based (buffer file, then flash)
  // ---------------------------------------------------------------------------

  server.on(
      "/flash-modem-upload", HTTP_POST, []()
      {
        if (modemFlashInProgress) {
          server.send(409, "text/plain", "ERROR: A modem update is already running");
          return;
        }
        if (modemFlashStatus.startsWith("ERROR")) {
          server.send(500, "text/plain", modemFlashStatus);
          freeModemFile();
          return;
        }

        if (!modemFirmwareBuffer || modemFirmwareSize == 0) {
          server.send(500, "text/plain", "ERROR: No firmware data received");
          return;
        }

        bool unlock = server.arg("unlock") == "1";
        modemFlashStart(10, "Entering bootloader mode...");
        server.send(202, "text/plain", "Firmware upload complete. Flashing modem...");
        addLogMessage("[Modem] Starting modem flash from uploaded file (" + String(modemFirmwareSize) + " bytes)");

        if (!modemFlashFile(unlock)) return;

        modemFlashStep(95, "Finishing up...");
        serveFor(4);
        modemFlashStep(100, "Modem flash complete!");
        serveFor(2);

        modemFlashInProgress = false;
        modemExitBootloader();

        modemFirmwareUpdateActive = false;
        espFirmwareReadyToFlash = true;
      },
      []()
      {
        HTTPUpload &upload = server.upload();

        if (upload.status == UPLOAD_FILE_START)
        {
          modemFileRoom = 0;
          if (modemFlashInProgress) return;      // another tab: leave the running update alone
          addLogMessage("[Modem] Receiving firmware file: " + String(upload.filename));
          modemFlashStatus = "Receiving firmware file...";
          modemFirmwareSize = 0;

          size_t expectedSize = 0;
          if (server.hasArg("size")) {
            expectedSize = server.arg("size").toInt();
          }
          if (expectedSize == 0 || expectedSize > MODEM_FILE_MAX) {
            expectedSize = MODEM_FILE_MAX;
          }
          if (modemFirmwareBuffer) { free(modemFirmwareBuffer); }
          modemFirmwareBuffer = (uint8_t*)malloc(expectedSize);
          if (!modemFirmwareBuffer) {
            modemFlashStatus = "ERROR: Not enough memory";
            addLogMessage("[Modem] ERROR: Failed to allocate " + String(expectedSize) + " bytes");
          } else {
            modemFileRoom = expectedSize;
          }
        }
        else if (upload.status == UPLOAD_FILE_WRITE)
        {
          if (modemFileRoom > 0 && modemFirmwareSize + upload.currentSize <= modemFileRoom) {
            memcpy(modemFirmwareBuffer + modemFirmwareSize, upload.buf, upload.currentSize);
            modemFirmwareSize += upload.currentSize;
          } else if (modemFileRoom > 0) {
            modemFileRoom = 0;
            modemFlashStatus = "ERROR: This file is too large for the modem";
          }
        }
        else if (upload.status == UPLOAD_FILE_END)
        {
          if (modemFileRoom > 0) addLogMessage("[Modem] File received: " + String(modemFirmwareSize) + " bytes");
        }
        else if (upload.status == UPLOAD_FILE_ABORTED)
        {
          addLogMessage("[Modem] Upload aborted");
          if (modemFileRoom > 0) freeModemFile();
          modemFileRoom = 0;
        }
      });
}
