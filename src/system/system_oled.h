/*
 * ESP32 MMDVM Hotspot
 * Copyright (c) 2025-2026 PD2EMC and PD8JO
 *
 * Amateur Radio Non-Commercial License: free for licensed radio amateurs,
 * no commercial use without the written consent of the authors.
 * See LICENSE in the project root:
 * https://github.com/javastraat/esp32_mmdvm_hotspot
 */

// Needed for String type
#include <Arduino.h>
// DMR call / POCSAG data (setDmrTxUserInfo, getDmrActivityJson, setPocsagTxInfo, ...) moved to
// system_activity.h; included here so existing callers keep working
#include "src/system/system_activity.h"
/*
 * OLED Display System Module
 * Handles OLED display updates and information display
 */

#ifndef SYSTEM_OLED_H
#define SYSTEM_OLED_H

#include <Wire.h>
#include <Adafruit_GFX.h>
#include "include/config.h"

// Task handle
extern TaskHandle_t oledTaskHandle;

// Active OLED display, chosen at init from the `oledSh1106` setting (SSD1306 is the default;
// SH1106 is for clone modules that ACK the same I2C address but use an incompatible controller -
// see the "OLED Settings" card on the Hardware Settings page). Only the Adafruit_GFX drawing
// primitives (print/setCursor/drawBitmap/fillRect/...) are called through this pointer - they're
// virtual-dispatched the same way regardless of which concrete driver is active. The handful of
// driver-specific calls (begin/clearDisplay/display/getBuffer/raw commands) go through the oled*()
// helpers below instead, since those aren't part of the Adafruit_GFX base interface.
extern Adafruit_GFX *display;

// Raw framebuffer bytes for /api/oled-framebuffer (1 bit per pixel, OLED_WIDTH*OLED_HEIGHT/8 bytes)
uint8_t *getOledBuffer();

// Low-level command byte (0x00 control prefix + cmd), identical I2C wire format on both
// SSD1306 and SH1106 - used directly instead of either library's own command method so the
// power/contrast code in web_handlers_hw_settings.cpp doesn't need to know which driver is active
void oledSendCommand(uint8_t cmd);

// Function to create and start OLED task
void initOledTask();

// OLED task function
void oledTask(void *parameter);

// Display helper functions
void displayWiFiStatus();
void displaySystemInfo();
void displayDownloadProgress();
void displayFirmwareUpdateProgress();
void displayRebootMessage();
void displayFirmwareReadyMessage();
// Notice on the OLED (title bar, wrapped text, a small bottom line), from any task. Updates, downloads
// and reboot still come first.
//   alarm = true:  inverted (white screen), shown at once, over calls, and it turns a switched-off display
//                  on; stays until the button is pressed (that press does nothing else) or ms pass.
//   alarm = false: shown for ms once no call / page is on (the time starts when it shows); dropped when
//                  it could not show within a minute. A newer notice replaces an older one.
void oledNotify(const char *title, const char *text, const char *bottom, uint32_t ms, bool alarm = false, bool overCalls = false);
void displayArduinoOtaProgress();

// Firmware update progress tracking (defined in modem_flasher.cpp and system_firmware.cpp)
extern volatile bool modemFirmwareUpdateActive;
extern volatile int modemFirmwareUpdateProgress;
extern volatile unsigned long modemFirmwareBytesTotal;
extern volatile unsigned long modemFirmwareBytesWritten;

extern volatile bool espFirmwareUpdateActive;
extern volatile int espFirmwareUpdateProgress;
extern volatile unsigned long espFirmwareBytesTotal;
extern volatile unsigned long espFirmwareBytesWritten;
extern volatile bool espFirmwareReadyToFlash;

#endif // SYSTEM_OLED_H
