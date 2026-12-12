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
 * system_m17dir.cpp - M17 reflector directory (see system_m17dir.h)
 *
 * Ported from fernandofatech's (Fernando) Community Edition fork
 * (github.com/fernandofatech/esp32-mmdvm-hotspot-ce, commits 082e0e7..c89eb91): all credit to him.
 */
#include "src/system/system_m17dir.h"
#include "src/system/system_logger.h"
#include "src/system/system_dirgate.h"
#include "src/system/system_eth.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <LittleFS.h>
#include <time.h>

extern uint16_t dmrApiTimeout;

// Pi-Star's host file, generated from the dvref.com mrefd registry (the other public lists refuse
// clients that are not a browser or a Pi)
static const char *M17DIR_URL = "https://www.pistar.uk/downloads/M17_Hosts.txt";
static const char *M17DIR_CACHE = "/m17_hosts.bin";
static const uint32_t M17DIR_MAGIC = 0x4837314D;             // "M17H"
static const uint32_t M17DIR_FORMAT = 1;
static const uint32_t M17DIR_MAX_AGE_S = 7UL * 24 * 3600;
static const int M17DIR_MAX = 600;                           // 50 bytes each

static volatile M17DirState state = M7D_EMPTY;
static volatile bool wantLoad = false;
static bool cacheTried = false;
static bool forceLoad = false;                     // Refresh button: download even when the cache is new
static int lastHttp = 0;
static M17DirData *current = nullptr, *previous = nullptr;

static void *psAlloc(size_t n) {
  void *p = ps_malloc(n);
  return p ? p : malloc(n);                        // boards without PSRAM
}

void m17DirRequest() {
  if (state == M7D_LOADING) return;
  if (!dirGateDue(DIRL_M17)) return;               // a failed download waits for its next try
  if (state == M7D_READY && current && current->savedEpoch) {
    time_t now = time(nullptr);
    if (now < 1700000000 || (uint32_t)now - current->savedEpoch < M17DIR_MAX_AGE_S) return;
  } else if (state == M7D_READY) {
    return;
  }
  state = M7D_LOADING;
  wantLoad = true;
}

void m17DirRefresh() {
  dirGateClearWait(DIRL_M17);
  forceLoad = true;
  state = M7D_LOADING;
  wantLoad = true;
}

M17DirState m17DirState() { return state; }
int m17DirHttpCode() { return lastHttp; }
const M17DirData *m17DirData() { return current; }

const M17Reflector *m17DirFind(const char *name) {
  const M17DirData *d = current;
  char n[8];
  if (!d || !m17NormaliseReflector(name, n)) return nullptr;
  int lo = 0, hi = d->count - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    int c = strcmp(d->entries[mid].name, n);
    if (!c) return &d->entries[mid];
    if (c < 0) lo = mid + 1; else hi = mid - 1;
  }
  return nullptr;
}

static int cmpName(const void *a, const void *b) {
  return strcmp(((const M17Reflector *)a)->name, ((const M17Reflector *)b)->name);
}

static M17DirData *finish(M17Reflector *e, int count, uint32_t epoch) {
  M17DirData *d = (M17DirData *)psAlloc(sizeof(M17DirData));
  if (!d) { free(e); return nullptr; }
  qsort(e, count, sizeof(M17Reflector), cmpName);
  int w = 0;
  for (int i = 0; i < count; i++)
    if (!w || strcmp(e[w - 1].name, e[i].name)) e[w++] = e[i];
  d->savedEpoch = epoch;
  d->count = w;
  d->entries = e;
  return d;
}

static void install(M17DirData *d) {
  if (previous) { free(previous->entries); free(previous); }
  previous = current;                              // a screen may still be drawing from it
  current = d;
  state = M7D_READY;
}

static M17DirData *loadCache() {
  File f = LittleFS.open(M17DIR_CACHE, "r");
  if (!f) return nullptr;
  uint32_t hdr[4];
  M17DirData *d = nullptr;
  if (f.read((uint8_t *)hdr, sizeof(hdr)) == sizeof(hdr) && hdr[0] == M17DIR_MAGIC && hdr[1] == M17DIR_FORMAT &&
      hdr[3] > 0 && (int)hdr[3] <= M17DIR_MAX) {
    M17Reflector *e = (M17Reflector *)psAlloc(hdr[3] * sizeof(M17Reflector));
    if (e && f.read((uint8_t *)e, hdr[3] * sizeof(M17Reflector)) == hdr[3] * sizeof(M17Reflector))
      d = finish(e, hdr[3], hdr[2]);
    else free(e);
  }
  f.close();
  return d;
}

