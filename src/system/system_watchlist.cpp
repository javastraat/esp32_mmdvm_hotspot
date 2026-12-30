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
#include "src/mmdvm/mmdvm_mode_logic.h"
#include "src/services/service_telegram.h"
#include "src/system/system_activity.h"
#include "src/system/system_logger.h"
#include "src/system/system_oled.h"         // oledNotify()

extern String userCallsign;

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

#if !BOARD_HAS_TFT
static char oledText[80], oledTime[8];             // waits for the end of the call; "" = nothing
#endif

static void tellWatch(const String &msg, uint8_t ways) {
#if !BOARD_HAS_TFT
  if (ways & WATCH_SCREEN) {
    strlcpy(oledText, msg.c_str(), sizeof(oledText));
    oledTime[0] = 0;
    time_t now = time(nullptr);
    struct tm t;
    localtime_r(&now, &t);
    if ((uint32_t)now >= WATCH_CLOCK_SET) snprintf(oledTime, sizeof(oledTime), "%02d:%02d", t.tm_hour, t.tm_min);
  }
#endif
  bool sent = (ways & WATCH_TELEGRAM) && sendTelegramMessage(msg);
  addLogMessage("[Watch] " + msg + (sent ? " (to Telegram)" : ""));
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
  String msg;                                      // one message at a time, sent without the lock
  uint8_t ways = 0;
  bool told = false;
  {
    WatchLock lock;
    if (!mem) return;
    int n = getWatchCalls(mem->calls, WATCH_CALLS);
    for (int i = n - 1; i >= 0 && !told; i--) {     // oldest first; the others in the next round
      const WatchCall &c = mem->calls[i];
      ways = watchCheck(mem->list, watchCount, c, now, userCallsign.c_str());
      if (!ways) continue;
      msg = watchMessage(c, c.mode == MMDVM_MODE_DMR ? "" : mmdvmModeName(c.mode)).c_str();
      told = true;
    }
  }
  if (told) tellWatch(msg, ways);
}
