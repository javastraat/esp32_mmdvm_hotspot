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
 * web_handlers_bootlogos.h — Bootlogos Package Installer Routes
 *
 * Downloads the boot logo ZIP from GitHub and extracts the .bin files onto
 * either LittleFS (internal flash) or SD card — the OLED pack (/bootlogos)
 * or the TFT colour pack (/bootlogos_tft), picked at compile time by board type.
 *
 * Routes:
 *   POST /api/bootlogos/install?target=littlefs|sdcard
 *   GET  /api/bootlogos/status
 */

#ifndef WEB_HANDLERS_BOOTLOGOS_H
#define WEB_HANDLERS_BOOTLOGOS_H

void registerBootlogosRoutes();
void performBootlogosInstall();

#include <Arduino.h>
// Install state, also used by the knob menu (Boot logo screen): set the target ("littlefs" / "sdcard")
// and bootlogosInstallRequested; the web server task downloads and a small task extracts.
extern volatile bool bootlogosInstallRequested;
extern String        bootlogosInstallTarget;
extern volatile bool bootlogosInstallActive;
extern volatile int  bootlogosInstallProgress;   // 0-100
extern volatile int  bootlogosFilesInstalled;
extern String        bootlogosInstallStatus;

#endif // WEB_HANDLERS_BOOTLOGOS_H
