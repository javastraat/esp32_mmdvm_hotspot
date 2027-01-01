/*
 * ESP32 MMDVM Hotspot
 * Copyright (c) 2025-2026 PD2EMC and PD8JO
 *
 * Amateur Radio Non-Commercial License: free for licensed radio amateurs,
 * no commercial use without the written consent of the authors.
 * See LICENSE in the project root:
 * https://github.com/javastraat/esp32_mmdvm_hotspot
 */

// Host tests of the net reminder (src/system/nets_logic.h). Build and run from the repo root:
//   c++ -std=c++17 -I. -o test_nets test/test_nets.cpp && ./test_nets
#include <cstdio>
#include <string>
#include "src/system/nets_logic.h"

static int failures = 0, checks = 0;
#define CHECK(cond) do { checks++; if (!(cond)) { failures++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

static const uint32_t MONDAY = 1798416000;         // 2026-12-28 00:00, a Monday (the tests use UTC as local time)
static NetEntry net(int day, const char *time, int before = 10, const char *where = "TG 204", const char *name = "", int ways = 3) {
  NetEntry e = {};
  CHECK(netMake(day, time, before, ways, where, name, e) == NET_ADDED);
  return e;
}
static NetResult make(int day, const char *time, int before, const char *where, const char *name) { NetEntry e; return netMake(day, time, before, 3, where, name, e); }
static std::string clean(const std::string &s, size_t size = 40) { std::string b(size, 'x'); netCleanName(s.c_str(), &b[0], size); return b.c_str(); }
static std::string again(const char *s) { NetEntry e[NETS_MAX]; int n = netParse(s, e, 1); return netFormat(e, n); }
static bool due(NetEntry &e, uint32_t now, int &to) { uint32_t s = now - MONDAY; return netDue(e, now, (int)(s / 86400 + 1) % 7, (int)(s % 86400 / 60), to); }

// Runs from..to in steps, returns how many reminders came; first / left = the time and the minutes of the first one
static int run(NetEntry &e, uint32_t from, uint32_t until, uint32_t step, uint32_t *first = nullptr, int *left = nullptr) {
  int n = 0, to;
  for (uint32_t t = from; t < until; t += step) if (due(e, t, to) && !n++) { if (first) *first = t; if (left) *left = to; }
  return n;
}

