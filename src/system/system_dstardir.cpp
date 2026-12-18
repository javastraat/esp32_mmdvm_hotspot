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
 * system_dstardir.cpp - D-Star reflector directory (see system_dstardir.h)
 * D-Star mode ported from fernandofatech's Community Edition fork
 * (github.com/fernandofatech/esp32-mmdvm-hotspot-ce), all credit to him.
 */
#include "src/system/system_activity.h"
#include "src/system/system_dstardir.h"
#include "src/system/system_dirgate.h"
#include "src/system/system_logger.h"
#include "src/system/system_eth.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <LittleFS.h>
#include <time.h>

extern uint16_t dmrApiTimeout;

// Pi-Star's host files (the XReflector directory and the XLX registry, refreshed daily). WPSD's own
// host file server refuses clients other than WPSD.
static const char *const DSTARDIR_URLS[] = {"https://www.pistar.uk/downloads/DCS_Hosts.txt",
                                            "https://www.pistar.uk/downloads/DExtra_Hosts.txt"};
static const char *DSTARDIR_CACHE = "/dstar_hosts.bin";
static const uint32_t DSTARDIR_MAGIC = 0x48525344;           // "DSRH"
static const uint32_t DSTARDIR_FORMAT = 1;
static const uint32_t DSTARDIR_MAX_AGE_S = 7UL * 24 * 3600;

static volatile DStarDirState state = DSD_EMPTY;
static volatile bool wantLoad = false;
static volatile bool forceLoad = false;          // Refresh button: skip the fresh-cache shortcut
static bool cacheTried = false;
static int lastHttp = 0;
static DStarDirData *current = nullptr, *previous = nullptr;

static void *psAlloc(size_t n) {
  void *p = ps_malloc(n);
  return p ? p : malloc(n);                        // boards without PSRAM
}

static int maxEntries() { return psramFound() ? 4000 : 300; }   // 49 bytes each

static bool networkUp() { return WiFi.status() == WL_CONNECTED || ethConnected; }

void dstarDirRequest() {
  if (state == DSD_LOADING) return;
  if (!dirGateDue(DIRL_DSTAR)) return;             // a failed download waits for its next try
  if (state == DSD_READY && current && current->savedEpoch) {
    time_t now = time(nullptr);
    if (now < 1700000000 || (uint32_t)now - current->savedEpoch < DSTARDIR_MAX_AGE_S) return;
  } else if (state == DSD_READY) {
    return;
  }
  state = DSD_LOADING;
  wantLoad = true;
}

void dstarDirRefresh() {
  dirGateClearWait(DIRL_DSTAR);
  forceLoad = true;
  state = DSD_LOADING;
  wantLoad = true;
}

DStarDirState dstarDirState() { return state; }
int dstarDirHttpCode() { return lastHttp; }
const DStarDirData *dstarDirData() { return current; }

static const DStarReflector *findExact(const DStarDirData *d, const char *name) {
  int lo = 0, hi = d->count - 1;                   // sorted by name: binary search
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    int c = strcmp(d->entries[mid].name, name);
    if (!c) return &d->entries[mid];
    if (c < 0) lo = mid + 1; else hi = mid - 1;
  }
  return nullptr;
}

const DStarReflector *dstarDirFind(const char *name) {
  const DStarDirData *d = current;
  char n[7];
  if (!d || !dstarNormaliseReflector(name, n)) return nullptr;
  if (!strncmp(n, "XLX", 3)) {                      // XLX: the DCS entry of the same number, else XRF
    memcpy(n, "DCS", 3);
    const DStarReflector *r = findExact(d, n);
    if (r) return r;
    memcpy(n, "XRF", 3);
  }
  return findExact(d, n);
}

static bool containsNoCase(const char *hay, const char *needle) {
  size_t n = strlen(needle);
  if (!n) return true;
  for (const char *h = hay; *h; h++)
    if (!strncasecmp(h, needle, n)) return true;
  return false;
}

int dstarDirSearch(const char *text, const DStarReflector **out, int max) {
  const DStarDirData *d = current;
  if (!d || !text) return 0;
  int n = 0;
  for (int i = 0; i < d->count && n < max; i++)
    if (containsNoCase(d->entries[i].name, text) || containsNoCase(d->entries[i].host, text)) out[n++] = &d->entries[i];
  return n;
}

// ---- building the list ---------------------------------------------------------------------------
static int cmpName(const void *a, const void *b) {
  return strcmp(((const DStarReflector *)a)->name, ((const DStarReflector *)b)->name);
}

static DStarDirData *finish(DStarReflector *e, int count, uint32_t epoch) {
  DStarDirData *d = (DStarDirData *)psAlloc(sizeof(DStarDirData));
  if (!d) { free(e); return nullptr; }
  qsort(e, count, sizeof(DStarReflector), cmpName);
  int w = 0;                                       // drop duplicate names (the files repeat a few)
  for (int i = 0; i < count; i++)
    if (!w || strcmp(e[w - 1].name, e[i].name)) e[w++] = e[i];
  d->savedEpoch = epoch;
  d->count = w;
  d->entries = e;
  d->dcsCount = d->xrfCount = 0;
  for (int i = 0; i < w; i++) {
    if (e[i].proto == DSP_DCS) d->dcsCount++;
    else if (e[i].proto == DSP_DEXTRA) d->xrfCount++;
  }
  return d;
}

static void install(DStarDirData *d) {
  if (previous) { free(previous->entries); free(previous); }
  previous = current;                              // a screen may still be drawing from it
  current = d;
  state = DSD_READY;
}

