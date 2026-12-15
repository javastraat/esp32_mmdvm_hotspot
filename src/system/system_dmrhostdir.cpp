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
 * system_dmrhostdir.cpp - DMR master list (see system_dmrhostdir.h). Download, cache and fallback work
 * the same way as the FCS room list (system_fcsdir.cpp, from fernandofatech's Community Edition fork).
 */
#include "src/system/system_dmrhostdir.h"
#include "src/system/dmrhost_logic.h"
#include "src/system/system_logger.h"
#include "src/system/system_dirgate.h"
#include "src/system/system_eth.h"
#include "src/services/system_espnow.h"   // espnowDmrNetworkName(): the network of a UniversalMesh sender
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <LittleFS.h>
#include <time.h>
#include <algorithm>

extern uint16_t dmrApiTimeout;

static const char *DMRHOST_URL = "https://www.pistar.uk/downloads/DMR_Hosts.txt";
static const char *DMRHOST_CACHE = "/dmr_hosts.bin";
static const uint32_t DMRHOST_MAGIC = 0x54534844;           // "DHST"
static const uint32_t DMRHOST_FORMAT = 1;
static const uint32_t DMRHOST_MAX_AGE_S = 7UL * 24 * 3600;

struct DmrHostDirData {
  uint32_t savedEpoch;
  int count;
  DmrHostEntry *entries;
  BMServer *view;                                  // the same servers as BMServer, for the web form
};

static volatile bool wantLoad = false, loading = false;
static bool cacheTried = false;
static bool forceLoad = false;                     // Refresh button: download even when the cache is new
static DmrHostDirData *current = nullptr, *previous = nullptr;

static void *psAlloc(size_t n) {
  void *p = ps_malloc(n);
  return p ? p : malloc(n);                        // boards without PSRAM
}

static int maxHosts() { return psramFound() ? 800 : 120; }   // 128 bytes each (about 350 in the file)

static bool networkUp() { return WiFi.status() == WL_CONNECTED || ethConnected; }

void dmrHostDirRequest() {
  if (loading || wantLoad) return;
  if (!dirGateDue(DIRL_DMRHOST)) return;           // a failed download waits for its next try
  if (current) {
    time_t now = time(nullptr);
    if (!current->savedEpoch || now < 1700000000 || (uint32_t)now - current->savedEpoch < DMRHOST_MAX_AGE_S) return;
  }
  wantLoad = true;
}

void dmrHostDirRefresh() {
  dirGateClearWait(DIRL_DMRHOST);
  forceLoad = true;
  wantLoad = true;
}

bool dmrHostDirRunning() { return loading || wantLoad; }
uint32_t dmrHostDirSavedEpoch() { const DmrHostDirData *d = current; return d ? d->savedEpoch : 0; }

bool dmrHostDirLoaded() { return current != nullptr; }

const BMServer *dmrServerList(int &count) {
  const DmrHostDirData *d = current;
  if (d && d->count) { count = d->count; return d->view; }
  count = bmServerCount;
  return bmServers;
}

const BMServer *dmrServerFind(const String &host) {
  int n;
  const BMServer *list = dmrServerList(n);
  for (int i = 0; i < n; i++)
    if (host.equalsIgnoreCase(list[i].address)) return &list[i];
  return findKnownServer(host);                    // a built-in one that is not in the file
}

String dmrNetworkName() {
  extern String dmrServer;
  extern bool dmrServerEspNow;
  extern bool dmrXlxActive();
  if (dmrServerEspNow) {
#if ESPNOW_SENDER
    return espnowDmrNetworkName();                  // told by the sender at the start of every call
#else
    return "";
#endif
  }
  if (dmrXlxActive()) return "";
  const BMServer *s = dmrServerFind(dmrServer);
  if (s) return s->network;
  String h = dmrServer;
  h.toLowerCase();
  return h.indexOf("brandmeister") >= 0 ? "BrandMeister" : "";
}

bool dmrNetworkIsBrandMeister() { return dmrNetworkName() == "BrandMeister"; }

// ---- building the list ---------------------------------------------------------------------------
static void freeData(DmrHostDirData *d) {
  if (!d) return;
  free(d->entries);
  free(d->view);
  free(d);
}

static DmrHostDirData *finish(DmrHostEntry *e, int count, uint32_t epoch, bool sort) {
  DmrHostDirData *d = (DmrHostDirData *)psAlloc(sizeof(DmrHostDirData));
  BMServer *view = (BMServer *)psAlloc(count * sizeof(BMServer));
  if (!d || !view) { free(d); free(view); free(e); return nullptr; }
  // Grouped by network, the file's order inside a group (BrandMeister masters by number)
  if (sort) std::stable_sort(e, e + count, [](const DmrHostEntry &a, const DmrHostEntry &b) { return a.group < b.group; });
  for (int i = 0; i < count; i++)
    view[i] = {e[i].host, e[i].name, e[i].network, e[i].port, e[i].password[0] ? e[i].password : nullptr};
  d->savedEpoch = epoch;
  d->count = count;
  d->entries = e;
  d->view = view;
  return d;
}

static void install(DmrHostDirData *d) {
  freeData(previous);
  previous = current;                              // a page may still be rendering from it
  current = d;
}

static DmrHostDirData *loadCache() {
  File f = LittleFS.open(DMRHOST_CACHE, "r");
  if (!f) return nullptr;
  uint32_t hdr[4];
  DmrHostDirData *d = nullptr;
  if (f.read((uint8_t *)hdr, sizeof(hdr)) == sizeof(hdr) && hdr[0] == DMRHOST_MAGIC && hdr[1] == DMRHOST_FORMAT &&
      hdr[3] > 0 && (int)hdr[3] <= maxHosts()) {
    DmrHostEntry *e = (DmrHostEntry *)psAlloc(hdr[3] * sizeof(DmrHostEntry));
    if (e && f.read((uint8_t *)e, hdr[3] * sizeof(DmrHostEntry)) == hdr[3] * sizeof(DmrHostEntry))
      d = finish(e, hdr[3], hdr[2], false);        // saved already sorted
    else free(e);
  }
  f.close();
  return d;
}

static void saveCache(const DmrHostDirData *d) {
  // Same guard as the other lists: never fill a small LittleFS (192 KB boards) with this cache
  size_t need = 16 + (size_t)d->count * sizeof(DmrHostEntry);
  LittleFS.remove(DMRHOST_CACHE);
  if (LittleFS.totalBytes() - LittleFS.usedBytes() < need + 32768) {
    addLogMessage("[DMR list] Not cached: little LittleFS space (downloaded again when needed)");
    return;
  }
  File f = LittleFS.open(DMRHOST_CACHE, "w");
  if (!f) return;
  uint32_t hdr[4] = {DMRHOST_MAGIC, DMRHOST_FORMAT, d->savedEpoch, (uint32_t)d->count};
  bool ok = f.write((const uint8_t *)hdr, sizeof(hdr)) == sizeof(hdr) &&
            f.write((const uint8_t *)d->entries, d->count * sizeof(DmrHostEntry)) == d->count * sizeof(DmrHostEntry);
  f.close();
  if (!ok) { LittleFS.remove(DMRHOST_CACHE); addLogMessage("[DMR list] LittleFS full: list not cached"); }
}

static DmrHostDirData *download() {
  if (!networkUp()) return nullptr;
  int cap = maxHosts();
  DmrHostEntry *e = (DmrHostEntry *)psAlloc(cap * sizeof(DmrHostEntry));
  if (!e) { addLogMessage("[DMR list] Not enough memory"); return nullptr; }
  WiFiClientSecure client;
  client.setInsecure();                            // public, read-only list
  HTTPClient http;
  http.begin(client, DMRHOST_URL);
  http.setUserAgent("esp32-mmdvm-hotspot");
  http.setTimeout(max<uint16_t>(dmrApiTimeout, 8000));
  int code = http.GET();
  if (code != 200) {
    http.end();
    free(e);
    addLogMessage("[DMR list] Download failed (HTTP " + String(code) + "), using the built-in server list");
    return nullptr;
  }
  WiFiClient *s = http.getStreamPtr();
  int total = http.getSize();
  char line[160];
  int len = 0, count = 0, got = 0;
  unsigned long last = millis();
  while ((http.connected() || s->available()) && (total < 0 || got < total) && millis() - last < 8000) {
    int c = s->read();
    if (c < 0) { vTaskDelay(2 / portTICK_PERIOD_MS); continue; }
    got++;
    last = millis();
    if (c == '\n') {
      line[len] = 0;
      if (count < cap && dmrParseHostLine(line, e[count])) count++;
      len = 0;
    } else if (len < (int)sizeof(line) - 1) {
      line[len++] = (char)c;
    }
  }
  if (len) { line[len] = 0; if (count < cap && dmrParseHostLine(line, e[count])) count++; }
  http.end();
  if (count == 0) { free(e); addLogMessage("[DMR list] The list was empty, using the built-in server list"); return nullptr; }
  time_t now = time(nullptr);
  DmrHostDirData *d = finish(e, count, now > 1700000000 ? (uint32_t)now : 0, true);
  if (d) addLogMessage("[DMR list] " + String(count) + " DMR masters downloaded");
  return d;
}

// ---- web server task -----------------------------------------------------------------------------
void processDmrHostDirectory() {
  if (!wantLoad) return;
  wantLoad = false;
  loading = true;
  if (!current && !cacheTried) {
    cacheTried = true;
    DmrHostDirData *d = loadCache();
    if (d) {
      install(d);
      addLogMessage("[DMR list] " + String(d->count) + " DMR masters from the cache");
      time_t now = time(nullptr);
      if (!forceLoad && (!d->savedEpoch || now < 1700000000 || (uint32_t)now - d->savedEpoch < DMRHOST_MAX_AGE_S)) { loading = false; return; }
    }
  }
  if (!dirGateOpen(DIRL_DMRHOST)) { loading = false; wantLoad = true; return; }   // radio busy / low RAM: later
  forceLoad = false;
  DmrHostDirData *d = download();
  dirGateDone(DIRL_DMRHOST, d != nullptr);
  if (d) {
    saveCache(d);
    install(d);
  }                                                // failed: the built-in list (or the cached one) stays
  loading = false;
}