int main() {
  // The form
  CHECK(make(-1, "20:00", 10, "91", "") == NET_BAD_DAY && make(8, "20:00", 10, "91", "") == NET_BAD_DAY);
  CHECK(make(1, "24:00", 10, "91", "") == NET_BAD_TIME && make(1, "", 10, "91", "") == NET_BAD_TIME);
  CHECK(make(1, "20:00", 61, "91", "") == NET_BAD_BEFORE && make(1, "20:00", -1, "91", "") == NET_BAD_BEFORE);
  CHECK(make(1, "20:00", 10, "x", "") == NET_BAD_WHERE && make(1, "20:00", 10, "99999999", "") == NET_BAD_WHERE);
  CHECK(make(1, "20:00", 10, "  ", " ;| ") == NET_EMPTY && make(1, "20:00", 10, "", "Club") == NET_ADDED);
  NetEntry a = net(7, "8:05", 10, "tg204", "  My|club;  net ", 255);
  CHECK(!strcmp(a.where, "TG 204") && !strcmp(a.name, "My club net") && a.minute == 485 && a.ways == WATCH_WAYS);
  CHECK(clean("abcdef", 4) == "abc" && clean("abé", 4) == "ab" && clean("aéé", 4) == "aé" && clean("ab€", 5) == "ab" && clean("ab€", 6) == "ab€" && clean("ab cd", 4) == "ab");

  // Every minute of the week, for every day
  for (int day = 0; day <= 7; day++) {
    NetEntry e = net(day, "20:00");
    for (int m = 0; m < NET_WEEK; m++) {
      int to = netMinutesTo(e, (m / NET_DAY + 1) % 7, m % NET_DAY), at = m + to;
      CHECK(to >= 0 && to < (day ? NET_WEEK : NET_DAY) && at % NET_DAY == 1200 && (!day || at / NET_DAY % 7 == day - 1));
    }
  }

  // One reminder a week, 10 minutes before; every day: 7
  for (uint32_t step : {1u, 5u, 7u, 59u}) {
    uint32_t first = 0; int left = 0;
    NetEntry e = net(7, "20:00");
    CHECK(run(e, MONDAY, MONDAY + 7 * 86400, step, &first, &left) == 1 && left == 10);
    CHECK(first >= MONDAY + 6 * 86400 + 19 * 3600 + 50 * 60 && first < MONDAY + 6 * 86400 + 19 * 3600 + 50 * 60 + step);
    for (const char *time : {"20:00", "00:00", "00:05", "23:59", "07:00"})
      for (int before : {0, 1, 5, 10, 60}) {
        NetEntry d = net(0, time, before), w = net(1, time, before);
        CHECK(run(d, MONDAY + 43200, MONDAY + 43200 + 14 * 86400, step) == 14);
        CHECK(run(w, MONDAY + 43200, MONDAY + 43200 + 14 * 86400, step) == 2);
      }
  }

  // Started or added while it is nearly time: still told; after the start: not
  NetEntry e = net(1, "20:00");
  int to = -1;
  uint32_t eight = MONDAY + 20 * 3600;
  CHECK(!due(e, eight - 601, to) && due(e, eight - 200, to) && to == 4 && !due(e, eight - 199, to) && !due(e, eight, to) && !due(e, eight + 59, to) && !due(e, eight + 60, to));
  NetEntry late = net(1, "20:00");
  CHECK(!due(late, eight + 60, to) && due(late, eight + 59, to) && to == 0);
  NetEntry back = net(1, "20:00");
  back.toldUntil = eight + 86400 * 30;             // the clock was a month ahead
  CHECK(due(back, eight - 60, to) && to == 1);
  NetEntry noClock = net(0, "00:00");
  CHECK(!netDue(noClock, 5, 4, 0, to));

  // The list
  NetEntry l[NETS_MAX]; int n = 0;
  CHECK(netPut(l, n, 0, net(7, "20:00"), 5) == NET_ADDED && n == 1 && l[0].id == 5);
  CHECK(netPut(l, n, 0, net(7, "20:00", 30), 6) == NET_TWICE && netPut(l, n, 9, net(1, "20:00"), 6) == NET_UNKNOWN && n == 1);
  l[0].toldUntil = 77;
  CHECK(netPut(l, n, 5, net(7, "20:00", 10, "TG 91", "x", 0), 6) == NET_SAVED && l[0].toldUntil == 77 && l[0].id == 5 && l[0].ways == 0);
  CHECK(netPut(l, n, 5, net(7, "20:01", 10, "TG 91", "x"), 6) == NET_SAVED && l[0].toldUntil == 0 && n == 1);
  for (int i = 1; i < NETS_MAX; i++) CHECK(netPut(l, n, 0, net(i % 8, "10:00", 10, "TG 91", std::to_string(i).c_str()), 5 + i) == NET_ADDED);
  CHECK(netPut(l, n, 0, net(3, "11:00"), 50) == NET_FULL && n == NETS_MAX);
  CHECK(!netRemove(l, n, 0) && !netRemove(l, n, 99) && netRemove(l, n, 6) && n == NETS_MAX - 1 && l[1].id == 7 && netFind(l, n, 6) < 0);

  // The text form
  const char *two = "7|20:00|10|3|TG 204|Sunday net;0|19:30|0|2|REF001 C|";
  CHECK(again(two) == two && again("") == "" && again("1|7:00|5|4||Só\u0142") == "1|07:00|5|4||Só\u0142");
  for (const char *bad : {"x", ";;", "7|20:00|10|3|TG 204", "8|20:00|10|3|TG 204|", "|20:00|10|3|TG 204|", "7|25:00|10|3|TG 204|", "7|20:00|99|3|TG 204|",
                          "7|20:00||3|TG 204|", "7|20:00|10|3||", "7|20:00|10|9999|TG 204|", "-1|20:00|10|3|TG 204|"}) CHECK(again(bad) == "");
  CHECK(again("bad;7|20:00|10|3|TG 204|a|b;7|20:00|10|3|TG 204|a b") == "7|20:00|10|3|TG 204|a b");
  std::string many;
  for (int i = 0; i < 15; i++) many += "1|10:00|10|3|TG " + std::to_string(i + 1) + "|;";
  NetEntry m[NETS_MAX];
  CHECK(netParse(many.c_str(), m, 1) == NETS_MAX && m[9].id == 10 && netParse(nullptr, m, 1) == 0);

  // The list on the small screen: first the net that starts first
  NetEntry o[4] = {net(7, "12:00"), net(3, "17:00", 0, "91"), net(0, "13:00"), net(5, "14:00", 10, "", "Club")};
  netSort(o, 4, 5, 13 * 60 + 53);                  // Friday 13:53
  CHECK(!strcmp(o[0].name, "Club") && o[1].day == 0 && o[2].day == 7 && o[3].day == 3);
  CHECK(netSoonText(0) == "now" && netSoonText(7) == "7m" && netSoonText(60) == "1h" && netSoonText(185) == "3h 5m" && netSoonText(1439) == "23h 59m");
  CHECK(netSoonText(1440) == "1d" && netSoonText(netMinutesTo(o[2], 5, 13 * 60 + 53)) == "1d 22h" && netSoonText(1441) == "1d");
  CHECK(netLine(o[2]) == "Sun 12:00 TG 204, 10 min before" && netLine(o[3]) == "Wed 17:00 TG 91, at the start" &&
        netLine(o[0]) == "Fri 14:00, 10 min before" && netLine(o[1]) == "Daily 13:00 TG 204, 10 min before");

  CHECK(netBeforeTurn(10, 1) == 15 && netBeforeTurn(10, -1) == 5 && netBeforeTurn(60, 1) == 0 && netBeforeTurn(0, -1) == 60 && netBeforeTurn(20, 1) == 30 && netBeforeTurn(20, -1) == 15);
  CHECK(!strcmp(netDayName(0), "Every day") && !strcmp(netDayName(7), "Sunday"));

  // The message
  CHECK(netMessage(net(7, "20:00"), 10) == "Net at 20:00 on TG 204, in 10 minutes");
  CHECK(netMessage(net(7, "20:00", 10, "", "Club net"), 1) == "Club net at 20:00, in 1 minute");
  CHECK(netMessage(net(7, "9:00", 10, "ref001 c", "Club net"), 0) == "Club net at 09:00 on REF001 C, now");

  CHECK(netPage(net(7, "20:00", 10, "204", "Sunday net")) == "Sunday net 20:00 TG 204" && netPage(net(7, "9:00", 10, "", "Club")) == "Club 09:00" && netPage(net(0, "9:00")) == "Net 09:00 TG 204");

  // The screen: the minutes left are the same as in the message, and the first net comes first
  for (uint32_t s = 0; s < 60; s++) {
    uint32_t at = eight - 600 + s;
    CHECK(netStart(at, 10) == eight && netLeft(eight, at) == 10 && netLeft(eight, eight - 60 + s) == 1 && netLeft(eight, eight + s) == 0);
  }
  NetEntry w[3] = {net(1, "20:05"), net(1, "20:00"), net(1, "20:00", 10, "91")};
  CHECK(netToShow(w, 3, eight - 60) == -1);
  w[0].showFor = eight + 300; w[1].showFor = w[2].showFor = eight;
  CHECK(netToShow(w, 3, eight - 60) == 1 && netToShow(w, 3, eight + 59) == 1);
  w[1].showFor = 0;
  CHECK(netToShow(w, 3, eight - 60) == 2 && netToShow(w, 3, eight + 60) == 0 && !w[2].showFor && netToShow(w, 3, eight + 360) == -1 && !w[0].showFor);
  w[0].showFor = eight + 86400;                    // the clock was put back
  CHECK(netToShow(w, 3, eight) == -1);

  printf("%d checks, %d failures\n", checks, failures);
  return failures != 0;
}
