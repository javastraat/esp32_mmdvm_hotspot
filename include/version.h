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
 * version.h - Firmware version (rewritten by build-firmware.sh)
 *
 * On its own, outside config.h, on purpose: only src/system/system_firmware.cpp includes it, so a
 * new version recompiles that one file instead of everything that includes config.h. Use the
 * firmwareVersion String everywhere else, not this define.
 */

#ifndef VERSION_H
#define VERSION_H

//#define FIRMWARE_VERSION "20261211_ESP32"
#define FIRMWARE_VERSION "20261211_ESP32_BETA"

#endif // VERSION_H
