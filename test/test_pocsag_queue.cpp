// Host tests of src/mmdvm/pocsag_queue.h
//   clang++ -std=c++17 -I. test/test_pocsag_queue.cpp -o /tmp/test_pocsag_queue && /tmp/test_pocsag_queue
#include <cstdio>
#include <cstdlib>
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
