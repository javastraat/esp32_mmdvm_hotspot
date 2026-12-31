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
 * wireguard_logic.h - When does the internet traffic go through the tunnel, and when does the tunnel close?
 *
 * No Arduino code: test/test_wireguard.cpp runs it on the Mac. Used by service_wireguard.cpp.
 *   - The route moves to the tunnel only after the server has answered.
 *   - The route changes between two calls, but waits at most WG_QUIET_MAX_MS for that.
 *   - No answer for WG_LOST_MS: close, normal internet again, and a new try from the start.
 */

#ifndef WIREGUARD_LOGIC_H
#define WIREGUARD_LOGIC_H

#include <cstdint>

static const uint32_t WG_APPLY_MS     = 1500;     // more settings may follow: open the tunnel only once
static const uint32_t WG_QUIET_MS     = 2000;     // no call for this long = quiet
static const uint32_t WG_QUIET_MAX_MS = 60000;
static const uint32_t WG_LOST_MS      = 60000;

enum class WgDo : uint8_t { Stay, TakeRoute, Close };

struct WgIn {
  uint32_t now;
  bool     answers;        // the server has answered and the keys are fresh
  bool     hasRoute;       // the internet traffic goes through the tunnel (Wi-Fi takes it back when it reconnects)
  bool     stop;           // switched off, or other settings
  bool     quiet;          // no call now
  bool     starting;       // the hotspot has just started: no waiting
};

struct WgWatch {
  bool     used = false;       // the route was ours at some time in this tunnel
  bool     waiting = false;    // for a quiet moment
  bool     silent = true;      // no answer since silentMs
  uint32_t silentMs, waitMs = 0;

  explicit WgWatch(uint32_t now) : silentMs(now) {}

  bool mayMove(const WgIn &in) {
    if (in.quiet || in.starting) { waiting = false; return true; }
    if (!waiting) { waiting = true; waitMs = in.now; }
    if (in.now - waitMs < WG_QUIET_MAX_MS) return false;
    waiting = false;
    return true;
  }

  WgDo step(const WgIn &in) {
    if (in.stop) return !used || mayMove(in) ? WgDo::Close : WgDo::Stay;
    if (!in.answers) {
      waiting = false;
      if (!silent) { silent = true; silentMs = in.now; }
      return in.now - silentMs >= WG_LOST_MS ? WgDo::Close : WgDo::Stay;
    }
    silent = false;
    if (in.hasRoute) { waiting = false; return WgDo::Stay; }
    if (!used && !mayMove(in)) return WgDo::Stay;       // later on it is only taken back: at once
    used = true;
    return WgDo::TakeRoute;
  }
};

#endif // WIREGUARD_LOGIC_H
