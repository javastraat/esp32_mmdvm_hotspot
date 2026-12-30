/*
 * ESP32 MMDVM Hotspot
 * Copyright (c) 2025-2026 PD2EMC and PD8JO
 *
 * Amateur Radio Non-Commercial License: free for licensed radio amateurs,
 * no commercial use without the written consent of the authors.
 * See LICENSE in the project root:
 * https://github.com/javastraat/esp32_mmdvm_hotspot
 */

// Host tests of src/mmdvm/pocsag_queue.h
//   clang++ -std=c++17 -I. test/test_pocsag_queue.cpp -o /tmp/test_pocsag_queue && /tmp/test_pocsag_queue
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "src/mmdvm/pocsag_queue.h"

static int failures = 0, checks = 0;
#define CHECK(cond) do { checks++; if (!(cond)) { failures++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

static uint32_t nextId = 1;
static uint32_t dropped;
static bool put(PocsagPageQueue &q, uint32_t ric, bool own) {
  PocsagQueueItem i = {};
  i.ric = ric; i.own = own; i.id = nextId++;
  return q.add(i, dropped);
}
static std::string rics(const PocsagPageQueue &q) {
  std::string s;
  for (int i = 0; i < q.count; i++) s += (i ? "," : "") + std::to_string(q.items[i].ric);
  return s;
}

int main() {
  PocsagQueueItem it;
  { // own pages go first, each kind in the order it came
    PocsagPageQueue q;
    CHECK(!q.start(it) && !q.sending);
    put(q, 1, false); put(q, 2, false); put(q, 100, true); put(q, 3, false); put(q, 101, true);
    CHECK(rics(q) == "100,101,1,2,3");
    CHECK(q.start(it) && it.ric == 100 && q.count == 5);
    q.finish();
    CHECK(rics(q) == "101,1,2,3" && !q.sending);
    q.finish();                                    // nothing goes out: nothing to remove
    CHECK(q.count == 4);
  }
  { // the page that goes out now stays first
    PocsagPageQueue q;
    put(q, 1, false); put(q, 2, false);
    q.start(it); put(q, 100, true);
    CHECK(rics(q) == "1,100,2");
    q.finish();
    CHECK(rics(q) == "100,2");
  }
  { // full: a network page finds no place, an own page takes the place of the last network page
    PocsagPageQueue q;
    for (int i = 1; i <= 10; i++) CHECK(put(q, i, false));
    CHECK(!put(q, 11, false) && dropped == 0 && q.count == 10);
    CHECK(put(q, 100, true) && dropped == 10 && rics(q) == "100,1,2,3,4,5,6,7,8,9");
    q.start(it);
    for (int i = 101; i <= 109; i++) CHECK(put(q, i, true));
    CHECK(rics(q) == "100,101,102,103,104,105,106,107,108,109");
    CHECK(!put(q, 110, true) && dropped == 0 && q.count == 10);
  }
  { // full, and the only network page goes out now: it is not thrown away
    PocsagPageQueue q;
    put(q, 1, false); q.start(it);
    for (int i = 100; i < 109; i++) put(q, i, true);
    CHECK(q.count == 10 && !put(q, 200, true) && q.items[0].ric == 1);
  }
  { // a newer time takes the place of the one that waits, only for the same RIC
    PocsagPageQueue q;
    auto page = [&](uint32_t ric, const char *text, bool own = false, uint8_t func = 3) {
      PocsagQueueItem i = {};
      i.ric = ric; i.own = own; i.functional = func; i.id = nextId++;
      strncpy(i.message, text, POCSAG_MSG_MAX_LEN);
      if (q.renewTime(i)) return 2;                // as queuePocsagMessage() does
      return q.add(i, dropped) ? 1 : 0;
    };
    auto text = [&](int i) { return std::string(q.items[i].message); };
    CHECK(page(208, "XTIME=1742291226XTIME=1742291226") == 1);
    CHECK(page(224, "YYYYMMDDHHMMSS261229174200") == 1);
    CHECK(page(1234, "hello") == 1);
    CHECK(page(200, "XTIME=1644291226XTIME=1644291226") == 1);
    CHECK(page(208, "XTIME=1746291226XTIME=1746291226") == 2 && page(224, "YYYYMMDDHHMMSS261229174600") == 2);
    CHECK(rics(q) == "208,224,1234,200");          // same places
    CHECK(text(0) == "XTIME=1746291226XTIME=1746291226" && text(1) == "YYYYMMDDHHMMSS261229174600");
    CHECK(q.items[0].id == nextId - 2);            // and the number of the new page
    CHECK(page(1234, "hello") == 1 && q.count == 5);                     // other pages: also the same text twice
    CHECK(page(200, "Test") == 1 && page(1234, "XTIME=1") == 1);         // a text to a time RIC, a time to another RIC
    CHECK(page(208, "XTIME=1750291226XTIME=1750291226", false, 0) == 1); // another function
    CHECK(page(208, "XTIME=own", true) == 1 && page(208, "XTIME=own 2", true) == 1);   // of the user: never
    CHECK(q.count == 10 && page(9, "full") == 0);
    CHECK(page(216, "YYYYMMDDHHMMSS261229165600") == 0);                 // full, and no old time of this RIC
    CHECK(page(224, "YYYYMMDDHHMMSS261229175000") == 2 && q.count == 10);   // full: still renewed
  }
  { // the time that goes out now is not touched
    PocsagPageQueue q;
    PocsagQueueItem a = {}; a.ric = 208; a.id = 1; strcpy(a.message, "XTIME=1");
    PocsagQueueItem b = a; b.id = 2; strcpy(b.message, "XTIME=2");
    q.add(a, dropped); q.start(it);
    CHECK(!q.renewTime(b) && q.add(b, dropped) && q.count == 2 && q.items[0].id == 1);
    b.id = 3;
    CHECK(q.renewTime(b) && q.count == 2 && q.items[0].id == 1 && q.items[1].id == 3);
    q.finish();
    CHECK(q.count == 1 && q.items[0].id == 3);
  }
  { // random use against a simple model: two lists
    srand(1);
    PocsagPageQueue q;
    std::vector<uint32_t> own, net; uint32_t now = 0;
    for (int n = 0; n < 200000; n++) {
      int what = rand() % 5;
      if (what < 3) {
        bool mine = rand() % 3 == 0;
        uint32_t id = nextId; int all = own.size() + net.size() + (now ? 1 : 0);
        bool want = all < 10 || (mine && !net.empty());
        if (want && all == 10) net.pop_back();
        if (want) (mine ? own : net).push_back(id);
        if (put(q, id, mine) != want) { CHECK(false); break; }
      } else if (what == 3 && !now) {
        bool got = q.start(it);
        std::vector<uint32_t> &from = own.empty() ? net : own;
        if (got == from.empty() || (got && it.id != from[0])) { CHECK(false); break; }
        if (got) { now = it.id; from.erase(from.begin()); }
      } else if (what == 4) { q.finish(); now = 0; }
      std::vector<uint32_t> all;
      if (now) all.push_back(now);
      all.insert(all.end(), own.begin(), own.end()); all.insert(all.end(), net.begin(), net.end());
      bool same = (int)all.size() == q.count;
      for (int i = 0; same && i < q.count; i++) same = q.items[i].id == all[i];
      if (!same) { CHECK(false); break; }
    }
    CHECK(true);
  }
  printf("%d checks, %d failures\n", checks, failures);
  return failures != 0;
}
