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
 * watchlist_logic.h - Watch list: the list, its text form and the rules (no Arduino), tested on the host (test/)
 *
 * An entry is a callsign ("N0CALL"), a talkgroup ("TG 91") or a reflector ("REF001 C"), in every mode, with
 * the ways to tell about it. Text form (one NVS string): "N0CALL|3;TG 91|2".
 *
 * The rules: a call of a watched callsign, or of anybody on a watched talkgroup or reflector, is told once
 * and then not again for 30 minutes (per entry). Not for your own calls, and not for a call that had
 * already started when the entry was added.
 */
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>

static const int      WATCH_MAX = 20;
static const uint32_t WATCH_PAUSE = 30 * 60;       // s between two messages about the same entry
static const uint32_t WATCH_RECENT = 120;          // s: an older call is not told any more
static const uint32_t WATCH_NAME_WAIT = 8;         // s to wait for the callsign of a DMR ID
static const uint32_t WATCH_CLOCK_SET = 1600000000;   // an earlier time = no clock yet

enum WatchWay : uint8_t { WATCH_SCREEN = 1, WATCH_TELEGRAM = 2, WATCH_PAGER = 4, WATCH_DMR = 8, WATCH_WAYS = 15 };
static const uint8_t WATCH_DEFAULT = WATCH_SCREEN | WATCH_TELEGRAM;

enum WatchResult : uint8_t { WLR_ADDED, WLR_SAVED, WLR_BAD, WLR_OWN, WLR_FULL, WLR_UNKNOWN, WLR_NOT_SAVED };

struct WatchEntry {
  char     text[24];
  uint8_t  ways;                                   // WatchWay bits
  uint32_t addedAt, toldAt, heardAt;               // clock (s), 0 = never; not saved
  char     who[16], where[40];                     // the last call heard
};

struct WatchCall {                                 // one call of the call list (system_activity)
  char     callsign[16];                           // the DMR ID while the callsign is not known yet
  char     dest[40];                               // other modes than DMR: talkgroup / reflector as text
  uint32_t start;                                  // clock (s)
  uint32_t talkgroup;                              // DMR, 0 = see dest
  bool     groupCall, fromNetwork;
  uint8_t  mode;
};

inline char watchUp(char c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }
inline bool watchDigit(char c) { return c >= '0' && c <= '9'; }

inline bool watchDigits(const char *s) {
  if (!*s) return false;
  for (; *s; s++) if (!watchDigit(*s)) return false;
  return true;
}

// The number of a talkgroup entry ("TG 91"), 0 = a callsign or reflector
inline uint32_t watchTg(const char *text) {
  return !strncmp(text, "TG ", 3) && watchDigits(text + 3) ? (uint32_t)strtoul(text + 3, nullptr, 10) : 0;
}

// As typed -> as kept: capitals, single spaces, "91" / "tg91" -> "TG 91". false = cannot be watched
inline bool watchClean(const char *in, char *out, size_t size) {
  size_t n = 0;
  for (; *in; in++) {
    unsigned char c = (unsigned char)*in;
    if (c < 0x20 || c == 0x7F || c == ';' || c == '|') continue;
    if (c == ' ' && (!n || out[n - 1] == ' ')) continue;
    if (n + 1 >= size) return false;               // too long: half a name would watch something else
    out[n++] = watchUp((char)c);
  }
  while (n && out[n - 1] == ' ') n--;
  out[n] = 0;
  const char *num = out;
  if (!strncmp(num, "TG", 2)) { num += 2; if (*num == ' ') num++; }
  if (watchDigits(num)) {
    if (strlen(num) > 8) return false;
    unsigned long tg = strtoul(num, nullptr, 10);
    if (!tg || tg > 16777215UL) return false;
    snprintf(out, size, "TG %lu", tg);
    return true;
  }
  return n >= 3;
}

