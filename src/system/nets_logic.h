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
 * nets_logic.h - Net reminder: the list, its text form and the rules (no Arduino), tested on the host (test/)
 *
 * A net has a day (or every day), a time (local), a talkgroup or reflector and / or a name, how many minutes
 * before it the reminder comes, and the ways to tell (the same bits as the watch list).
 * Text form (one NVS string): "7|20:00|10|3|TG 204|Sunday net;0|19:30|0|2|REF001 C|" = day (0 = every day,
 * 1-7 = Monday-Sunday) | time | minutes before | ways | where | name.
 *
 * The rule: one reminder for each time the net is on, from "minutes before" until its start. So after a
 * restart, or when the quiet hours end, it still comes when the net has not started yet.
 */
#pragma once
#include <utility>
#include "src/system/quiet_logic.h"          // quietMinutes(), quietText()
#include "src/system/watchlist_logic.h"      // watchClean(), the ways

static const int NETS_MAX = 10;
static const uint8_t NET_BEFORE = 10, NET_BEFORE_MAX = 60;   // minutes
static const int NET_DAY = 24 * 60, NET_WEEK = 7 * NET_DAY;

enum NetResult : uint8_t { NET_ADDED, NET_SAVED, NET_BAD_DAY, NET_BAD_TIME, NET_BAD_BEFORE, NET_BAD_WHERE, NET_EMPTY,
                           NET_TWICE, NET_FULL, NET_UNKNOWN, NET_NOT_SAVED };

struct NetEntry {
  uint32_t id;                                     // for the web page; new after a restart, not saved
  uint32_t toldUntil;                              // clock (s): this time is told already; not saved
  uint32_t showFor;                                // clock (s): start of the net still to show on the screen, 0 = none; not saved
  uint16_t minute;                                 // of the day, local time
  uint8_t  day;                                    // 0 = every day, 1-7 = Monday-Sunday
  uint8_t  before;                                 // minutes
  uint8_t  ways;                                   // WatchWay bits
  char     where[24];                              // "TG 204", "REF001 C" or ""
  char     name[40];                               // UTF-8 or ""
};

// The name as typed -> as kept: no control characters or separators, single spaces, cut at a whole letter
inline void netCleanName(const char *in, char *out, size_t size) {
  size_t n = 0;
  for (; *in; in++) {
    unsigned char c = (unsigned char)*in;
    if (c < 0x20 || c == 0x7F || c == ';' || c == '|') c = ' ';
    if (c == ' ' && (!n || out[n - 1] == ' ')) continue;
    if (n + 1 >= size) {
      if ((c & 0xC0) == 0x80) {                    // inside a letter: take the start of it out again
        while (n && ((unsigned char)out[n - 1] & 0xC0) == 0x80) n--;
        if (n) n--;
      }
      break;
    }
    out[n++] = (char)c;
  }
  while (n && out[n - 1] == ' ') n--;
  out[n] = 0;
}

// The fields of the form -> an entry (id, toldUntil and showFor 0)
inline NetResult netMake(int day, const char *time, int before, int ways, const char *where, const char *name, NetEntry &out) {
  NetEntry e = {};
  if (day < 0 || day > 7) return NET_BAD_DAY;
  int minute = quietMinutes(time);
  if (minute < 0) return NET_BAD_TIME;
  if (before < 0 || before > NET_BEFORE_MAX) return NET_BAD_BEFORE;
  if (where[strspn(where, " ")] && !watchClean(where, e.where, sizeof(e.where))) return NET_BAD_WHERE;
  netCleanName(name, e.name, sizeof(e.name));
  if (!e.where[0] && !e.name[0]) return NET_EMPTY;
  e.day = (uint8_t)day;
  e.minute = (uint16_t)minute;
  e.before = (uint8_t)before;
  e.ways = (uint8_t)(ways & WATCH_WAYS);
  out = e;
  return NET_ADDED;
}

