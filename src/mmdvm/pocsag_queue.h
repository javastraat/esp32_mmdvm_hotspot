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
 * pocsag_queue.h - the pages that wait to go out, first one first
 *
 * Pages the user sends (web page, API, TFT menu) go before the pages from DAPNET or the mesh, and always
 * find a place: when the queue is full, the last network page makes room.
 * A newer time message of the network takes the place of the one that still waits: DAPNET sends the time for four RICs
 * every 4 minutes each, on a busy talkgroup they filled the queue and old times went out.
 * Only the order, no locking and no hardware: tested on a computer (test/test_pocsag_queue.cpp).
 */

#ifndef POCSAG_QUEUE_H
#define POCSAG_QUEUE_H

#include <stdint.h>
#include <string.h>

#define POCSAG_QUEUE_SIZE 10
#define POCSAG_MSG_MAX_LEN 80

struct PocsagQueueItem {
  uint32_t ric;
  char message[POCSAG_MSG_MAX_LEN + 1];
  uint8_t functional;
  bool own;                                        // sent by the user, not from DAPNET or the mesh
  uint32_t id;                                     // to find this page again, never 0
};

struct PocsagPageQueue {
  PocsagQueueItem items[POCSAG_QUEUE_SIZE];
  int count = 0;
  bool sending = false;                            // items[0] goes out now: it keeps its place until finish()

  // false = no place. dropped: the RIC of the network page that made room, 0 = none
  bool add(const PocsagQueueItem &item, uint32_t &dropped) {
    dropped = 0;
    const int first = sending ? 1 : 0;
    if (count >= POCSAG_QUEUE_SIZE) {
      if (!item.own) return false;
      int i = count - 1;
      while (i >= first && items[i].own) i--;
      if (i < first) return false;                 // only pages of the user
      dropped = items[i].ric;
      removeAt(i);
    }
    int at = count;
    if (item.own) {
      at = first;
      while (at < count && items[at].own) at++;
    }
    for (int i = count; i > at; i--) items[i] = items[i - 1];
    items[at] = item;
    count++;
    return true;
  }

  // The network sends the time to this RIC again while the old time still waits: put the new one in its place
  bool renewTime(const PocsagQueueItem &item) {
    if (item.own || !isTime(item.message)) return false;
    for (int i = sending ? 1 : 0; i < count; i++) {
      PocsagQueueItem &q = items[i];
      if (q.own || q.ric != item.ric || q.functional != item.functional || !isTime(q.message)) continue;
      q = item;
      return true;
    }
    return false;
  }

  bool start(PocsagQueueItem &out) {               // the first page goes out now
    if (!count) return false;
    sending = true;
    out = items[0];
    return true;
  }
  void finish() {                                  // it is out
    if (sending) removeAt(0);
    sending = false;
  }

private:
  // How DAPNET sends the time to pagers: XTIME=1754291226XTIME=1754291226 and YYYYMMDDHHMMSS261229175400
  static bool isTime(const char *m) {
    return strncmp(m, "XTIME=", 6) == 0 || strncmp(m, "YYYYMMDDHHMMSS", 14) == 0;
  }
  void removeAt(int at) {
    for (int i = at; i < count - 1; i++) items[i] = items[i + 1];
    count--;
  }
};

#endif // POCSAG_QUEUE_H