static void saveCache(const M17DirData *d) {
  size_t need = 16 + (size_t)d->count * sizeof(M17Reflector);   // about 9 KB
  LittleFS.remove(M17DIR_CACHE);
  if (LittleFS.totalBytes() - LittleFS.usedBytes() < need + 32768) return;   // keep room for the rest
  File f = LittleFS.open(M17DIR_CACHE, "w");
  if (!f) return;
  uint32_t hdr[4] = {M17DIR_MAGIC, M17DIR_FORMAT, d->savedEpoch, (uint32_t)d->count};
  bool ok = f.write((const uint8_t *)hdr, sizeof(hdr)) == sizeof(hdr) &&
            f.write((const uint8_t *)d->entries, d->count * sizeof(M17Reflector)) == d->count * sizeof(M17Reflector);
  f.close();
  if (!ok) LittleFS.remove(M17DIR_CACHE);
}

static M17DirData *download() {
  lastHttp = 0;
  if (!(WiFi.status() == WL_CONNECTED || ethConnected)) return nullptr;
  M17Reflector *e = (M17Reflector *)psAlloc(M17DIR_MAX * sizeof(M17Reflector));
  if (!e) { addLogMessage("[M17 list] Not enough memory"); return nullptr; }
  WiFiClientSecure client;
  client.setInsecure();                            // public, read-only list
  HTTPClient http;
  http.begin(client, M17DIR_URL);
  http.setUserAgent("esp32-mmdvm-hotspot-ce");
  http.setTimeout(max<uint16_t>(dmrApiTimeout, 8000));
  int code = http.GET();
  lastHttp = code;
  if (code != 200) {
    http.end();
    free(e);
    addLogMessage(String("[M17 list] Download failed (HTTP ") + code + ")");
    return nullptr;
  }
  WiFiClient *s = http.getStreamPtr();
  int total = http.getSize();
  char line[128];
  int len = 0, got = 0, count = 0;
  unsigned long last = millis();
  while ((http.connected() || s->available()) && (total < 0 || got < total) && millis() - last < 8000) {
    int c = s->read();
    if (c < 0) { vTaskDelay(2 / portTICK_PERIOD_MS); continue; }
    got++;
    last = millis();
    if (c == '\n' || c == '\r') {
      line[len] = 0;
      if (len && count < M17DIR_MAX && m17ParseHostLine(line, e[count])) count++;
      len = 0;
    } else if (len < (int)sizeof(line) - 1) {
      line[len++] = (char)c;
    }
  }
  if (len) { line[len] = 0; if (count < M17DIR_MAX && m17ParseHostLine(line, e[count])) count++; }
  http.end();
  if (!count) { free(e); addLogMessage("[M17 list] The list was empty"); return nullptr; }
  time_t now = time(nullptr);
  M17DirData *d = finish(e, count, now > 1700000000 ? (uint32_t)now : 0);
  if (d) addLogMessage("[M17 list] " + String(d->count) + " reflectors downloaded");
  return d;
}

void processM17Directory() {
  if (!wantLoad) return;
  wantLoad = false;
  if (!current && !cacheTried) {
    cacheTried = true;
    M17DirData *d = loadCache();
    if (d) {
      install(d);
      addLogMessage("[M17 list] " + String(d->count) + " reflectors from the cache");
      time_t now = time(nullptr);
      if (!forceLoad && (!d->savedEpoch || now < 1700000000 || (uint32_t)now - d->savedEpoch < M17DIR_MAX_AGE_S)) return;
    }
  }
  if (!dirGateOpen(DIRL_M17)) { wantLoad = true; return; }   // radio busy / low RAM: ask again later
  forceLoad = false;
  M17DirData *d = download();
  dirGateDone(DIRL_M17, d != nullptr);
  if (d) {
    saveCache(d);
    install(d);
  } else {
    state = current ? M7D_READY : M7D_FAILED;
  }
}
