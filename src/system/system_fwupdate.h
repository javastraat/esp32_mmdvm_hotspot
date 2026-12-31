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
 * system_fwupdate.h - Online firmware update: download from GitHub into the other OTA partition
 *
 * One download routine for the web page (/download-update) and the on-device menu (TFT
 * "Firmware update"). After a successful download the new firmware is already marked as the boot
 * partition (Update.end), so it is installed by the next reboot, whoever does it.
 *
 * The device menu cannot do HTTPS itself (the TFT task's stack is small and an HTTPS connection
 * needs ~45 KB of internal RAM), so it only asks; the download runs from the web server's main
 * loop, the same way as the remote firmware check (system_fwcheck).
 */

#ifndef SYSTEM_FWUPDATE_H
#define SYSTEM_FWUPDATE_H

#include <Arduino.h>

enum FwStageResult : uint8_t {
  FW_STAGE_OK,        // downloaded and activated: reboot to run it
  FW_STAGE_REFUSED,   // firmware for another board (fw_board_check), nothing changed
  FW_STAGE_FAILED,    // download / flash error after all retries, nothing changed
};

// Download url into the other OTA partition (3 attempts). Updates the espFirmware* progress flags
// (progress screens on OLED/TFT) and sets espFirmwareReadyToFlash + firmwareReadyMessageActive on
// success. message: the success text or the reason it failed. Blocks until done.
// progress (optional): called with the percentage during the download, when it changed and at most twice a second.
FwStageResult fwDownloadAndStage(const String &url, String &message, void (*progress)(int percent) = nullptr);

// ---- Download right after a restart -----------------------------------------------------------
// HTTPS needs internal (DMA-capable) RAM for the AES engine. On a hotspot that has been on the air
// for hours that RAM is fragmented and the TLS handshake fails ("esp-aes: Failed to allocate
// memory", HTTPClient -5 / -1), so the update fails with "Failed to download (HTTP -5)". When a
// download fails with such a connection error, the URL is kept in LittleFS and the hotspot
// restarts; fwBootUpdate() downloads it right after the next boot, before DMR, the modem and the
// web server take that memory, and restarts into the new firmware.
int  fwLastHttpCode();                         // HTTP code of the last attempt (< 0 = connection error)
bool fwScheduleBootUpdate(const String &url);  // remember url for the next boot
void fwBootUpdate();                           // call in setup() right after the Wi-Fi task starts

// ---- On-device update (TFT menu) ----------------------------------------------------------------
enum class DeviceFwState : uint8_t { Idle, Pending, Running, Ready, Failed };

// Ask for a download of this board's firmware (beta if the running build is a beta). Ignored while
// one is already pending or running. Callable from any task.
void requestDeviceFirmwareUpdate();
DeviceFwState deviceFwState();
String deviceFwError();          // reason of the last failure (state Failed)
void deviceFwClear();            // back to Idle (after showing Ready/Failed)

// Runs a requested download. Call from the web server task's main loop (see system_fwcheck.h).
void processDeviceFirmwareUpdate();

#endif // SYSTEM_FWUPDATE_H