inline bool watchSame(const char *a, const char *b, size_t len) {
  for (size_t i = 0; i < len; i++) if (!a[i] || watchUp(a[i]) != watchUp(b[i])) return false;
  return true;
}

// "N0CALL" is also N0CALL-9, N0CALL/P, DL/N0CALL and "N0CALL  B"; "N0CALL-9" is only that one
inline bool watchIsCallsign(const char *text, const char *callsign) {
  size_t len = strlen(text);
  if (!len) return false;
  if (watchSame(callsign, text, len) && !callsign[len]) return true;
  for (const char *p = callsign; *p;) {
    size_t n = strcspn(p, "-/ .");
    if (n == len && watchSame(p, text, len)) return true;
    p += n;
    if (*p) p++;
  }
  return false;
}

// The callsign to watch from one that was heard, without what comes with it: "DL/N0CALL-7" -> "N0CALL".
// false = there is none (a DMR ID, a name). The same rule as the star on the main page (main.h)
inline bool watchBase(const char *heard, char *out, size_t size) {
  for (const char *p = heard; *p;) {
    size_t n = strcspn(p, "-/ ."), letters = 0, digits = 0;
    for (size_t i = 0; i < n; i++) {
      char c = watchUp(p[i]);
      if (watchDigit(c)) digits++;
      else if (c >= 'A' && c <= 'Z') letters++;
    }
    if (n >= 3 && n <= 8 && n < size && letters && digits && letters + digits == n) {
      for (size_t i = 0; i < n; i++) out[i] = watchUp(p[i]);
      out[n] = 0;
      return true;
    }
    p += n;
    if (*p) p++;
  }
  return false;
}

// The entry this callsign is on the list with, -1 = none
inline int watchFindCall(const WatchEntry *e, int count, const char *heard) {
  for (int i = 0; i < count; i++) if (!watchTg(e[i].text) && watchIsCallsign(e[i].text, heard)) return i;
  return -1;
}

// The last callers to choose from (menu of the TFT boards), newest first, each callsign once
struct WatchHeard {
  char     callsign[16], base[16];                 // as heard, and what to add
  char     where[24];                              // "TG 91"
  uint32_t start;                                  // clock (s)
  bool     on;                                     // on the list
};

// Fills h from the call list. sel = the chosen row; rows after the callers count on from hn. A chosen caller stays
// chosen and stays in h, whoever is heard meanwhile: a push never hits somebody else.
inline void watchHeardUpdate(WatchHeard *h, int &hn, int max, int &sel, const WatchCall *calls, int n,
                             const WatchEntry *e, int count, const char *own) {
  WatchHeard keep = {};
  int after = sel - hn, m = 0;
  if (after < 0) keep = h[sel];
  sel = -1;
  for (int i = 0; i < n && m < max; i++) {
    const WatchCall &c = calls[i];
    WatchHeard w = {};
    if (!c.fromNetwork || (own && *own && watchIsCallsign(own, c.callsign)) || !watchBase(c.callsign, w.base, sizeof(w.base))) continue;
    bool twice = false;
    for (int k = 0; k < m; k++) twice = twice || !strcmp(h[k].base, w.base);
    if (twice) continue;
    snprintf(w.callsign, sizeof(w.callsign), "%s", c.callsign);
    if (c.talkgroup) snprintf(w.where, sizeof(w.where), c.groupCall ? "TG %lu" : "private", (unsigned long)c.talkgroup);
    else snprintf(w.where, sizeof(w.where), "%.23s", c.dest);
    w.start = c.start;
    if (after < 0 && !strcmp(w.base, keep.base)) sel = m;
    h[m++] = w;
  }
  if (after < 0 && sel < 0) {
    sel = m < max ? m++ : max - 1;
    h[sel] = keep;
  }
  if (after >= 0) sel = m + after;
  for (int i = 0; i < m; i++) h[i].on = watchFindCall(e, count, h[i].callsign) >= 0;
  hn = m;
}