inline int netFind(const NetEntry *e, int count, uint32_t id) {
  for (int i = 0; id && i < count; i++) if (e[i].id == id) return i;
  return -1;
}

// id 0 = a new one (it gets newId), otherwise that entry is changed
inline NetResult netPut(NetEntry *e, int &count, uint32_t id, NetEntry n, uint32_t newId) {
  int at = netFind(e, count, id);
  if (id && at < 0) return NET_UNKNOWN;
  for (int i = 0; i < count; i++)
    if (i != at && e[i].day == n.day && e[i].minute == n.minute && !strcmp(e[i].where, n.where) && !strcmp(e[i].name, n.name)) return NET_TWICE;
  if (at >= 0) {
    bool sameTime = e[at].day == n.day && e[at].minute == n.minute && e[at].before == n.before;
    n.id = id;
    n.toldUntil = sameTime ? e[at].toldUntil : 0;
    n.showFor = 0;
    e[at] = n;
    return NET_SAVED;
  }
  if (count >= NETS_MAX) return NET_FULL;
  n.id = newId;
  n.toldUntil = n.showFor = 0;
  e[count++] = n;
  return NET_ADDED;
}

inline bool netRemove(NetEntry *e, int &count, uint32_t id) {
  int i = netFind(e, count, id);
  if (i < 0) return false;
  for (; i < count - 1; i++) e[i] = e[i + 1];
  count--;
  return true;
}

// Bad entries are skipped (the text can come from an edited configuration file). firstId: the ids count up from here
inline int netParse(const char *s, NetEntry *out, uint32_t firstId) {
  int count = 0;
  while (s && *s) {
    const char *end = strchr(s, ';');
    if (!end) end = s + strlen(s);
    std::string f[6];
    int n = 0;
    for (const char *p = s; p < end; p++) {
      if (*p == '|' && n < 5) n++;
      else f[n] += *p;
    }
    s = *end ? end + 1 : end;
    NetEntry e;
    if (n < 5 || f[0].size() != 1 || !watchDigits(f[0].c_str()) || !watchDigits(f[2].c_str()) || f[2].size() > 3 ||
        !watchDigits(f[3].c_str()) || f[3].size() > 3) continue;
    if (netMake(atoi(f[0].c_str()), f[1].c_str(), atoi(f[2].c_str()), atoi(f[3].c_str()), f[4].c_str(), f[5].c_str(), e) != NET_ADDED) continue;
    netPut(out, count, 0, e, firstId + count);
  }
  return count;
}

inline std::string netFormat(const NetEntry *e, int count) {
  std::string s;
  for (int i = 0; i < count; i++) {
    char head[32], hhmm[8];
    quietText(e[i].minute, hhmm, sizeof(hhmm));
    snprintf(head, sizeof(head), "%u|%s|%u|%u|", (unsigned)e[i].day, hhmm, (unsigned)e[i].before, (unsigned)e[i].ways);
    if (i) s += ';';
    s += head; s += e[i].where; s += '|'; s += e[i].name;
  }
  return s;
}

// Minutes until the net starts, 0 = in this minute. wday as in struct tm (0 = Sunday)
inline int netMinutesTo(const NetEntry &e, int wday, int minute) {
  if (!e.day) return (e.minute - minute + NET_DAY) % NET_DAY;
  return ((e.day % 7 - wday) * NET_DAY + e.minute - minute + 2 * NET_WEEK) % NET_WEEK;
}

// The one that starts first on top
inline void netSort(NetEntry *e, int count, int wday, int minute) {
  for (int i = 1; i < count; i++)
    for (int k = i; k > 0 && netMinutesTo(e[k], wday, minute) < netMinutesTo(e[k - 1], wday, minute); k--) std::swap(e[k], e[k - 1]);
}

