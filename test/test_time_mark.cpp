/*
 * ESP32 MMDVM Hotspot
 * Copyright (c) 2025-2026 PD2EMC and PD8JO
 *
 * Amateur Radio Non-Commercial License: free for licensed radio amateurs,
 * no commercial use without the written consent of the authors.
 * See LICENSE in the project root:
 * https://github.com/javastraat/esp32_mmdvm_hotspot
 */

// Host tests of the time marks (src/system/time_mark.h). Build and run from the repo root:
//   c++ -std=c++17 -I. -o test_time_mark test/test_time_mark.cpp && ./test_time_mark
#include <cstdio>
#include "src/system/time_mark.h"

static int failures = 0, checks = 0;
#define CHECK(cond) do { checks++; if (!(cond)) { failures++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

int main() {
  // The bug: marked and tested in the same millisecond, "| 1" says "long ago" on every even one
  int oldWrong = 0, newWrong = 0;
  for (uint32_t now = 1000; now < 2000; now++) {
    uint32_t old = now | 1;
    if (!(old && now - old < 3000)) oldWrong++;
    if (!timeMarkWithin(timeMark(now), now, 3000)) newWrong++;
  }
  CHECK(oldWrong == 500);
  CHECK(newWrong == 0);

  CHECK(!timeMarkWithin(0, 5, 3000));                       // never happened
  CHECK(timeMark(0) == 1);                                  // 0 stays reserved for "never"
  CHECK(timeMarkWithin(1000, 3999, 3000));
  CHECK(!timeMarkWithin(1000, 4000, 3000));
  CHECK(timeMarkWithin(0xFFFFFF00u, 0x00000100u, 3000));    // millis() rolls over after 49.7 days
  CHECK(!timeMarkWithin(1000, 1000 + 0x90000000u, 3000));   // 28 days ago is not "just now"

  printf("time_mark: %d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
