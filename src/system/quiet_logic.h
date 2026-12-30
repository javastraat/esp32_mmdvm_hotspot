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
 * quiet_logic.h - Quiet hours: the times and their text form (no Arduino), tested on the host (test/)
 *
 * Text form (one NVS string): "1;23:00;07:00" = on, from, to. The end is the first minute that is not quiet.
 */
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>

struct QuietHours {
  bool     on = false;
  uint16_t from = 23 * 60, to = 7 * 60;            // minutes of the day, local time
};

// "7:05", "23:00" -> minutes of the day, -1 = not a time
inline int quietMinutes(const char *s) {
  int h = 0, m = 0, n = 0, d = 0;
  for (; *s >= '0' && *s <= '9'; s++, d++) h = h * 10 + (*s - '0');
  if (d < 1 || d > 2 || *s++ != ':') return -1;
  for (; *s >= '0' && *s <= '9'; s++, n++) m = m * 10 + (*s - '0');
  return n == 2 && !*s && h < 24 && m < 60 ? h * 60 + m : -1;
}

inline void quietText(uint16_t minutes, char *out, size_t size) {
  snprintf(out, size, "%02u:%02u", (unsigned)(minutes / 60 % 24), (unsigned)(minutes % 60));
}

// One click of the knob: the next or previous whole step (13:52 -> 13:55 or 13:50), over midnight too
inline uint16_t quietTurn(uint16_t minutes, int dir, int step) {
  int m = dir > 0 ? (minutes / step + 1) * step : ((minutes + step - 1) / step - 1) * step;
  return (uint16_t)((m + 1440) % 1440);
}

// Quiet at this minute of the day? Also over midnight; the same from and to = never
inline bool quietAt(const QuietHours &q, int minute) {
  if (!q.on || minute < 0 || q.from == q.to) return false;
  return q.from < q.to ? minute >= q.from && minute < q.to : minute >= q.from || minute < q.to;
}

// Damaged text (an edited configuration file): off, with the times that could be read
inline QuietHours quietParse(const char *s) {
  QuietHours q;
  char a[8], b[8];
  if (!s || (s[0] != '0' && s[0] != '1') || s[1] != ';') return q;
  const char *mid = strchr(s + 2, ';');
  if (!mid || mid - s - 2 >= (int)sizeof(a) || strlen(mid + 1) >= sizeof(b)) return q;
  memcpy(a, s + 2, mid - s - 2);
  a[mid - s - 2] = 0;
  strcpy(b, mid + 1);
  int from = quietMinutes(a), to = quietMinutes(b);
  if (from < 0 || to < 0 || from == to) return q;
  q.on = s[0] == '1';
  q.from = (uint16_t)from;
  q.to = (uint16_t)to;
  return q;
}

inline void quietFormat(const QuietHours &q, char *out, size_t size) {
  char a[8], b[8];
  quietText(q.from, a, sizeof(a));
  quietText(q.to, b, sizeof(b));
  snprintf(out, size, "%d;%s;%s", q.on ? 1 : 0, a, b);
}