// For the small screen: how long until it starts ("now", "12m", "3h 5m", "1d 22h"), and "Sun 20:00 TG 204, 10 min before"
inline std::string netSoonText(int to) {
  const int d = to / NET_DAY, h = to % NET_DAY / 60, m = to % 60;
  if (to <= 0) return "now";
  if (d) return std::to_string(d) + "d" + (h ? " " + std::to_string(h) + "h" : "");
  if (h) return std::to_string(h) + "h" + (m ? " " + std::to_string(m) + "m" : "");
  return std::to_string(m) + "m";
}
inline const char *netDayName(int day) {
  static const char *const DAYS[] = {"Every day", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"};
  return DAYS[day & 7];
}
inline std::string netLine(const NetEntry &e) {
  char hhmm[8];
  quietText(e.minute, hhmm, sizeof(hhmm));
  std::string s = (e.day ? std::string(netDayName(e.day), 3) : "Daily") + " " + hhmm;
  if (e.where[0]) { s += " "; s += e.where; }
  return s + (e.before ? ", " + std::to_string(e.before) + " min before" : ", at the start");
}

// One click of the knob: the next choice for "minutes before", as on the web page
inline uint8_t netBeforeTurn(uint8_t before, int dir) {
  static const uint8_t CHOICES[] = {0, 5, 10, 15, 30, 60};
  const int n = sizeof(CHOICES);
  if (dir > 0) { for (int i = 0; i < n; i++) if (CHOICES[i] > before) return CHOICES[i]; return CHOICES[0]; }
  for (int i = n - 1; i >= 0; i--) if (CHOICES[i] < before) return CHOICES[i];
  return CHOICES[n - 1];
}

// Looked at again and again: true once for each time the net is on. to = minutes until it starts
inline bool netDue(NetEntry &e, uint32_t now, int wday, int minute, int &to) {
  if (now < WATCH_CLOCK_SET) return false;
  to = netMinutesTo(e, wday, minute);
  if (to > e.before) return false;
  if (e.toldUntil > now + (NET_BEFORE_MAX + 2) * 60) e.toldUntil = 0;     // the clock was put back
  if (now < e.toldUntil) return false;
  e.toldUntil = now + (uint32_t)(to + 1) * 60;     // until the minute of the start is over
  return true;
}

// The clock at the start of a net that starts in "to" minutes, and back: 10 during the whole minute 19:50
inline uint32_t netStart(uint32_t now, int to) { return now - now % 60 + (uint32_t)to * 60; }
inline int netLeft(uint32_t start, uint32_t now) { return start > now ? (int)((start - now + 59) / 60) : 0; }

// The next net to show on the screen, -1 = none. Not any more when it has been on for a minute
inline int netToShow(NetEntry *e, int count, uint32_t now) {
  int first = -1;
  for (int i = 0; i < count; i++) {
    if (e[i].showFor && (now >= e[i].showFor + 60 || e[i].showFor > now + (NET_BEFORE_MAX + 2) * 60)) e[i].showFor = 0;
    if (e[i].showFor && (first < 0 || e[i].showFor < e[first].showFor)) first = i;
  }
  return first;
}

inline std::string netLeftText(int to) {
  return to <= 0 ? "now" : to == 1 ? "in 1 minute" : "in " + std::to_string(to) + " minutes";
}

// "Sunday net at 20:00 on TG 204, in 10 minutes", "Net at 20:00 on TG 204, now"
inline std::string netMessage(const NetEntry &e, int to) {
  char hhmm[8];
  quietText(e.minute, hhmm, sizeof(hhmm));
  std::string s = e.name[0] ? e.name : "Net";
  s += " at "; s += hhmm;
  if (e.where[0]) { s += " on "; s += e.where; }
  return s + ", " + netLeftText(to);
}

// "20:00 TG 204", and for a pager "Sunday net 20:00 TG 204"
inline std::string netWhen(const NetEntry &e) {
  char hhmm[8];
  quietText(e.minute, hhmm, sizeof(hhmm));
  return e.where[0] ? std::string(hhmm) + " " + e.where : hhmm;
}
inline std::string netPage(const NetEntry &e) { return std::string(e.name[0] ? e.name : "Net") + " " + netWhen(e); }
