/*
 * ESP32 MMDVM Hotspot
 * Copyright (c) 2025-2026 PD2EMC and PD8JO
 *
 * Amateur Radio Non-Commercial License: free for licensed radio amateurs,
 * no commercial use without the written consent of the authors.
 * See LICENSE in the project root:
 * https://github.com/javastraat/esp32_mmdvm_hotspot
 */

// Host tests of the WireGuard route (src/services/wireguard_logic.h). Build and run from the repo root:
//   c++ -std=c++17 -I. -o test_wireguard test/test_wireguard.cpp && ./test_wireguard
#include <cstdio>
#include <initializer_list>
#include "src/services/wireguard_logic.h"

static int failures = 0, checks = 0;
#define CHECK(cond) do { checks++; if (!(cond)) { failures++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

struct Sim {                                      // one step per second, the route follows what step() says
  uint32_t t; WgWatch w; WgIn in; bool closed = false; int taken = 0;
  explicit Sim(uint32_t start) : t(start), w(start), in{start, false, false, false, true, false} {}
  void run(int seconds) {
    for (int i = 0; i < seconds && !closed; i++) {
      t += 1000; in.now = t;
      WgDo d = w.step(in);
      if (d == WgDo::TakeRoute) { in.hasRoute = true; taken++; }
      if (d == WgDo::Close) { closed = true; in.hasRoute = false; }
    }
  }
};

int main() {
  for (uint32_t start : {0u, 5000u, 0xFFFFFFFFu - 30000u}) {     // also when millis() starts again
    { Sim s(start); s.run(59); CHECK(!s.closed && !s.in.hasRoute); s.run(1); CHECK(s.closed && s.taken == 0); }   // never answers
    { Sim s(start); s.run(5); s.in.answers = true; s.run(1); CHECK(s.in.hasRoute && s.w.used); s.run(5000); CHECK(!s.closed && s.taken == 1); }
    { Sim s(start); s.in.answers = true; s.in.quiet = false; s.run(60); CHECK(!s.in.hasRoute && s.w.waiting);     // busy: at most a minute
      s.run(1); CHECK(s.in.hasRoute && !s.w.waiting); }
    { Sim s(start); s.in.answers = true; s.in.quiet = false; s.run(10); s.in.quiet = true; s.run(1); CHECK(s.in.hasRoute); }
    { Sim s(start); s.in.answers = true; s.in.quiet = false; s.in.starting = true; s.run(1); CHECK(s.in.hasRoute); }
    { Sim s(start); s.in.answers = true; s.run(1); s.in.quiet = false; s.in.stop = true; s.run(60); CHECK(!s.closed); s.run(1); CHECK(s.closed); }
    { Sim s(start); s.in.answers = true; s.run(1); s.in.stop = true; s.run(1); CHECK(s.closed); }
    { Sim s(start); s.in.quiet = false; s.in.stop = true; s.run(1); CHECK(s.closed); }                            // not used yet: close at once
    { Sim s(start); s.in.answers = true; s.run(1); s.in.hasRoute = false; s.in.quiet = false; s.run(1); CHECK(s.in.hasRoute && s.taken == 2); }  // Wi-Fi came back
    { Sim s(start); s.in.answers = true; s.run(100); s.in.answers = false; s.run(59); CHECK(!s.closed);           // a short gap
      s.in.answers = true; s.run(10); s.in.answers = false; s.run(60); CHECK(!s.closed); s.run(1); CHECK(s.closed); }
  }
  printf("%d checks, %d failures\n", checks, failures);
  return failures != 0;
}
