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
 * system_dirgate.cpp - one gate for all downloaded lists, see system_dirgate.h
 */

#include "src/system/system_dirgate.h"
#include "src/system/system_logger.h"
#include "src/system/system_eth.h"
#include "src/system/system_activity.h"
#include "src/system/time_mark.h"
#include "src/mmdvm/mmdvm_dmr.h"
#include "src/mmdvm/mmdvm_mode.h"
#include "src/mmdvm/mmdvm_pocsag.h"
extern bool dmrServerEspNow;
#include <WiFi.h>
#include <Preferences.h>
#include <esp_heap_caps.h>
#include <time.h>

static const unsigned long QUIET_MS = 5000;           // radio quiet this long before a download
static const unsigned long GAP_MS = 3000;             // pause between two downloads
// Internal RAM a download needs. With PSRAM the TLS buffers are there (system_tls_psram.cpp): only small
// pieces stay internal (esp-aes DMA bounce buffer, lwIP), and downloads worked with ~22 KB free. Without
// PSRAM the whole TLS session (~40 KB) is internal.
static size_t minFree()  { return psramFound() ? 16 * 1024 : 48 * 1024; }
static size_t minBlock() { return psramFound() ? 8 * 1024 : 24 * 1024; }
static const unsigned long PAUSE_MAX_MS = 180000;     // DMR pause: log in again after 3 min whatever happens
static const unsigned long PAUSE_HOLD_MS = 5000;      // after the last download: room for the next list in the queue
static const unsigned long PARK_WAIT_MS = 5000;       // the DMR task did not log out in time: download anyway
// A busy frequency (e.g. a talkgroup relayed nearly nonstop) can keep "radio quiet for 5 s" from ever
// happening: with PSRAM (TLS buffers there) a list that waited this long downloads anyway during a call.
static const unsigned long BUSY_MAX_WAIT_MS = 60000;
static const unsigned long RETRY_MS[] = {10UL * 60000, 30UL * 60000, 60UL * 60000, 180UL * 60000, 360UL * 60000};

static const char *const NAMES[DIRL_COUNT] = {"DMR masters", "BrandMeister talkgroups", "XLX reflectors",
                                              "YSF reflectors", "FCS rooms", "M17 reflectors",
                                              "P25 reflectors", "NXDN reflectors", "D-Star reflectors",
                                              "Web player decoder", "Band conditions"};

struct GateSlot {
  uint8_t fails;
  bool waiting, running, tried, lastOk, waitLogged;
  bool busyForced;               // this download went ahead while the radio was busy (logged once)
  uint32_t lastEpoch;
  unsigned long waitSinceMs;     // 0 = not waiting; else millis() when it started waiting (timeMark)
  char why[64];                  // why it waits (for the pages), "" = not waiting
  unsigned long doneMs;          // millis() of the last download end (retry wait counts from here)
};
static GateSlot slots[DIRL_COUNT];
static unsigned long lastBusyMs = 0;
static unsigned long lastDoneMs = 0;
static bool everBusyChecked = false;
static bool pauseSetting = false, pauseLoaded = false;
static unsigned long pauseStartMs = 0;              // 0 = DMR not paused by the gate
static unsigned long pauseBlockedUntil = 0;         // after a 3 min pause: no new pause for 10 min

const char *dirListName(DirList l) { return l < DIRL_COUNT ? NAMES[l] : "?"; }

static bool radioBusy() {
  // The mode core's TX state is only kept up to date while one of its modes (YSF, M17, ...) is active:
  // with DMR active it can hold a stale "transmitting" from the last session.
  bool coreTx = mmdvmModeOps(mmdvmActiveMode) != nullptr && mmdvmModemTransmitting();
  return dmrCallOnAir() || dmrTxActive || dmrRfRxActive || pocsagTxInProgress || coreTx || mmdvmModeSwitching();
}

bool dirGatePauseDmr() {
  if (!pauseLoaded) {
    Preferences p;
    p.begin("mmdvm", true);
    pauseSetting = p.getBool("dir_pause", false);
    p.end();
    pauseLoaded = true;
  }
  return pauseSetting;
}

