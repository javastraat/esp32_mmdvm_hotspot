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
 * system_quiet.cpp - Quiet hours, see system_quiet.h
 */
#include "src/system/system_quiet.h"
#include <Preferences.h>
#include <time.h>
#include "src/system/system_logger.h"

static QuietHours quiet;
static portMUX_TYPE quietMux = portMUX_INITIALIZER_UNLOCKED;   // web task, screen and mesh tasks

static void putQuiet(const QuietHours &q) {
  portENTER_CRITICAL(&quietMux);
  quiet = q;
  portEXIT_CRITICAL(&quietMux);
}

void quietHoursLoad(const String &text) { putQuiet(quietParse(text.c_str())); }

QuietHours quietHoursGet() {
  portENTER_CRITICAL(&quietMux);
  QuietHours q = quiet;
  portEXIT_CRITICAL(&quietMux);
  return q;
}

bool quietHoursSet(const QuietHours &q) {
  char s[24];
  quietFormat(q, s, sizeof(s));
  Preferences p;
  bool ok = false;
  if (p.begin("mmdvm", false)) {
    ok = p.putString("quiet_hours", s) == strlen(s);
    p.end();
  }
  if (ok) putQuiet(q);
  addLogMessage(ok ? String("[Quiet] Quiet hours ") + (q.on ? String("on: ") + (s + 2) : String("off"))
                   : String("[Quiet] ERROR: could not save the quiet hours (NVS full?)"));
  return ok;
}

bool quietHoursNow() {
  QuietHours q = quietHoursGet();
  if (!q.on) return false;
  time_t now = time(nullptr);
  if (now < 1600000000) return false;              // no clock yet
  struct tm t;
  localtime_r(&now, &t);
  return quietAt(q, t.tm_hour * 60 + t.tm_min);
}

void processQuietHours() {
  static uint32_t lastMs = 0;
  static bool was = false;
  if (millis() - lastMs < 1000) return;
  lastMs = millis();
  bool now = quietHoursNow();
  if (now != was) addLogMessage(now ? "[Quiet] Quiet hours: screen, pop-ups, Telegram and watch list are quiet (not a 112)" : "[Quiet] Quiet hours are over");
  was = now;
}
