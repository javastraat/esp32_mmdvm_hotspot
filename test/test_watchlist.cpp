/*
 * ESP32 MMDVM Hotspot
 * Copyright (c) 2025-2026 PD2EMC and PD8JO
 *
 * Amateur Radio Non-Commercial License: free for licensed radio amateurs,
 * no commercial use without the written consent of the authors.
 * See LICENSE in the project root:
 * https://github.com/javastraat/esp32_mmdvm_hotspot
 */

 // Host tests of the watch list (src/system/watchlist_logic.h). Build and run from the repo root:
//   c++ -std=c++17 -I. -o test_watchlist test/test_watchlist.cpp && ./test_watchlist
#include <cstdio>
#include "src/system/watchlist_logic.h"

static int failures = 0, checks = 0;
#define CHECK(cond) do { checks++; if (!(cond)) { failures++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

static const uint32_t T = 1800000000;              // a clock that is set
static const char *OWN = "PD2EMC";

static WatchCall dmr(const char *cs, uint32_t tg, uint32_t start, bool group = true, bool net = true) {
  WatchCall c = {};
  snprintf(c.callsign, sizeof(c.callsign), "%s", cs);
  c.talkgroup = tg; c.start = start; c.groupCall = group; c.fromNetwork = net; c.mode = 2;
  return c;
}
static WatchCall other(const char *cs, const char *dest, uint32_t start) {
  WatchCall c = dmr(cs, 0, start);
  snprintf(c.dest, sizeof(c.dest), "%s", dest);
  return c;
}
static std::string clean(const char *s) { char b[24]; return watchClean(s, b, sizeof(b)) ? b : "(bad)"; }

