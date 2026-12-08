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

    String message;
    FwStageResult r = fwDownloadAndStage(downloadUrl, message);
    if (r == FW_STAGE_FAILED && fwLastHttpCode() < 0 && fwScheduleBootUpdate(downloadUrl)) {
      // connection error (low internal RAM for HTTPS): download at startup, see system_fwupdate.h
      server.send(200, "text/plain", "SUCCESS: Not enough free memory now. The hotspot restarts, downloads the update at startup and restarts again with it (about a minute).");
      delay(1500);
      ESP.restart();
    }
    if (r == FW_STAGE_OK)            server.send(200, "text/plain", "SUCCESS: " + message);
    else if (r == FW_STAGE_REFUSED)  server.send(400, "text/plain", "ERROR: " + message);
    else                             server.send(500, "text/plain", "ERROR: " + message); });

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
    json += "\"status\":\"" + modemFlashStatus + "\"";
    json += "}";
    server.send(200, "application/json", json); });

  server.on("/flash-modem-url", HTTP_POST, []()
            {
    if (!server.hasArg("url")) {
      server.send(400, "text/plain", "ERROR: Missing URL parameter");
      return;
    }

    String url = server.arg("url");

    server.send(202, "text/plain", "Firmware flash started. Check status for progress.");

    initModemSerial();

    modemFlashInProgress = true;
    modemFlashProgress = 5;
    modemFlashStatus = "Connecting to server...";

    modemFirmwareUpdateActive = true;
    modemFirmwareUpdateProgress = 0;
    modemFirmwareBytesTotal = 0;
    modemFirmwareBytesWritten = 0;

    addLogMessage("[Modem] Downloading from: " + url);

    HTTPClient http;
    http.begin(url);
    http.setTimeout(30000);
    http.setFollowRedirects(HTTPC_FORCE_FOLLOW_REDIRECTS);

    int httpCode = http.GET();
    HEAP_MARK("after GET ota #2");

    if (httpCode == HTTP_CODE_OK) {
      int totalLen = http.getSize();
      addLogMessage("[Modem] File size: " + String(totalLen) + " bytes");

      modemFirmwareBytesTotal = totalLen;

      modemFlashProgress = 10;
      modemFlashStatus = "Entering bootloader mode...";
      modemFirmwareUpdateProgress = 10;

      if (!modemInBootloaderMode) {
        modemEnterBootloader();
        delay(500);
      }

      if (!modemInBootloaderMode) {
        http.end();
        modemFlashInProgress = false;
        modemFlashStatus = "ERROR: Could not enter bootloader";
        return;
      }

      modemFlashProgress = 15;
      modemFlashStatus = "Syncing with bootloader...";

      if (!modemSyncBootloader()) {
        http.end();
        modemFlashInProgress = false;
        modemFlashStatus = "ERROR: Bootloader sync failed";
        return;
      }

      modemFlashProgress = 20;
      modemFlashStatus = "Erasing flash memory...";
      server.handleClient();

      if (!modemEraseFlash()) {
        http.end();
        modemFlashInProgress = false;
        modemFlashStatus = "ERROR: Flash erase failed";
        return;
      }

      modemFlashProgress = 30;
      modemFlashStatus = "Downloading and flashing...";
      server.handleClient();

      WiFiClient* stream = http.getStreamPtr();
      uint8_t buffer[MAX_WRITE_SIZE];
      size_t bufferPtr = 0;
      uint32_t address = FLASH_START_ADDR;
      size_t bytesWritten = 0;

      addLogMessage("[Modem] Starting download and flash...");

      while (http.connected() && (totalLen > 0 || totalLen == -1)) {
        size_t available = stream->available();
        if (available) {
          size_t toRead = min(available, MAX_WRITE_SIZE - bufferPtr);
          size_t readBytes = stream->read(buffer + bufferPtr, toRead);
          bufferPtr += readBytes;

          if (totalLen > 0) {
            totalLen -= readBytes;
          }

          if (bufferPtr >= MAX_WRITE_SIZE) {
            if (!modemWriteMemory(address, buffer, MAX_WRITE_SIZE)) {
              addLogMessage("[Modem] ERROR: Write failed at 0x" + String(address, HEX));
              http.end();
              modemFlashInProgress = false;
              modemFlashStatus = "ERROR: Write failed";
              return;
            }

            address += MAX_WRITE_SIZE;
            bytesWritten += MAX_WRITE_SIZE;
            bufferPtr = 0;

            int fileSize = http.getSize();
            if (fileSize > 0) {
              modemFlashProgress = 30 + ((bytesWritten * 60) / fileSize);
              modemFirmwareUpdateProgress = modemFlashProgress;
              modemFirmwareBytesWritten = bytesWritten;
            }

            if (bytesWritten % (16 * 256) == 0) {
              addLogMessage("[Modem] Progress: " + String(bytesWritten) + " bytes");
            }

            server.handleClient();
          }
        }

        server.handleClient();
        yield();
        delay(1);
      }

      if (bufferPtr > 0) {
        memset(buffer + bufferPtr, 0xFF, MAX_WRITE_SIZE - bufferPtr);
        if (!modemWriteMemory(address, buffer, MAX_WRITE_SIZE)) {
          addLogMessage("[Modem] ERROR: Final write failed");
          http.end();
          modemFlashInProgress = false;
          modemFlashStatus = "ERROR: Final write failed";
          return;
        }
        bytesWritten += bufferPtr;
      }

      modemFlashProgress = 95;
      modemFlashStatus = "Flash complete! Rebooting...";
      modemFirmwareUpdateProgress = 95;

      addLogMessage("[Modem] Download complete! " + String(bytesWritten) + " bytes written");

      http.end();

      for (int i = 0; i < 4; i++) {
        server.handleClient();
        delay(250);
      }

      modemFlashProgress = 100;
      modemFlashStatus = "Complete! Rebooting ESP32...";
      modemFirmwareUpdateProgress = 100;

      for (int i = 0; i < 2; i++) {
        server.handleClient();
        delay(250);
      }

      modemFirmwareUpdateActive = false;

      displayRebootMessage();
      if (oledTaskHandle != NULL) {
        vTaskSuspend(oledTaskHandle);
      }

      modemFlashInProgress = false;
      modemExitBootloader();

      addLogMessage("[SYSTEM] Rebooting ESP32 to reinitialize...");
      delay(500);
      ESP.restart();

    } else {
      addLogMessage("[Modem] ERROR: HTTP " + String(httpCode));
      http.end();
      modemFlashInProgress = false;
      modemFlashStatus = "ERROR: HTTP " + String(httpCode);
    } });

  // ---------------------------------------------------------------------------
  // Modem flashing — upload-based (buffer file, then flash)
  // ---------------------------------------------------------------------------

  server.on(
      "/flash-modem-upload", HTTP_POST, []()
      {
        if (modemFlashStatus.startsWith("ERROR")) {
          server.send(500, "text/plain", modemFlashStatus);
          if (modemFirmwareBuffer) { free(modemFirmwareBuffer); modemFirmwareBuffer = nullptr; }
          return;
        }

        if (!modemFirmwareBuffer || modemFirmwareSize == 0) {
          server.send(500, "text/plain", "ERROR: No firmware data received");
          return;
        }

        server.send(202, "text/plain", "Firmware upload complete. Flashing modem...");

        addLogMessage("[Modem] Starting modem flash from uploaded file (" + String(modemFirmwareSize) + " bytes)");

        initModemSerial();

        modemFlashInProgress = true;
        modemFlashProgress = 10;
        modemFlashStatus = "Entering bootloader mode...";
        modemFirmwareUpdateActive = true;
        modemFirmwareUpdateProgress = 10;
        modemFirmwareBytesTotal = modemFirmwareSize;
        modemFirmwareBytesWritten = 0;
        server.handleClient();

        if (!modemInBootloaderMode) {
          modemEnterBootloader();
          delay(500);
        }
        if (!modemInBootloaderMode) {
          modemFlashInProgress = false;
          modemFlashStatus = "ERROR: Could not enter bootloader";
          modemFirmwareUpdateActive = false;
          free(modemFirmwareBuffer); modemFirmwareBuffer = nullptr;
          return;
        }

        modemFlashProgress = 15;
        modemFlashStatus = "Syncing with bootloader...";
        server.handleClient();

        if (!modemSyncBootloader()) {
          modemFlashInProgress = false;
          modemFlashStatus = "ERROR: Bootloader sync failed";
          modemFirmwareUpdateActive = false;
          free(modemFirmwareBuffer); modemFirmwareBuffer = nullptr;
          return;
        }

        modemFlashProgress = 20;
        modemFlashStatus = "Erasing flash memory...";
        server.handleClient();

        if (!modemEraseFlash()) {
          modemFlashInProgress = false;
          modemFlashStatus = "ERROR: Flash erase failed";
          modemFirmwareUpdateActive = false;
          free(modemFirmwareBuffer); modemFirmwareBuffer = nullptr;
          return;
        }

        modemFlashProgress = 30;
        modemFlashStatus = "Flashing modem firmware...";
        server.handleClient();

        uint32_t address = FLASH_START_ADDR;
        size_t bytesWritten = 0;
        uint8_t writeBuffer[MAX_WRITE_SIZE];
        bool writeError = false;

        while (bytesWritten < modemFirmwareSize && !writeError) {
          size_t chunkSize = min((size_t)MAX_WRITE_SIZE, modemFirmwareSize - bytesWritten);
          memcpy(writeBuffer, modemFirmwareBuffer + bytesWritten, chunkSize);

          if (chunkSize < MAX_WRITE_SIZE) {
            memset(writeBuffer + chunkSize, 0xFF, MAX_WRITE_SIZE - chunkSize);
          }

          if (!modemWriteMemory(address, writeBuffer, MAX_WRITE_SIZE)) {
            addLogMessage("[Modem] ERROR: Write failed at 0x" + String(address, HEX));
            modemFlashInProgress = false;
            modemFlashStatus = "ERROR: Write failed";
            modemFirmwareUpdateActive = false;
            free(modemFirmwareBuffer); modemFirmwareBuffer = nullptr;
            return;
          }

          address += chunkSize;
          bytesWritten += chunkSize;

          modemFlashProgress = 30 + ((bytesWritten * 60) / modemFirmwareSize);
          modemFirmwareUpdateProgress = modemFlashProgress;
          modemFirmwareBytesWritten = bytesWritten;

          if (bytesWritten % (16 * 256) == 0) {
            addLogMessage("[Modem] Progress: " + String(bytesWritten) + " bytes");
            server.handleClient();
          }

          server.handleClient();
          yield();
        }

        free(modemFirmwareBuffer);
        modemFirmwareBuffer = nullptr;

        modemFlashProgress = 95;
        modemFlashStatus = "Finishing up...";
        modemFirmwareUpdateProgress = 95;
        addLogMessage("[Modem] Flash complete! " + String(bytesWritten) + " bytes written");

        for (int i = 0; i < 4; i++) {
          server.handleClient();
          delay(250);
        }

        modemFlashProgress = 100;
        modemFlashStatus = "Modem flash complete!";
        modemFirmwareUpdateProgress = 100;

        for (int i = 0; i < 2; i++) {
          server.handleClient();
          delay(250);
        }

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
          addLogMessage("[Modem] Receiving firmware file: " + String(upload.filename));
          modemFlashStatus = "Receiving firmware file...";
          modemFirmwareSize = 0;

          size_t expectedSize = 0;
          if (server.hasArg("size")) {
            expectedSize = server.arg("size").toInt();
          }
          if (expectedSize == 0 || expectedSize > 256 * 1024) {
            expectedSize = 256 * 1024;
          }
          if (modemFirmwareBuffer) { free(modemFirmwareBuffer); }
          modemFirmwareBuffer = (uint8_t*)malloc(expectedSize);
          if (!modemFirmwareBuffer) {
            modemFlashStatus = "ERROR: Not enough memory";
            addLogMessage("[Modem] ERROR: Failed to allocate " + String(expectedSize) + " bytes");
          }
        }
        else if (upload.status == UPLOAD_FILE_WRITE)
        {
          if (modemFirmwareBuffer && !modemFlashStatus.startsWith("ERROR")) {
            memcpy(modemFirmwareBuffer + modemFirmwareSize, upload.buf, upload.currentSize);
            modemFirmwareSize += upload.currentSize;
          }
        }
        else if (upload.status == UPLOAD_FILE_END)
        {
          addLogMessage("[Modem] File received: " + String(modemFirmwareSize) + " bytes");
        }
        else if (upload.status == UPLOAD_FILE_ABORTED)
        {
          addLogMessage("[Modem] Upload aborted");
          if (modemFirmwareBuffer) { free(modemFirmwareBuffer); modemFirmwareBuffer = nullptr; }
        }
      });
}