void dirGateSetPauseDmr(bool on) {
  pauseSetting = on;
  pauseLoaded = true;
  Preferences p;
  p.begin("mmdvm", false);
  p.putBool("dir_pause", on);
  p.end();
}

bool dirGateDmrPaused() { return pauseStartMs != 0; }

static void endPause(const char *why) {
  if (!pauseStartMs) return;
  pauseStartMs = 0;
  dmrPauseForLists = false;
  addLogMessage(String("[Lists] DMR pause ended (") + why + ")");
}

static bool anyWaitingOrRunning() {
  for (int i = 0; i < DIRL_COUNT; i++)
    if (slots[i].waiting || slots[i].running) return true;
  return false;
}

void dirGateTick() {
  static unsigned long lastCheck = 0;
  unsigned long now = millis();
  if (everBusyChecked && now - lastCheck < 200) return;
  lastCheck = now;
  everBusyChecked = true;
  if (radioBusy()) lastBusyMs = timeMark(now);
  if (pauseStartMs) {
    if (now - pauseStartMs > PAUSE_MAX_MS) {
      pauseBlockedUntil = now + 10UL * 60000;
      endPause("3 min limit");
    } else if (!anyWaitingOrRunning() && lastDoneMs && now - lastDoneMs > PAUSE_HOLD_MS && now - pauseStartMs > PAUSE_HOLD_MS) {
      endPause("downloads done");
    }
  }
}

unsigned long dirGateQuietForMs() {
  dirGateTick();
  if (radioBusy() || anyWaitingOrRunning()) return 0;
  return millis() - lastBusyMs;   // lastBusyMs 0 = never busy since boot: quiet since boot
}

static unsigned long retryLeft(const GateSlot &s) {
  if (!s.fails) return 0;
  unsigned long wait = RETRY_MS[min<int>(s.fails, sizeof(RETRY_MS) / sizeof(RETRY_MS[0])) - 1];
  unsigned long gone = millis() - s.doneMs;
  return gone >= wait ? 0 : wait - gone;
}

bool dirGateDue(DirList l) { return l < DIRL_COUNT && retryLeft(slots[l]) == 0; }

static String whyClosed(bool memory, bool ignoreBusy = false) {
  if (!(WiFi.status() == WL_CONNECTED || ethConnected)) return "no network";
  dirGateTick();
  if (!ignoreBusy && radioBusy()) return "radio busy (call on the air)";
  if (!ignoreBusy && lastBusyMs && millis() - lastBusyMs < QUIET_MS) return "radio just busy, waiting a few seconds";
  if (!memory) return "";
  size_t freeInt = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
  size_t block = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
  if (freeInt < minFree() || block < minBlock())
    return "low memory (" + String(freeInt / 1024) + " KB free, largest block " + String(block / 1024) + " KB)";
  return "";
}

String dirGateWhyClosed() { return whyClosed(true); }

static void noteWait(GateSlot &s, const char *why) {
  if (!s.waitSinceMs) s.waitSinceMs = timeMark(millis());
  strlcpy(s.why, why, sizeof(s.why));
  s.waiting = true;
}