int main() {
  // As typed -> as kept
  CHECK(clean(" pu2tqf ") == "PU2TQF" && clean("pd2emc-99") == "PD2EMC-99" && clean("ref001  c") == "REF001 C");
  CHECK(clean("91") == "TG 91" && clean("tg91") == "TG 91" && clean("Tg 0204") == "TG 204" && clean("16777215") == "TG 16777215");
  for (const char *bad : {"", "  ", "0", "TG 0", "16777216", "999999999999", "AB", ";|", "A NAME THAT IS MUCH TOO LONG"}) CHECK(clean(bad) == "(bad)");
  CHECK(clean("PU2|TQF;\n") == "PU2TQF" && clean("TGIF") == "TGIF" && clean("ABCDEFGHIJKLMNOPQRSTUVW").size() == 23);

  // Callsigns
  for (const char *cs : {"PU2TQF", "pu2tqf", "PU2TQF-99", "PU2TQF/P", "DL/PU2TQF", "DL/PU2TQF/M", "PU2TQF  B", "PU2TQF-ESP"}) CHECK(watchMatches("PU2TQF", dmr(cs, 1, T)));
  for (const char *cs : {"PU2TQ", "PU2TQFA", "APU2TQF", "", "2041234"}) CHECK(!watchMatches("PU2TQF", dmr(cs, 1, T)));
  CHECK(watchMatches("PU2TQF-99", dmr("PU2TQF-99", 1, T)) && !watchMatches("PU2TQF-99", dmr("PU2TQF", 1, T)) && !watchMatches("PU2TQF-99", dmr("PU2TQF-9", 1, T)));

  // Talkgroups, in every mode
  CHECK(watchMatches("TG 91", dmr("PD8JO", 91, T)) && !watchMatches("TG 91", dmr("PD8JO", 913, T)) && !watchMatches("TG 913", dmr("PD8JO", 91, T)));
  CHECK(!watchMatches("TG 91", dmr("PD8JO", 91, T, false)));                 // private call to ID 91
  CHECK(watchMatches("TG 10200", other("PD8JO", "TG 10200", T)) && watchMatches("TG 10200", other("PD8JO", "P25 TG 10200", T)) && watchMatches("TG 10200", other("PD8JO", "NXDN TG 10200", T)));
  CHECK(!watchMatches("TG 1020", other("PD8JO", "TG 10200", T)) && !watchMatches("TG 20", other("PD8JO", "ATG 20", T)) && !watchMatches("TG 20", other("PD8JO", "TG ", T)));

  // Reflectors
  CHECK(watchMatches("REF001 C", other("PD8JO", "REF001 C", T)) && watchMatches("REF001", other("PD8JO", "REF001 C", T)) && !watchMatches("REF001 A", other("PD8JO", "REF001 C", T)));
  CHECK(watchMatches("M17-NLD", other("PD8JO", "M17-NLD A", T)) && watchMatches("NL CENTRAL", other("PD8JO", "NL Central", T)) && !watchMatches("NL CEN", other("PD8JO", "NL Central", T)));
  CHECK(!watchMatches("AMERICA", other("PD8JO", "America Link", T)));

  // The list and its text
  WatchEntry e[WATCH_MAX], g[WATCH_MAX];
  int n = 0;
  CHECK(watchAdd(e, n, "pu2tqf", 3, T, OWN) == WLR_ADDED && watchAdd(e, n, "91", 2, T, OWN) == WLR_ADDED && n == 2);
  CHECK(watchAdd(e, n, "PU2TQF", 255, T, OWN) == WLR_SAVED && n == 2 && e[0].ways == 15);
  CHECK(watchSentTo(0, 0, 0) == "" && watchSentTo(0, 0, 1) == " (to DMR radio)" && watchSentTo(1, 1, 0) == " (to Telegram and pager)" &&
        watchSentTo(1, 1, 1) == " (to Telegram, pager and DMR radio)");
  CHECK(watchAdd(e, n, "x", 2, T, OWN) == WLR_BAD && watchAdd(e, n, "pd2emc", 2, T, OWN) == WLR_OWN && watchAdd(e, n, "PD2EMC-99", 2, T, OWN) == WLR_OWN && n == 2);
  std::string s = watchFormat(e, n);
  CHECK(s == "PU2TQF|15;TG 91|2" && watchParse(s.c_str(), g) == 2 && watchFormat(g, 2) == s);
  CHECK(watchParse("", g) == 0 && watchParse(nullptr, g) == 0);
  CHECK(watchParse(";;x|1;PD8JO;|3;PD8JO|0;TG abc|2;TG 0|1;", g) == 2 && watchFormat(g, 2) == "PD8JO|0;TG ABC|2");   // damaged text
  CHECK(watchRemove(e, n, "PU2TQF") && !watchRemove(e, n, "PU2TQF") && n == 1 && !strcmp(e[0].text, "TG 91"));
  n = 0;
  for (int i = 0; i < WATCH_MAX; i++) CHECK(watchAdd(e, n, std::to_string(100 + i).c_str(), 2, T, OWN) == WLR_ADDED);
  CHECK(watchAdd(e, n, "999", 2, T, OWN) == WLR_FULL && watchAdd(e, n, "100", 0, T, OWN) == WLR_SAVED && e[0].ways == 0);
  std::string big;
  for (int i = 0; i < 40; i++) big += "TG " + std::to_string(200 + i) + "|2;";
  CHECK(watchParse(big.c_str(), g) == WATCH_MAX);

  // When to tell
  n = 0;
  watchAdd(e, n, "PU2TQF", WATCH_TELEGRAM, T, OWN);
  CHECK(watchCheck(e, n, dmr("PU2TQF", 91, T - 10), T + 1, OWN) == 0);        // was already talking when added
  CHECK(e[0].heardAt == T - 10 && !strcmp(e[0].who, "PU2TQF") && !strcmp(e[0].where, "TG 91"));   // but heard
  WatchCall c1 = dmr("PU2TQF-1", 204, T + 100);
  CHECK(watchCheck(e, n, c1, T + 100, OWN) == WATCH_TELEGRAM);
  for (uint32_t s2 = 101; s2 < 260; s2++) CHECK(watchCheck(e, n, c1, T + s2, OWN) == 0);   // the same call, seen again
  CHECK(!strcmp(e[0].who, "PU2TQF-1") && !strcmp(e[0].where, "TG 204"));
  // A call after 29:30 is not told, also not when the 30 minutes pass while it is still in the list
  WatchCall c2 = dmr("PU2TQF", 91, T + 100 + 1770);
  for (uint32_t d = 0; d < 125; d++) CHECK(watchCheck(e, n, c2, c2.start + d, OWN) == 0);
  CHECK(watchCheck(e, n, dmr("PU2TQF", 91, T + 1900), T + 1900, OWN) == WATCH_TELEGRAM);   // 30:00
  CHECK(watchCheck(e, n, dmr("PU2TQF", 91, T + 9000), T + 9121, OWN) == 0 && e[0].heardAt == T + 9000);   // too old to tell
  CHECK(watchCheck(e, n, dmr("PD8JO", 91, T + 9200), T + 9200, OWN) == 0);
  CHECK(watchCheck(e, n, dmr("PU2TQF", 91, T + 8000), T + 9200, OWN) == 0 && e[0].heardAt == T + 9000);   // older ones do not count

  // Your own calls: from the radio, and your callsign from the network
  n = 0;
  watchAdd(e, n, "91", WATCH_TELEGRAM, T, OWN);
  CHECK(watchCheck(e, n, dmr("PD8JO", 91, T + 5, true, false), T + 5, OWN) == 0 && watchCheck(e, n, dmr("PD2EMC-2", 91, T + 5), T + 5, OWN) == 0 && e[0].heardAt == 0);
  // The callsign of a DMR ID can come later: wait for it, but not for ever
  CHECK(watchCheck(e, n, dmr("2041234", 91, T + 10), T + 11, OWN) == 0);
  CHECK(watchCheck(e, n, dmr("PD8JO", 91, T + 10), T + 12, OWN) == WATCH_TELEGRAM && !strcmp(e[0].who, "PD8JO"));
  CHECK(watchCheck(e, n, dmr("2041234", 91, T + 4000), T + 4007, OWN) == 0 && watchCheck(e, n, dmr("2041234", 91, T + 4000), T + 4008, OWN) == WATCH_TELEGRAM);

  // Two entries for one call: one message with the ways of both
  n = 0;
  watchAdd(e, n, "91", WATCH_SCREEN, T, OWN); watchAdd(e, n, "PU2TQF", WATCH_PAGER, T, OWN);
  CHECK(watchCheck(e, n, dmr("PU2TQF", 91, T + 5), T + 5, OWN) == (WATCH_SCREEN | WATCH_PAGER) && watchCheck(e, n, dmr("PU2TQF", 91, T + 5), T + 6, OWN) == 0);
  CHECK(watchCheck(e, n, dmr("PU2TQF", 204, T + 60), T + 60, OWN) == 0);

  // The clock: not set yet after the start, then set; and put back
  n = watchParse("PU2TQF|2", e);
  CHECK(watchCheck(e, n, dmr("PU2TQF", 91, 40), 41, OWN) == WATCH_TELEGRAM && e[0].heardAt == 0);
  CHECK(watchCheck(e, n, dmr("PU2TQF", 91, 40), T, OWN) == 0);
  CHECK(watchCheck(e, n, dmr("PU2TQF", 91, T + 50), T + 50, OWN) == WATCH_TELEGRAM);
  CHECK(watchCheck(e, n, dmr("PU2TQF", 91, T - 90000), T - 90000, OWN) == WATCH_TELEGRAM);

  // Quiet hours: heard, not told; the next call after them is
  n = watchParse("PU2TQF|2", e);
  CHECK(watchCheck(e, n, dmr("PU2TQF", 91, T + 5), T + 5, OWN, true) == 0 && e[0].heardAt == T + 5 && e[0].toldAt == 0);
  CHECK(watchCheck(e, n, dmr("PU2TQF", 91, T + 300), T + 300, OWN, false) == WATCH_TELEGRAM);

  // The stars on the call screen
  n = watchParse("PU2TQF|3;TG 91|1;TG 204|2;REF001|7", e);
  CHECK(watchStars(e, n, dmr("PU2TQF-1", 5, T), OWN) == WATCH_STAR_CALL && watchStars(e, n, dmr("PD8JO", 91, T), OWN) == WATCH_STAR_DEST);
  CHECK(watchStars(e, n, dmr("PU2TQF", 91, T), OWN) == (WATCH_STAR_CALL | WATCH_STAR_DEST) && watchStars(e, n, other("PD8JO", "REF001 C", T), OWN) == WATCH_STAR_DEST);
  CHECK(watchStars(e, n, dmr("PD8JO", 204, T), OWN) == 0);                   // Telegram only
  CHECK(watchStars(e, n, dmr("PD2EMC", 91, T), OWN) == 0 && watchStars(e, n, dmr("PU2TQF", 91, T, true, false), OWN) == 0 && watchStars(e, 0, dmr("PU2TQF", 91, T), OWN) == 0);

  // The message
  CHECK(watchMessage(dmr("PU2TQF", 91, T), "") == "PU2TQF is on TG 91");
  CHECK(watchMessage(dmr("2041234", 91, T), "") == "DMR ID 2041234 is on TG 91");
  CHECK(watchMessage(dmr("PU2TQF", 2043044, T, false), "") == "PU2TQF makes a private call to 2043044");
  CHECK(watchMessage(other("PD8JO  ", "REF001 C", T), "D-Star") == "PD8JO is on REF001 C (D-Star)");
  CHECK(watchMessage(other("PD8JO", "TG 10200", T), "P25") == "PD8JO is on TG 10200 (P25)");
  CHECK(watchMessage(other("PD8JO", "not linked", T), "D-Star") == "PD8JO is on the air (D-Star)");

  CHECK(watchPage(dmr("PU2TQF", 91, T), "") == "PU2TQF TG 91" && watchPage(dmr("2041234", 91, T), "") == "ID 2041234 TG 91" && watchPage(dmr("PU2TQF", 2043044, T, false), "") == "PU2TQF private call");
  CHECK(watchPage(other("PD8JO  ", "REF001 C", T), "D-STAR") == "PD8JO REF001 C" && watchPage(other("PD8JO", "P25 TG 10200", T), "P25") == "PD8JO P25 TG 10200");
  CHECK(watchPage(other("PD8JO", "not linked", T), "D-STAR") == "PD8JO D-STAR" && watchPage(other("PD8JO", "", T), "") == "PD8JO");

  // The caller for the menu: the callsign without the rest, and what it is on the list with
  char base[24];
  struct { const char *heard, *base; } BASE[] = {{"N0CALL", "N0CALL"}, {"n0call-7", "N0CALL"}, {"DL/N0CALL/P", "N0CALL"}, {"N0CALL  B", "N0CALL"},
                                                 {"2041234", ""}, {"", ""}, {"PARROT", ""}, {"N0", ""}, {"N0CALL123", ""}, {"N0CÄLL", ""}};
  for (auto &b : BASE) CHECK(watchBase(b.heard, base, sizeof(base)) ? !strcmp(base, b.base) : !b.base[0]);
  CHECK(!watchBase("N0CALL", base, 6) && watchBase("N0CALL", base, 7));
  WatchEntry menu[WATCH_MAX] = {};
  int menuCount = watchParse("TG 91|3;REF001 C|3;N0CALL-7|3;N1CALL|3", menu);
  CHECK(menuCount == 4 && watchFindCall(menu, 4, "N0CALL-7") == 2 && watchFindCall(menu, 4, "N0CALL") == -1 && watchFindCall(menu, 4, "n1call-3") == 3);
  CHECK(watchFindCall(menu, 4, "N2CALL") == -1 && watchFindCall(menu, 0, "N1CALL") == -1 && watchFindCall(menu, 4, "91") == -1);

  // The last callers in the menu
  WatchCall heard[15] = {};
  auto put = [&](const char *who, uint32_t tg, bool net = true) {      // a new call, on top
    for (int i = 14; i > 0; i--) heard[i] = heard[i - 1];
    heard[0] = WatchCall{};
    snprintf(heard[0].callsign, sizeof(heard[0].callsign), "%s", who);
    heard[0].talkgroup = tg; heard[0].groupCall = heard[0].fromNetwork = true; heard[0].fromNetwork = net; heard[0].start = 1000 + tg;
  };
  WatchHeard h[4] = {}; int hn = 0, sel = 0;
  auto update = [&] { watchHeardUpdate(h, hn, 4, sel, heard, 15, menu, menuCount, "N9OWN"); };
  update();
  CHECK(hn == 0 && sel == 0);
  put("N1CALL", 91); put("N9OWN-1", 91); put("2041234", 91); put("N1CALL", 91, false); put("N2CALL-5", 204); put("N2CALL", 91);
  update();                                        // the chosen row "My list" stays "My list"
  CHECK(hn == 2 && sel == 2 && !strcmp(h[0].base, "N2CALL") && !h[0].on && !strcmp(h[1].base, "N1CALL") && h[1].on && !strcmp(h[1].where, "TG 91"));
  sel = 1;                                         // N1CALL stays chosen while others are heard
  for (const char *who : {"N3CALL", "N4CALL"}) put(who, 91), update();
  CHECK(hn == 4 && sel == 3 && !strcmp(h[3].base, "N1CALL"));
  for (const char *who : {"N5CALL", "N6CALL", "N7CALL"}) { put(who, 91); update(); CHECK(hn == 4 && sel == 3 && !strcmp(h[3].base, "N1CALL") && h[3].on); }
  put("N1CALL/P", 0); snprintf(heard[0].dest, sizeof(heard[0].dest), "REF001 C");
  update();
  CHECK(sel == 0 && hn == 4 && !strcmp(h[0].callsign, "N1CALL/P") && !strcmp(h[0].where, "REF001 C") && !strcmp(h[3].base, "N5CALL"));
  sel = hn + 2; put("N8CALL", 91); update();
  CHECK(sel == hn + 2);

  printf("%d checks, %d failures\n", checks, failures);
  return failures != 0;
}