// "REF001 C" is that module, "REF001" every module of it
inline bool watchIsReflector(const char *text, const char *dest) {
  size_t len = strlen(text);
  if (!len || !watchSame(dest, text, len)) return false;
  return !dest[len] || (dest[len] == ' ' && dest[len + 1] && !dest[len + 2]);
}

// "TG 10200", "P25 TG 10200"
inline bool watchHasTg(const char *dest, uint32_t tg) {
  for (const char *p = dest; (p = strstr(p, "TG ")); p += 3) {
    if (p != dest && p[-1] != ' ') continue;
    if (watchDigit(p[3]) && strtoul(p + 3, nullptr, 10) == tg) return true;
  }
  return false;
}

inline bool watchMatches(const char *text, const WatchCall &c) {
  uint32_t tg = watchTg(text);
  if (tg) return (c.groupCall && c.talkgroup == tg) || watchHasTg(c.dest, tg);
  return watchIsCallsign(text, c.callsign) || watchIsReflector(text, c.dest);
}

inline int watchFind(const WatchEntry *e, int count, const char *text) {
  for (int i = 0; i < count; i++) if (!strcmp(e[i].text, text)) return i;
  return -1;
}

// Add, or change the ways of an existing one. own = the callsign of the hotspot
inline WatchResult watchAdd(WatchEntry *e, int &count, const char *typed, uint8_t ways, uint32_t now, const char *own) {
  WatchEntry n = {};
  if (!watchClean(typed, n.text, sizeof(n.text))) return WLR_BAD;
  if (own && *own && watchIsCallsign(own, n.text)) return WLR_OWN;
  n.ways = ways & WATCH_WAYS;
  n.addedAt = now;
  int i = watchFind(e, count, n.text);
  if (i >= 0) { e[i].ways = n.ways; return WLR_SAVED; }
  if (count >= WATCH_MAX) return WLR_FULL;
  e[count++] = n;
  return WLR_ADDED;
}

inline bool watchRemove(WatchEntry *e, int &count, const char *text) {
  int i = watchFind(e, count, text);
  if (i < 0) return false;
  for (; i < count - 1; i++) e[i] = e[i + 1];
  count--;
  return true;
}

// Bad entries are skipped (the text can come from an edited configuration file)
inline int watchParse(const char *s, WatchEntry *out) {
  int count = 0;
  while (s && *s) {
    const char *end = strchr(s, ';');
    if (!end) end = s + strlen(s);
    std::string item(s, end - s);
    s = *end ? end + 1 : end;
    size_t a = item.find('|');
    int ways = a == std::string::npos ? WATCH_DEFAULT : atoi(item.c_str() + a + 1);
    watchAdd(out, count, item.substr(0, a).c_str(), (uint8_t)ways, 0, nullptr);
  }
  return count;
}

inline std::string watchFormat(const WatchEntry *e, int count) {
  std::string s;
  for (int i = 0; i < count; i++) {
    if (i) s += ';';
    s += e[i].text; s += '|'; s += std::to_string(e[i].ways);
  }
  return s;
}

