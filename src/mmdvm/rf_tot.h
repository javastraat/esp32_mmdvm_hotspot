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
 * rf_tot.h - Transmit time limit for calls from the radio (pure, no Arduino)
 *
 * MMDVMHost [General] Timeout: an RF call longer than the limit stops going to the network; the rest of
 * that transmission is dropped until the radio unkeys. One RfTot per mode; the mode calls
 * rfTotStart() when its RF call starts (optional: the first check starts it too), rfTotCheck() before
 * each frame it sends to the network and rfTotStop() when the RF call ends. Seconds 0 = no limit.
 *
 * Ported from fernandofatech's (Fernando) Community Edition fork
 * (github.com/fernandofatech/esp32-mmdvm-hotspot-ce, commit e7712ce): all credit to him.
 */
#pragma once
#include <stdint.h>

struct RfTot {
  uint32_t startMs;
  bool on, hit;
};
enum : uint8_t { RF_TOT_OK = 0, RF_TOT_EXPIRED = 1, RF_TOT_BLOCKED = 2 };   // EXPIRED: just now, once

inline void rfTotStart(RfTot &t, uint32_t nowMs) { t.startMs = nowMs; t.on = true; t.hit = false; }
inline void rfTotStop(RfTot &t) { t.on = false; t.hit = false; }
inline uint8_t rfTotCheck(RfTot &t, uint32_t nowMs, uint32_t limitS) {
  if (!t.on) rfTotStart(t, nowMs);
  if (t.hit) return RF_TOT_BLOCKED;
  if (limitS && (uint32_t)(nowMs - t.startMs) >= limitS * 1000UL) { t.hit = true; return RF_TOT_EXPIRED; }
  return RF_TOT_OK;
}
