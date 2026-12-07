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

#endif // WEB_HANDLERS_BOOTLOGOS_H