// A call of the list, looked at again and again while it is recent: keeps "last heard" and returns the ways
// to tell about it now (0 = nothing to do). One message per call, also when two entries match it.
// quiet: only "last heard", the entry can be told right after the quiet hours
inline uint8_t watchCheck(WatchEntry *e, int count, const WatchCall &c, uint32_t now, const char *own, bool quiet = false) {
  if (!c.fromNetwork || !c.callsign[0]) return 0;
  if (own && *own && watchIsCallsign(own, c.callsign)) return 0;
  bool recent = c.start <= now + 2 && now <= c.start + WATCH_RECENT;
  bool wait = watchDigits(c.callsign) && now < c.start + WATCH_NAME_WAIT;
  uint8_t ways = 0;
  for (int i = 0; i < count; i++) {
    WatchEntry &w = e[i];
    if (!watchMatches(w.text, c)) continue;
    if (c.start >= WATCH_CLOCK_SET && c.start >= w.heardAt) {
      w.heardAt = c.start;
      snprintf(w.who, sizeof(w.who), "%s", c.callsign);
      if (c.talkgroup) snprintf(w.where, sizeof(w.where), c.groupCall ? "TG %lu" : "private call", (unsigned long)c.talkgroup);
      else snprintf(w.where, sizeof(w.where), "%s", c.dest);
    }
    if (!recent || wait || quiet) continue;
    if (w.toldAt > now + 60) w.toldAt = 0;         // the clock was put back
    if (w.addedAt > now + 60) w.addedAt = 0;
    if (c.start <= w.addedAt || (w.toldAt && c.start < w.toldAt + WATCH_PAUSE)) continue;
    w.toldAt = c.start;
    ways |= w.ways;
  }
  return ways;
}

// The stars on the call screen, for the entries with the screen way: at the callsign and / or at the
// talkgroup or reflector. During every call of them, also within the 30 minutes
enum WatchStar : uint8_t { WATCH_STAR_CALL = 1, WATCH_STAR_DEST = 2 };
inline uint8_t watchStars(const WatchEntry *e, int count, const WatchCall &c, const char *own) {
  if (!c.fromNetwork || !c.callsign[0] || (own && *own && watchIsCallsign(own, c.callsign))) return 0;
  uint8_t stars = 0;
  for (int i = 0; i < count; i++) {
    if (!(e[i].ways & WATCH_SCREEN) || !watchMatches(e[i].text, c)) continue;
    stars |= !watchTg(e[i].text) && watchIsCallsign(e[i].text, c.callsign) ? WATCH_STAR_CALL : WATCH_STAR_DEST;
  }
  return stars;
}

// "N0CALL is on TG 91", "N0CALL is on REF001 C (D-Star)"; modeName "" = DMR
inline std::string watchMessage(const WatchCall &c, const char *modeName) {
  std::string s = watchDigits(c.callsign) ? "DMR ID " : "", mode = *modeName ? std::string(" (") + modeName + ")" : "";
  s += c.callsign;
  while (s.size() && s.back() == ' ') s.pop_back();
  if (c.talkgroup && !c.groupCall) return s + " makes a private call to " + std::to_string(c.talkgroup);
  if (c.talkgroup) return s + " is on TG " + std::to_string(c.talkgroup) + mode;
  if (!c.dest[0] || !strcmp(c.dest, "-") || !strcmp(c.dest, "not linked")) return s + " is on the air" + mode;
  return s + " is on " + c.dest + mode;
}

// For the log: " (to Telegram, pager and DMR radio)", the ways that worked; "" = none
inline std::string watchSentTo(bool telegram, bool pager, bool dmr) {
  std::string s;
  int left = telegram + pager + dmr;
  auto add = [&](bool yes, const char *name) {
    if (!yes) return;
    s += s.empty() ? "" : left == 1 ? " and " : ", ";
    s += name;
    left--;
  };
  add(telegram, "Telegram");
  add(pager, "pager");
  add(dmr, "DMR radio");
  return s.empty() ? s : " (to " + s + ")";
}

// The same for a pager, short: "N0CALL TG 91", "N0CALL REF001 C"; the time is added by the caller
inline std::string watchPage(const WatchCall &c, const char *modeName) {
  std::string s = watchDigits(c.callsign) ? "ID " : "";
  s += c.callsign;
  while (s.size() && s.back() == ' ') s.pop_back();
  if (c.talkgroup) return s + (c.groupCall ? " TG " + std::to_string(c.talkgroup) : " private call");
  if (!c.dest[0] || !strcmp(c.dest, "-") || !strcmp(c.dest, "not linked")) return *modeName ? s + " " + modeName : s;
  return s + " " + c.dest;
}
