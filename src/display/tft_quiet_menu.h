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
 * tft_quiet_menu.h - Menu item "Quiet hours" of the TFT boards (Settings): on / off, from and to (system_quiet.h)
 *
 * Push a time, turn to change it (5 minutes a click, 30 while spinning fast), push to save, hold to leave it.
 * Part of tft_display.cpp (uses its drawing functions), included there once.
 */
#pragma once

enum : uint8_t { QH_ON, QH_FROM, QH_TO, QH_BACK, QH_COUNT };
static int qhSel = 0;
static bool qhEdit = false;                      // the time of the chosen row is being changed
static uint16_t qhValue = 0;                     // the new time (minutes of the day)
static unsigned long qhInputMs = 0;

static void qhOpen() { qhSel = QH_ON; qhEdit = false; qhInputMs = millis(); }

static void drawQuietPage() {
  QuietHours q = quietHoursGet();
  auto hhmm = [](uint16_t m) { char s[8]; quietText(m, s, sizeof(s)); return String(s); };
  const String rows[QH_COUNT] = {String("Quiet hours: ") + (q.on ? "on" : "off"), "From: " + hhmm(q.from), "To:   " + hhmm(q.to), "Back"};
  g->fillScreen(C_BG);
  drawHeader("QUIET");
  for (int i = 0; i < QH_COUNT; i++) {
    int16_t y = 28 + i * 26;
    bool sel = i == qhSel;
    if (sel) g->fillRoundRect(4, y - 4, g->width() - 8, 24, 3, C_BAR);
    if (sel && qhEdit) printFit((i == QH_FROM ? "From: " : "To:   ") + hhmm(qhValue) + "  < turn >", 12, y, 2, C_ORANGE, 24);
    else printFit(rows[i], 12, y, 2, sel ? RGB565_WHITE : C_MUTED, 24);
  }
  time_t now = time(nullptr);
  struct tm t;
  localtime_r(&now, &t);
  if (now < 1600000000) centerText("The clock is not set yet, so it is never quiet", 136, 1, C_ORANGE);
  else centerText("Now " + hhmm(t.tm_hour * 60 + t.tm_min) + (quietHoursNow() ? ": it is quiet" : ""), 136, 1, C_MUTED);
  centerText(qhEdit ? "Turn=5 min, fast=30  Push=save  Hold=cancel" : qhSel == QH_ON ? "Push=on / off  Hold=back"
             : qhSel == QH_BACK ? "Push=back" : "Push=change  Hold=back", g->height() - 11, 1, C_DIM);
  flush();
}

static int qhStep(int dir) {                     // the last 5 clicks the same way within 0.4 s = fast (as in the lists)
  static unsigned long at[5] = {};
  static int last = 0;
  if (dir != last) memset(at, 0, sizeof(at));
  last = dir;
  memmove(at, at + 1, sizeof(at) - sizeof(at[0]));
  at[4] = millis();
  return at[0] && at[4] - at[0] < 400 ? 30 : 5;
}

static void qhSave(const QuietHours &q) {
  if (!quietHoursSet(q)) tftNotify("QUIET HOURS", "Could not be saved", "", 2500);
}

static bool quietInput(uint8_t ev) {             // true = back to the menu
  qhInputMs = millis();
  int dir = ev == EV_RIGHT ? 1 : ev == EV_LEFT ? -1 : 0;
  QuietHours q = quietHoursGet();
  if (qhEdit) {
    if (dir) { qhValue = quietTurn(qhValue, dir, qhStep(dir)); return false; }
    if (ev == EV_PUSH_LONG) { qhEdit = false; return false; }
    (qhSel == QH_FROM ? q.from : q.to) = qhValue;
    if (q.from == q.to) { tftNotify("QUIET HOURS", "Choose another time", "From and To cannot be the same", 2500); return false; }
    qhEdit = false;
    qhSave(q);
    return false;
  }
  if (dir) { qhSel = (qhSel + dir + QH_COUNT) % QH_COUNT; return false; }
  if (ev == EV_PUSH_LONG || qhSel == QH_BACK) return true;
  if (qhSel == QH_ON) { q.on = !q.on; qhSave(q); }
  else { qhEdit = true; qhValue = qhSel == QH_FROM ? q.from : q.to; }
  return false;
}