bool dirGateOpen(DirList l) {
  if (l >= DIRL_COUNT) return false;
  GateSlot &s = slots[l];
  for (int i = 0; i < DIRL_COUNT; i++)
    if (slots[i].running) { noteWait(s, "another list is downloading"); return false; }
  // Waited a minute for a quiet radio: with PSRAM, go ahead during the call (memory is still checked)
  bool forceBusy = psramFound() && s.waitSinceMs && millis() - s.waitSinceMs >= BUSY_MAX_WAIT_MS &&
                   (!strncmp(s.why, "radio", 5));
  String why = whyClosed(false, forceBusy);
  // "Pause DMR during list downloads": log out of the DMR network first, then check the memory
  if (why.isEmpty() && dirGatePauseDmr() && mmdvmActiveMode == MMDVM_MODE_DMR && !dmrServerEspNow &&
      (long)(millis() - pauseBlockedUntil) >= 0) {
    if (!pauseStartMs) {
      pauseStartMs = timeMark(millis());
      dmrPauseForLists = true;
      addLogMessage(String("[Lists] ") + NAMES[l] + ": pausing DMR for the download");
    }
    if (!dmrParked && millis() - pauseStartMs < PARK_WAIT_MS) { noteWait(s, "pausing DMR for the download"); return false; }
  }
  if (why.isEmpty()) why = whyClosed(true, forceBusy);
  if (why.isEmpty() && lastDoneMs && millis() - lastDoneMs < GAP_MS) why = "pause after the previous download";
  if (!why.isEmpty()) {
    if (!s.waitLogged && !why.startsWith("pause")) {
      s.waitLogged = true;
      addLogMessage(String("[Lists] ") + NAMES[l] + ": download waits - " + why);
    }
    // "pause after the previous download" is a few seconds: keep showing the reason it waited for before
    if (!why.startsWith("pause") || !s.why[0]) noteWait(s, why.c_str());
    else s.waiting = true;
    return false;
  }
  if (forceBusy && radioBusy() && !s.busyForced) {
    s.busyForced = true;
    addLogMessage(String("[Lists] ") + NAMES[l] + ": the radio was busy for " +
                  String((millis() - s.waitSinceMs) / 1000) + " s - downloading anyway");
  }
  s.waiting = false;
  s.waitLogged = false;
  s.waitSinceMs = 0;
  s.why[0] = 0;
  s.running = true;
  return true;
}

void dirGateDone(DirList l, bool ok) {
  if (l >= DIRL_COUNT) return;
  GateSlot &s = slots[l];
  s.running = false;
  s.busyForced = false;
  s.tried = true;
  s.lastOk = ok;
  time_t now = time(nullptr);
  s.lastEpoch = now > 1700000000 ? (uint32_t)now : 0;
  s.doneMs = millis();
  lastDoneMs = timeMark(s.doneMs);
  if (ok) {
    s.fails = 0;
  } else {
    if (s.fails < 250) s.fails++;
    addLogMessage(String("[Lists] ") + NAMES[l] + ": download failed, next try in " +
                  String(retryLeft(s) / 60000) + " min");
  }
}

void dirGateClearWait(DirList l) {
  if (l < DIRL_COUNT) slots[l].fails = 0;
}

void dirGateCancel(DirList l) {
  if (l < DIRL_COUNT) {
    slots[l].waiting = false;
    slots[l].waitLogged = false;
    slots[l].waitSinceMs = 0;
    slots[l].why[0] = 0;
  }
}

String dirGateWaitText(DirList l) {
  if (l >= DIRL_COUNT) return "";
  const GateSlot &s = slots[l];
  if (s.running) return "downloading";
  if (!s.waiting || !s.why[0]) return "";
  unsigned long waited = s.waitSinceMs ? (millis() - s.waitSinceMs) / 1000 : 0;
  String t = String("waiting: ") + s.why + " (" + String(waited) + " s)";
  if (!strncmp(s.why, "radio", 5)) {
    if (psramFound()) {
      long left = (long)(BUSY_MAX_WAIT_MS / 1000) - (long)waited;
      t += left > 0 ? String(", downloads anyway in ") + String(left) + " s" : String(", downloading anyway");
    } else {
      t += ", downloads when the radio is quiet for 5 s";
    }
  }
  return t;
}

DirGateInfo dirGateInfo(DirList l) {
  DirGateInfo i = {};
  if (l >= DIRL_COUNT) return i;
  const GateSlot &s = slots[l];
  i.fails = s.fails;
  i.waiting = s.waiting;
  i.running = s.running;
  i.tried = s.tried;
  i.lastOk = s.lastOk;
  i.lastEpoch = s.lastEpoch;
  i.retryInMs = retryLeft(s);
  return i;
}
