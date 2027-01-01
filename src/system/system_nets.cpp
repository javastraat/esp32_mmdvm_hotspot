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
 * system_nets.cpp - Net reminder, see system_nets.h
 */
#include "src/system/system_nets.h"
#include <Preferences.h>
#include <esp_heap_caps.h>
#include <time.h>
#include "src/display/tft_display.h"         // tftNetReminder()
#include "src/mmdvm/mmdvm_dmr.h"             // dmrSendText()
#include "src/mmdvm/mmdvm_pocsag.h"          // queuePocsagMessage()
#include "src/services/service_telegram.h"
#include "src/system/system_logger.h"
#include "src/system/system_oled.h"          // oledNotify()
#include "src/system/system_quiet.h"
#include "src/system/system_watchlist.h"     // your own pager number
#include "src/system/text_logic.h"           // letters that a screen or pager does not have

extern bool pocsagChinesePager;                    // such a pager has more letters: the page keeps them

struct NetsMem {                                   // PSRAM (~1.6 KB)
  NetEntry list[NETS_MAX];
  NetEntry work[NETS_MAX];                         // a change is made here and used once it is saved
};
static NetsMem *mem = nullptr;
static volatile int netCount = 0;
static uint32_t nextId = 1;

static SemaphoreHandle_t netsMutex() {
  static SemaphoreHandle_t m = xSemaphoreCreateMutex();
  return m;
}
struct NetsLock {
  NetsLock()  { xSemaphoreTake(netsMutex(), portMAX_DELAY); }
  ~NetsLock() { xSemaphoreGive(netsMutex()); }
};

static bool haveMem() {                            // caller holds the lock
  if (!mem) mem = (NetsMem *)heap_caps_calloc(1, sizeof(NetsMem), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!mem) mem = (NetsMem *)calloc(1, sizeof(NetsMem));
  return mem != nullptr;
}

void netsLoad(const String &text) {
  NetsLock lock;
  if ((!text.length() && !mem) || !haveMem()) return;
  netCount = netParse(text.c_str(), mem->list, nextId);
  nextId += NETS_MAX;                              // a page that is still open cannot change another net
}

int netsGet(NetEntry *out) {
  NetsLock lock;
  int n = mem ? netCount : 0;
  if (n) memcpy(out, mem->list, n * sizeof(NetEntry));
  return n;
}

static int copyWork() {                            // caller holds the lock
  memcpy(mem->work, mem->list, netCount * sizeof(NetEntry));
  return netCount;
}

// NVS first, then the list in use: what is shown is what is saved. Caller holds the lock
static bool storeWork(int n) {
  std::string s = netFormat(mem->work, n);
  Preferences p;
  bool ok = false;
  if (p.begin("mmdvm", false)) {
    ok = p.putString("nets", s.c_str()) == s.length();
    p.end();
  }
  if (!ok) {
    addLogMessage("[Nets] ERROR: could not save the nets (NVS full?)");
    return false;
  }
  memcpy(mem->list, mem->work, n * sizeof(NetEntry));
  netCount = n;
  return true;
}

NetResult netsPut(uint32_t id, const NetEntry &e) {
  NetsLock lock;
  if (!haveMem()) return NET_NOT_SAVED;
  int n = copyWork();
  NetResult r = netPut(mem->work, n, id, e, nextId);
  if (r != NET_ADDED && r != NET_SAVED) return r;
  if (!storeWork(n)) return NET_NOT_SAVED;
  if (r == NET_ADDED) nextId++;
  return r;
}

NetResult netsSetWays(uint32_t id, uint8_t ways) {
  NetsLock lock;
  if (!mem) return NET_UNKNOWN;
  int n = copyWork(), i = netFind(mem->work, n, id);
  if (i < 0) return NET_UNKNOWN;
  mem->work[i].ways = ways & WATCH_WAYS;
  return storeWork(n) ? NET_SAVED : NET_NOT_SAVED;
}