static DStarDirData *loadCache() {
  File f = LittleFS.open(DSTARDIR_CACHE, "r");
  if (!f) return nullptr;
  uint32_t hdr[4];
  DStarDirData *d = nullptr;
  if (f.read((uint8_t *)hdr, sizeof(hdr)) == sizeof(hdr) && hdr[0] == DSTARDIR_MAGIC && hdr[1] == DSTARDIR_FORMAT &&
      hdr[3] > 0 && (int)hdr[3] <= maxEntries()) {
    DStarReflector *e = (DStarReflector *)psAlloc(hdr[3] * sizeof(DStarReflector));
    if (e && f.read((uint8_t *)e, hdr[3] * sizeof(DStarReflector)) == hdr[3] * sizeof(DStarReflector))
      d = finish(e, hdr[3], hdr[2]);
    else free(e);
  }
  f.close();
  return d;
}

static void saveCache(const DStarDirData *d) {
  // Only when it fits with room to spare: boards with a 192 KB LittleFS (eth-elite, T-Watch) would
  // otherwise fill it with a cut file (profiles, call history and snapshots need the space)
  size_t need = 16 + (size_t)d->count * sizeof(DStarReflector);
  LittleFS.remove(DSTARDIR_CACHE);
  if (LittleFS.totalBytes() - LittleFS.usedBytes() < need + 32768) {
    addLogMessage(String("[D-Star list]") + " Not cached: little LittleFS space (downloaded again when needed)");
    return;
  }
  File f = LittleFS.open(DSTARDIR_CACHE, "w");
  if (!f) return;
  uint32_t hdr[4] = {DSTARDIR_MAGIC, DSTARDIR_FORMAT, d->savedEpoch, (uint32_t)d->count};
  bool ok = f.write((const uint8_t *)hdr, sizeof(hdr)) == sizeof(hdr) &&
            f.write((const uint8_t *)d->entries, d->count * sizeof(DStarReflector)) == d->count * sizeof(DStarReflector);
  f.close();
  if (!ok) { LittleFS.remove(DSTARDIR_CACHE); addLogMessage(String("[D-Star list]") + " LittleFS full: list not cached"); }
}

// Streams one host file into e[count..cap). Returns the new count, -1 on an HTTP failure.
static int downloadOne(const char *url, DStarReflector *e, int count, int cap) {
  WiFiClientSecure client;
  client.setInsecure();                            // public, read-only list
  HTTPClient http;
  http.begin(client, url);
  http.setUserAgent("esp32-mmdvm-hotspot");
  http.setTimeout(max<uint16_t>(dmrApiTimeout, 8000));
  int code = http.GET();
  lastHttp = code;
  if (code != 200) {
    http.end();
    addLogMessage(String("[D-Star list] Download failed (HTTP ") + code + ") " + url);
    return -1;
  }
  WiFiClient *s = http.getStreamPtr();
  int total = http.getSize();
  char line[128];
  int len = 0, got = 0;
  unsigned long last = millis();
  while ((http.connected() || s->available()) && (total < 0 || got < total) && millis() - last < 8000) {
    int c = s->read();
    if (c < 0) { vTaskDelay(2 / portTICK_PERIOD_MS); continue; }
    got++;
    last = millis();
    if (c == '\n' || c == '\r') {
      line[len] = 0;
      if (len && count < cap && dstarParseHostLine(line, e[count])) count++;
      len = 0;
    } else if (len < (int)sizeof(line) - 1) {
      line[len++] = (char)c;
    }
  }
  if (len) { line[len] = 0; if (count < cap && dstarParseHostLine(line, e[count])) count++; }
  http.end();
  return count;
}

static DStarDirData *download() {
  lastHttp = 0;
  if (!networkUp()) return nullptr;
  int cap = maxEntries();
  DStarReflector *e = (DStarReflector *)psAlloc(cap * sizeof(DStarReflector));
  if (!e) { addLogMessage("[D-Star list] Not enough memory"); return nullptr; }
  int count = 0;
  for (const char *url : DSTARDIR_URLS) {
    int n = downloadOne(url, e, count, cap);
    if (n < 0) { free(e); return nullptr; }       // all or nothing: keep the old list
    count = n;
  }
  if (count == 0) { free(e); addLogMessage("[D-Star list] The lists were empty"); return nullptr; }
  time_t now = time(nullptr);
  DStarDirData *d = finish(e, count, now > 1700000000 ? (uint32_t)now : 0);
  if (d) addLogMessage("[D-Star list] " + String(d->dcsCount) + " DCS/XLX and " + String(d->xrfCount) +
                       " XRF reflectors downloaded");
  return d;
}

// ---- web server task -----------------------------------------------------------------------------
void processDstarDirectory() {
  if (!wantLoad) return;
  wantLoad = false;
  if (!current && !cacheTried) {
    cacheTried = true;
    DStarDirData *d = loadCache();
    if (d) {
      install(d);
      addLogMessage("[D-Star list] " + String(d->count) + " reflectors from the cache");
      time_t now = time(nullptr);
      if (!forceLoad && (!d->savedEpoch || now < 1700000000 || (uint32_t)now - d->savedEpoch < DSTARDIR_MAX_AGE_S)) return;
      if (!forceLoad) addLogMessage("[D-Star list] Cache is older than 7 days: downloading again");
    }
  }
  // CE uses netJobAllowed() here; ours queues list downloads through the quiet gate like the other lists
  if (!dirGateOpen(DIRL_DSTAR)) { wantLoad = true; return; }   // radio busy / low RAM: ask again later
  forceLoad = false;
  DStarDirData *d = download();
  dirGateDone(DIRL_DSTAR, d != nullptr);
  if (d) {
    saveCache(d);
    install(d);
  } else if (current) {
    state = DSD_READY;
  } else {
    state = DSD_FAILED;
  }
}
