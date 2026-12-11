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
 * build_info.h - When this firmware was built ("Dec 11 2026 15:36:18")
 *
 * __DATE__ / __TIME__ are fixed when a file is compiled. Used in headers, they kept the time of the
 * last full compile of whatever included them: Arduino IDE, arduino-cli and PlatformIO reuse object
 * files that did not change, so a fresh firmware could show a build time hours old. They live in this
 * one small file now, and every build makes it compile again: build-firmware.sh writes
 * src/system/build_stamp.h (the time, not in git) before compiling, and so does
 * tools/pio_build_date.py for every PlatformIO build. (A plain Arduino IDE build still reuses it.)
 */
#pragma once

const char *firmwareBuildDate();
