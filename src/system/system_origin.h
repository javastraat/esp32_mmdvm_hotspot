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
 * system_origin.h - Copyright, license and origin information
 *
 * One place for everything that identifies this firmware as the work of
 * PD2EMC & PD8JO: boot credits, the X-Powered-By header, the unlisted
 * /api/origin endpoint, the hidden serial command and the watermark that is
 * compiled into the binary.
 */

#ifndef SYSTEM_ORIGIN_H
#define SYSTEM_ORIGIN_H

#include <Arduino.h>

#define ORIGIN_PROJECT     "ESP32 MMDVM Hotspot"
#define ORIGIN_AUTHORS     "PD2EMC & PD8JO"
#define ORIGIN_COPYRIGHT   "Copyright (c) 2025-2026 PD2EMC & PD8JO"
#define ORIGIN_LICENSE     "Amateur Radio Non-Commercial License"
#define ORIGIN_URL         "https://github.com/javastraat/esp32_mmdvm_hotspot"
#define ORIGIN_POWERED_BY  "ESP32-MMDVM-Hotspot (PD2EMC/PD8JO)"

// Hidden serial command: type this word in the USB serial monitor + Enter
#define ORIGIN_SERIAL_COMMAND "pd2emc"

// Unique marker compiled into every firmware binary. Search a flash dump for it:
//   esptool.py read_flash 0 ALL dump.bin && strings dump.bin | grep PD2EMC-PD8JO
#define ORIGIN_FINGERPRINT "PD2EMC-PD8JO-ORIGIN-7F3A9C21"

const char* getOriginWatermark();     // full watermark string (kept in the binary)
void        logOriginBanner();        // credit lines at boot (serial + web log)
String      getOriginJson();          // JSON for /api/origin
void        originSerialByte(char c);  // one received serial byte; answers the hidden serial command
// The /license page itself lives in web/pages/system_license.h

#endif // SYSTEM_ORIGIN_H
