/*
 * ESP32 MMDVM Hotspot
 * Copyright (c) 2025-2026 PD2EMC and PD8JO
 *
 * Amateur Radio Non-Commercial License: free for licensed radio amateurs,
 * no commercial use without the written consent of the authors.
 * See LICENSE in the project root:
 * https://github.com/javastraat/esp32_mmdvm_hotspot
 */

// Host tests of the quiet hours (src/system/quiet_logic.h). Build and run from the repo root:
//   c++ -std=c++17 -I. -o test_quiet test/test_quiet.cpp && ./test_quiet
#include <cstdio>
#include <string>
#include "src/system/quiet_logic.h"

static int failures = 0, checks = 0;
#define CHECK(cond) do { checks++; if (!(cond)) { failures++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

static int count(const QuietHours &q) { int n = 0; for (int m = 0; m < 1440; m++) n += quietAt(q, m); return n; }
static std::string again(const char *s) { char b[24]; quietFormat(quietParse(s), b, sizeof(b)); return b; }

int main() {
  CHECK(quietMinutes("00:00") == 0 && quietMinutes("23:59") == 1439 && quietMinutes("7:05") == 425);
  for (const char *bad : {"", "7", "24:00", "12:60", "12:5", "12:005", "123:00", ":30", "-1:00", "12:30 ", "ab:cd", "12;30"}) CHECK(quietMinutes(bad) == -1);

  QuietHours night;                                // the default times, over midnight
  CHECK(!night.on && count(night) == 0);
  night.on = true;
  CHECK(count(night) == 8 * 60);
  CHECK(!quietAt(night, 1379) && quietAt(night, 1380) && quietAt(night, 1439) && quietAt(night, 0) && quietAt(night, 419) && !quietAt(night, 420));
  CHECK(!quietAt(night, -1));                      // no clock

  QuietHours day;
  day.on = true; day.from = 13 * 60; day.to = 14 * 60 + 30;
  CHECK(count(day) == 90 && !quietAt(day, 779) && quietAt(day, 780) && quietAt(day, 869) && !quietAt(day, 870));
  day.to = day.from;
  CHECK(count(day) == 0);
  day.from = 1; day.to = 0;                        // all but one minute
  CHECK(count(day) == 1439);

  CHECK(again("1;23:00;07:00") == "1;23:00;07:00" && again("0;1:30;14:05") == "0;01:30;14:05");
  for (const char *bad : {"", "1", "1;", "1;23:00", "1;23:00;", "1;25:00;07:00", "2;23:00;07:00", "1;08:00;08:00", "1;23:00;07:00;x", "1;999999999999;07:00"}) CHECK(again(bad) == "0;23:00;07:00");
  CHECK(!quietParse(nullptr).on);

  // The knob
  CHECK(quietTurn(832, 1, 5) == 835 && quietTurn(832, -1, 5) == 830 && quietTurn(835, 1, 5) == 840 && quietTurn(835, -1, 5) == 830);
  CHECK(quietTurn(1435, 1, 5) == 0 && quietTurn(1439, 1, 30) == 0 && quietTurn(0, -1, 5) == 1435 && quietTurn(0, -1, 30) == 1410 && quietTurn(3, -1, 5) == 0);
  for (int step : {5, 30})
    for (int dir : {1, -1})
      for (int m = 0; m < 1440; m++) { int t = quietTurn(m, dir, step); CHECK(t >= 0 && t < 1440 && t % step == 0 && t != m); }

  printf("%d checks, %d failures\n", checks, failures);
  return failures != 0;
}
