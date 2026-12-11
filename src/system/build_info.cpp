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
 * build_info.cpp - see build_info.h. Keep it this small: it is compiled again on every build.
 */
#include "src/system/build_info.h"
// Written before each build (build-firmware.sh, tools/pio_build_date.py) with the time in it, so the
// content changes: arduino-cli only compiles a file again when its content (or an include) changed,
// touching it is not enough. Not in git; a build without it (Arduino IDE) still works.
#if __has_include("build_stamp.h")
#include "build_stamp.h"
#endif

const char *firmwareBuildDate() { return __DATE__ " " __TIME__; }
