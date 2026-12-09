/*
 * ESP32 MMDVM Hotspot
 * Copyright (c) 2025-2026 PD2EMC and PD8JO
 *
 * Amateur Radio Non-Commercial License: free for licensed radio amateurs,
 * no commercial use without the written consent of the authors.
 * See LICENSE in the project root:
 * https://github.com/javastraat/esp32_mmdvm_hotspot
 */

#include "src/system/system_worldmap.h"
#include "src/display/worldmap_data.h"

bool findCountryLatLon(const String &name, float &lat, float &lon, const char **iso) {
  static String cachedName;
  static int cachedIdx = -1;
  if (name.length() == 0) return false;
  if (name != cachedName) {
    cachedName = name;
    cachedIdx = -1;
    for (size_t i = 0; i < sizeof(WORLDMAP_COUNTRIES) / sizeof(WORLDMAP_COUNTRIES[0]); i++) {
      if (strcasecmp(WORLDMAP_COUNTRIES[i].name, name.c_str()) == 0) { cachedIdx = (int)i; break; }
    }
  }
  if (cachedIdx < 0) return false;
  lat = WORLDMAP_COUNTRIES[cachedIdx].lat10 / 10.0f;
  lon = WORLDMAP_COUNTRIES[cachedIdx].lon10 / 10.0f;
  if (iso) *iso = WORLDMAP_COUNTRIES[cachedIdx].iso;
  return true;
}
