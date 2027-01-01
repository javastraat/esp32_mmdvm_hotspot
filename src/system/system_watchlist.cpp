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
 * system_watchlist.cpp - Watch list, see system_watchlist.h
 */
#include "src/system/system_watchlist.h"
#include <Preferences.h>
#include <esp_heap_caps.h>
#include <time.h>
#include "src/mmdvm/mmdvm_dmr.h"             // dmrSendText()
#include "src/mmdvm/mmdvm_mode_logic.h"
#include "src/mmdvm/mmdvm_pocsag.h"          // queuePocsagMessage()
#include "src/mmdvm/pocsag_codec.h"          // POCSAG_RIC_MAX
#include "src/services/service_telegram.h"
#include "src/system/system_activity.h"
#include "src/system/system_logger.h"
#include "src/system/system_quiet.h"
#include "src/system/system_oled.h"         // oledNotify()

extern String userCallsign;
extern bool modePocsagEnabled;
extern uint32_t dapnetRic, userDmrId;

static const int WATCH_CALLS = 15;                 // the whole call list
struct WatchMem {                                  // PSRAM (~5 KB)
  WatchEntry list[WATCH_MAX];
  WatchEntry work[WATCH_MAX];                      // a change is made here and used once it is saved
  WatchCall  calls[WATCH_CALLS];
};
static WatchMem *mem = nullptr;
static volatile int watchCount = 0;

static SemaphoreHandle_t watchMutex() {
  static SemaphoreHandle_t m = xSemaphoreCreateMutex();
  return m;
}
struct WatchLock {
  WatchLock()  { xSemaphoreTake(watchMutex(), portMAX_DELAY); }
  ~WatchLock() { xSemaphoreGive(watchMutex()); }
};

static bool haveMem() {                            // caller holds the lock
  if (!mem) mem = (WatchMem *)heap_caps_calloc(1, sizeof(WatchMem), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!mem) mem = (WatchMem *)calloc(1, sizeof(WatchMem));
  return mem != nullptr;
}

void watchListLoad(const String &text) {
  WatchLock lock;
  if ((!text.length() && !mem) || !haveMem()) return;
  watchCount = watchParse(text.c_str(), mem->list);
}

int watchListGet(WatchEntry *out) {
  WatchLock lock;
  int n = mem ? watchCount : 0;
  if (n) memcpy(out, mem->list, n * sizeof(WatchEntry));
  return n;
}

// NVS first, then the list in use: what is shown is what is saved. Caller holds the lock
static bool storeWork(int n) {
  std::string s = watchFormat(mem->work, n);
  Preferences p;
  bool ok = false;
  if (p.begin("mmdvm", false)) {
    ok = p.putString("watchlist", s.c_str()) == s.length();
    p.end();
  }
  if (!ok) return false;
  memcpy(mem->list, mem->work, n * sizeof(WatchEntry));
  watchCount = n;
  return true;
}

WatchResult watchListAdd(const String &text, uint8_t ways) {
  WatchResult r;
  {
    WatchLock lock;
    if (!haveMem()) return WLR_NOT_SAVED;
    int n = watchCount;
    memcpy(mem->work, mem->list, n * sizeof(WatchEntry));
    r = watchAdd(mem->work, n, text.c_str(), ways, (uint32_t)time(nullptr), userCallsign.c_str());
    if (r != WLR_ADDED && r != WLR_SAVED) return r;
    if (!storeWork(n)) r = WLR_NOT_SAVED;
  }
  if (r == WLR_NOT_SAVED) addLogMessage("[Watch] ERROR: could not save the watch list (NVS full?)");
  else if (r == WLR_ADDED) addLogMessage("[Watch] Added: " + text);
  return r;
}

bool watchListRemove(const String &text) {
  {
    WatchLock lock;
    if (!mem) return false;
    int n = watchCount;
    memcpy(mem->work, mem->list, n * sizeof(WatchEntry));
    if (!watchRemove(mem->work, n, text.c_str()) || !storeWork(n)) return false;
  }
  addLogMessage("[Watch] Removed: " + text);
  return true;
}