NetResult netsRemove(uint32_t id) {
  NetsLock lock;
  if (!mem) return NET_UNKNOWN;
  int n = copyWork();
  if (!netRemove(mem->work, n, id)) return NET_UNKNOWN;
  return storeWork(n) ? NET_SAVED : NET_NOT_SAVED;
}

const char *netsResultText(NetResult r) {
  switch (r) {
    case NET_ADDED:      return "Added";
    case NET_SAVED:      return "Saved";
    case NET_BAD_DAY:    return "Choose a day";
    case NET_BAD_TIME:   return "Fill in the time, for example 20:00";
    case NET_BAD_BEFORE: return "The reminder can come 0 to 60 minutes before the net";
    case NET_BAD_WHERE:  return "Type a talkgroup number or the name of a reflector (3 to 23 characters)";
    case NET_EMPTY:      return "Type a talkgroup or reflector, or a name";
    case NET_TWICE:      return "This net is on the list already";
    case NET_FULL:       return "The list is full (10): remove one first";
    case NET_UNKNOWN:    return "This net is no longer on the list";
    default:             return "Could not be saved (settings memory full?)";
  }
}

bool netsClock(int &wday, int &minute) {
  time_t now = time(nullptr);
  if ((uint32_t)now < WATCH_CLOCK_SET) return false;
  struct tm t;
  localtime_r(&now, &t);
  wday = t.tm_wday;
  minute = t.tm_hour * 60 + t.tm_min;
  return true;
}

// One notice at a time, also over a call. The TFT counts the minutes down
static void showNet() {
#if BOARD_HAS_TFT
  if (tftNetReminderBusy()) return;
#else
  static uint32_t shownMs = 0;
  if (shownMs && millis() - shownMs < 12000) return;
#endif
  uint32_t now = (uint32_t)time(nullptr);
  NetEntry e;
  {
    NetsLock lock;
    int i = netToShow(mem->list, netCount, now);
    if (i < 0) return;
    e = mem->list[i];
    mem->list[i].showFor = 0;
  }
#if BOARD_HAS_TFT
  tftNetReminder(screenText(e.name[0] ? e.name : "Net", true).c_str(), netWhen(e).c_str(), e.showFor);
#else
  shownMs = millis() | 1;
  oledNotify("NET REMINDER", screenText(netMessage(e, netLeft(e.showFor, now)).c_str(), true).c_str(), "", 10000, false, true);
#endif
}

void processNets() {
  static uint32_t lastMs = 0;
  if (!netCount || millis() - lastMs < 2000) return;
  lastMs = millis();
  int wday, minute, to = 0;
  if (quietHoursNow() || !netsClock(wday, minute)) return;
  String msg, page;                                // one at a time, sent without the lock
  uint8_t ways = 0;
  {
    NetsLock lock;
    uint32_t now = (uint32_t)time(nullptr);
    for (int i = 0; i < netCount && !msg.length(); i++) {
      if (!netDue(mem->list[i], now, wday, minute, to)) continue;
      msg = netMessage(mem->list[i], to).c_str();
      page = netPage(mem->list[i]).c_str();
      ways = mem->list[i].ways;
      if (ways & WATCH_SCREEN) mem->list[i].showFor = netStart(now, to);
    }
  }
  showNet();
  if (!msg.length()) return;
  bool sent = (ways & WATCH_TELEGRAM) && sendTelegramMessage(msg);
  bool paged = false;
  if ((ways & WATCH_PAGER) && watchListPager() == WATCH_PAGER_READY)
    paged = queuePocsagMessage(watchListRic(), pocsagChinesePager ? page : screenText(page, true)) != 0;
  bool texted = (ways & WATCH_DMR) && dmrSendText(msg, page);
  addLogMessage("[Nets] " + msg + watchSentTo(sent, paged, texted).c_str());
}
