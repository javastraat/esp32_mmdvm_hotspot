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
 * callsign_country.h - Country from the callsign prefix (fallback when the DMR lookup has none)
 *
 * Based on the international allocation of call sign series (ITU Radio Regulations, Appendix 42).
 * Returns the country name in the same spelling as the DMR database (RadioID), so the world map
 * (TFT) and the flags (web, TFT) find it. Empty string when the prefix is unknown.
 */

#ifndef CALLSIGN_COUNTRY_H
#define CALLSIGN_COUNTRY_H

#include <Arduino.h>

// "PD2EMC" → "Netherlands", "DL1ABC/P" → "Germany", "PA/DL1ABC" → "Netherlands" (where the
// operator is), "PD2EMC Albert" (talker alias) → "Netherlands"
String countryFromCallsign(const String &callsign);

#endif // CALLSIGN_COUNTRY_H
