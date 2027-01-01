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
 * system_telemetry.h - Optional usage report, OFF until the owner switches it on (Firmware page)
 *
 * Off: nothing is sent and no ID is made. On: about every 6 hours one small HTTPS request to the community
 * server of fernandofatech (PU2TQF), hotspot.moretes.com, with a random ID made on the hotspot (not the
 * MAC), firmware version, board, uptime, reset reason, free memory, Wi-Fi signal, active mode and DMR
 * network name. No callsign, DMR ID, Wi-Fi name, password or address. A second switch, also off, adds the
 * callsign and the location rounded to about 10 km, for the public map.
 *
 * Switching it off deletes the record on the server and the ID here. The settings are in their own NVS
 * namespace, so an exported configuration never holds the ID. What the server keeps, and how to use the
 * public numbers on a web page: docs/telemetry.md. Runs in the web server loop, like the firmware check.
 */
#pragma once
#include <Arduino.h>

void   telemetrySetup();                          // at boot, reads the two switches
void   processTelemetry();                        // web server task, every loop
bool   telemetryOn();
bool   telemetryOnMap();
void   telemetrySet(bool on, bool map);           // web server task
String telemetryPayload();                        // exactly what the next report sends ("" = off)
String telemetryState();                          // for the web page: "off", "sent 5 min ago (HTTP 200)" ...
void   telemetryClear();                          // settings reset: back to off