const char *watchListResultText(WatchResult r) {
  switch (r) {
    case WLR_ADDED:   return "Added to the watch list";
    case WLR_SAVED:   return "Saved";
    case WLR_BAD:     return "Type a callsign, talkgroup or reflector (3 to 23 characters, or a number)";
    case WLR_OWN:     return "That is your own callsign: your own calls are not watched";
    case WLR_FULL:    return "The watch list is full (20): remove one first";
    case WLR_UNKNOWN: return "Not on the watch list";
    default:          return "Could not be saved (settings memory full?)";
  }
}

uint8_t watchListStars(const WatchCall &c) {
  if (!watchCount) return 0;
  WatchLock lock;
  return mem ? watchStars(mem->list, watchCount, c, userCallsign.c_str()) : 0;
}

// Your own pager number, as on the POCSAG page and in the Pager menu
uint32_t watchListRic() { return dapnetRic ? dapnetRic : userDmrId; }

WatchPager watchListPager() {
  if (!modePocsagEnabled) return WATCH_PAGER_OFF;
  uint32_t ric = watchListRic();
  return ric >= 1 && ric <= POCSAG_RIC_MAX ? WATCH_PAGER_READY : WATCH_PAGER_NO_NUMBER;
}

static void clockText(char *out, size_t size) {    // "14:32", "" while the clock is not set
  time_t now = time(nullptr);
  struct tm t;
  localtime_r(&now, &t);
  out[0] = 0;
  if ((uint32_t)now >= WATCH_CLOCK_SET) snprintf(out, size, "%02d:%02d", t.tm_hour, t.tm_min);
}

#if !BOARD_HAS_TFT
static char oledText[80], oledTime[8];             // waits for the end of the call; "" = nothing
#endif

static void tellWatch(const String &msg, const String &page, uint8_t ways) {
  char hhmm[8];
  clockText(hhmm, sizeof(hhmm));
#if !BOARD_HAS_TFT
  if (ways & WATCH_SCREEN) {
    strlcpy(oledText, msg.c_str(), sizeof(oledText));
    strlcpy(oledTime, hhmm, sizeof(oledTime));
  }
#endif
  bool sent = (ways & WATCH_TELEGRAM) && sendTelegramMessage(msg);
  bool paged = false;
  if ((ways & WATCH_PAGER) && watchListPager() == WATCH_PAGER_READY)
    paged = queuePocsagMessage(watchListRic(), hhmm[0] ? page + " " + hhmm : page) != 0;
  const String at = hhmm[0] ? String(" ") + hhmm : String("");   // it can wait for the end of a long call
  bool texted = (ways & WATCH_DMR) && dmrSendText(msg + at, page + at);
  addLogMessage("[Watch] " + msg + watchSentTo(sent, paged, texted).c_str());
}

void processWatchList() {
  static uint32_t lastMs = 0;
  if (millis() - lastMs < 1000) return;
  lastMs = millis();
#if !BOARD_HAS_TFT
  if (oledText[0] && !dmrCallOnAir()) {            // during the call the OLED shows the call itself
    oledNotify("WATCH LIST", oledText, oledTime, 10000);
    oledText[0] = 0;
  }
#endif
  if (!watchCount) return;
  uint32_t now = (uint32_t)time(nullptr);
  bool quiet = quietHoursNow();
  String msg, page;                                // one message at a time, sent without the lock
  uint8_t ways = 0;
  bool told = false;
  {
    WatchLock lock;
    if (!mem) return;
    int n = getWatchCalls(mem->calls, WATCH_CALLS);
    for (int i = n - 1; i >= 0 && !told; i--) {     // oldest first; the others in the next round
      const WatchCall &c = mem->calls[i];
      ways = watchCheck(mem->list, watchCount, c, now, userCallsign.c_str(), quiet);
      if (!ways) continue;
      const char *modeName = c.mode == MMDVM_MODE_DMR ? "" : mmdvmModeName(c.mode);
      msg = watchMessage(c, modeName).c_str();
      page = watchPage(c, modeName).c_str();
      told = true;
    }
  }
  if (told) tellWatch(msg, page, ways);
}
