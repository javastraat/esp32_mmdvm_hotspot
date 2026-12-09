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
 * system_worldmap.h - Country name -> lat/lon lookup, shared by the TFT call screen
 * (BOARD_HAS_TFT only) and the web Live View (all boards). Backed by the same
 * WORLDMAP_COUNTRIES table in src/display/worldmap_data.h.
 */

#ifndef SYSTEM_WORLDMAP_H
#define SYSTEM_WORLDMAP_H

#include <Arduino.h>

// Country name (from the DMR user database, same as the web flags) -> label point.
// Returns false if the country isn't in the table.
bool findCountryLatLon(const String &name, float &lat, float &lon, const char **iso = nullptr);

#endif // SYSTEM_WORLDMAP_H
