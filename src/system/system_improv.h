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
 * system_improv.h - Improv Wi-Fi over USB serial
 *
 * Lets the web flasher (ESP Web Tools) set the WiFi network right after flashing: the browser
 * asks for SSID + password and sends them over the same USB serial port. Written from the public
 * protocol description (https://www.improv-wifi.com/serial/), no SDK code used.
 *
 * Packet (both directions): "IMPROV" | version 1 | type | length | data... | checksum (sum of all
 * previous bytes, low byte), followed by '\n' when sent by us. Types: 1 current state, 2 error
 * state, 3 RPC command, 4 RPC result.
 *
 * New credentials are only stored (WiFi slot 0) once the connection works; a typo cannot wipe
 * working settings. The serial task also feeds the hidden origin command (system_origin.h).
 */

#ifndef SYSTEM_IMPROV_H
#define SYSTEM_IMPROV_H

#include <Arduino.h>

// Starts the serial task (Improv + origin command). Call early in setup(), after loadSettings().
void initImprovTask();

#endif // SYSTEM_IMPROV_H
