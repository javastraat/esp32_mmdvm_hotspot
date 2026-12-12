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
 * system_fcsdir.cpp - FCS room directory (see system_fcsdir.h)
 * Ported from fernandofatech's Community Edition fork (9a98529), all credit to him.
 */
#include "src/system/system_fcsdir.h"
#include "src/system/system_logger.h"
#include "src/system/system_dirgate.h"
#include "src/system/system_eth.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <LittleFS.h>
#include <time.h>

extern uint16_t dmrApiTimeout;

// pistar.uk publishes the xreflector.net room list in the YSFGateway FCSRooms.txt format
// ("FCS00100;Repeater;FCS001 - Repeater;;;"), next to YSF_Hosts.txt
static const char *FCSDIR_URL = "https://www.pistar.uk/downloads/FCS_Hosts.txt";
static const char *FCSDIR_CACHE = "/fcs_rooms.bin";
static const uint32_t FCSDIR_MAGIC = 0x52534346;            // "FCSR"
static const uint32_t FCSDIR_FORMAT = 1;
static const uint32_t FCSDIR_MAX_AGE_S = 7UL * 24 * 3600;

static volatile FcsDirState state = FSD_EMPTY;
static volatile bool wantLoad = false;
static bool cacheTried = false;
static bool forceLoad = false;                     // Refresh button: download even when the cache is new
static FcsDirData *current = nullptr, *previous = nullptr;

static void *psAlloc(size_t n) {
  void *p = ps_malloc(n);
  return p ? p : malloc(n);                        // boards without PSRAM
}

static int maxRooms() { return psramFound() ? 3000 : 400; }   // 32 bytes each

static bool networkUp() { return WiFi.status() == WL_CONNECTED || ethConnected; }

void fcsDirRequest() {
  if (state == FSD_LOADING) return;
  if (!dirGateDue(DIRL_FCS)) return;               // a failed download waits for its next try
  if (state == FSD_READY && current && current->savedEpoch) {
    time_t now = time(nullptr);
    if (now < 1700000000 || (uint32_t)now - current->savedEpoch < FCSDIR_MAX_AGE_S) return;
  } else if (state == FSD_READY) {
    return;
  }
  state = FSD_LOADING;
  wantLoad = true;
}

void fcsDirRefresh() {
  dirGateClearWait(DIRL_FCS);
  forceLoad = true;
  state = FSD_LOADING;
  wantLoad = true;
}

FcsDirState fcsDirState() { return state; }
const FcsDirData *fcsDirData() { return current; }

const FcsRoom *fcsDirFind(uint32_t room) {
  const FcsDirData *d = current;
  if (!d) return nullptr;
  int lo = 0, hi = d->count - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    if (d->rooms[mid].id == room) return &d->rooms[mid];
    if (d->rooms[mid].id < room) lo = mid + 1;
    else hi = mid - 1;
  }
  return nullptr;
}

int fcsDirServerRooms(uint16_t server, int &first) {
  const FcsDirData *d = current;
  first = 0;
  if (!d) return 0;
  int i = 0;
  while (i < d->count && fcsServerOf(d->rooms[i].id) < server) i++;
  first = i;
  while (i < d->count && fcsServerOf(d->rooms[i].id) == server) i++;
  return i - first;
}

static bool containsNoCase(const char *hay, const char *needle) {
  size_t n = strlen(needle);
  if (!n) return true;
  for (const char *h = hay; *h; h++)
    if (!strncasecmp(h, needle, n)) return true;
  return false;
}

int fcsDirSearch(const char *text, const FcsRoom **out, int max) {
  const FcsDirData *d = current;
  if (!d || !text) return 0;
  int n = 0;
  char id[9], name[10];
  for (int i = 0; i < d->count && n < max; i++) {
    const FcsRoom &r = d->rooms[i];
    fcsRoomId(r.id, id);
    fcsRoomName(r.id, name);
    if (containsNoCase(r.name, text) || containsNoCase(id, text) || containsNoCase(name, text) ||
        containsNoCase(name + 3, text))
      out[n++] = &r;
  }
  return n;
}

// ---- building the list ---------------------------------------------------------------------------
static int cmpRoom(const void *a, const void *b) {
  uint32_t x = ((const FcsRoom *)a)->id, y = ((const FcsRoom *)b)->id;
  return x < y ? -1 : x > y ? 1 : 0;
}

static void addServer(FcsDirData *d, uint16_t s, bool named) {
  int i = 0;
  while (i < d->serverCount && d->servers[i] < s) i++;
  if (i < d->serverCount && d->servers[i] == s) { if (named) d->serverRooms[i]++; return; }
  if (d->serverCount >= FCSDIR_MAX_SERVERS) return;
  for (int j = d->serverCount; j > i; j--) { d->servers[j] = d->servers[j - 1]; d->serverRooms[j] = d->serverRooms[j - 1]; }
  d->servers[i] = s;
  d->serverRooms[i] = named ? 1 : 0;
  d->serverCount++;
}

static FcsDirData *finish(FcsRoom *rooms, int count, uint32_t epoch) {
  FcsDirData *d = (FcsDirData *)psAlloc(sizeof(FcsDirData));
  if (!d) { free(rooms); return nullptr; }
  if (count > 1) qsort(rooms, count, sizeof(FcsRoom), cmpRoom);
  d->savedEpoch = epoch;
  d->count = count;
  d->rooms = rooms;
  d->serverCount = 0;
  for (int i = 0; i < FCS_KNOWN_SERVER_COUNT; i++) addServer(d, FCS_KNOWN_SERVERS[i], false);
  for (int i = 0; i < count; i++) addServer(d, fcsServerOf(rooms[i].id), true);
  return d;
}

static void install(FcsDirData *d, FcsDirState st) {
  if (previous) { free(previous->rooms); free(previous); }
  previous = current;                              // a screen may still be drawing from it
  current = d;
  state = st;
}

static FcsDirData *loadCache() {
  File f = LittleFS.open(FCSDIR_CACHE, "r");
  if (!f) return nullptr;
  uint32_t hdr[4];
  FcsDirData *d = nullptr;
  if (f.read((uint8_t *)hdr, sizeof(hdr)) == sizeof(hdr) && hdr[0] == FCSDIR_MAGIC && hdr[1] == FCSDIR_FORMAT &&
      hdr[3] > 0 && (int)hdr[3] <= maxRooms()) {
    FcsRoom *r = (FcsRoom *)psAlloc(hdr[3] * sizeof(FcsRoom));
    if (r && f.read((uint8_t *)r, hdr[3] * sizeof(FcsRoom)) == hdr[3] * sizeof(FcsRoom))
      d = finish(r, hdr[3], hdr[2]);
    else free(r);
  }
  f.close();
  return d;
}

static void saveCache(const FcsDirData *d) {
  // Same guard as the YSF list: never fill a small LittleFS (192 KB boards) with this cache
  size_t need = 16 + (size_t)d->count * sizeof(FcsRoom);
  LittleFS.remove(FCSDIR_CACHE);
  if (LittleFS.totalBytes() - LittleFS.usedBytes() < need + 32768) {
    addLogMessage(String("[FCS list]") + " Not cached: little LittleFS space (downloaded again when needed)");
    return;
  }
  File f = LittleFS.open(FCSDIR_CACHE, "w");
  if (!f) return;
  uint32_t hdr[4] = {FCSDIR_MAGIC, FCSDIR_FORMAT, d->savedEpoch, (uint32_t)d->count};
  bool ok = f.write((const uint8_t *)hdr, sizeof(hdr)) == sizeof(hdr) &&
            f.write((const uint8_t *)d->rooms, d->count * sizeof(FcsRoom)) == d->count * sizeof(FcsRoom);
  f.close();
  if (!ok) { LittleFS.remove(FCSDIR_CACHE); addLogMessage(String("[FCS list]") + " LittleFS full: list not cached"); }
}

static FcsDirData *download() {
  if (!networkUp()) return nullptr;
  int cap = maxRooms();
  FcsRoom *rooms = (FcsRoom *)psAlloc(cap * sizeof(FcsRoom));
  if (!rooms) { addLogMessage("[FCS list] Not enough memory"); return nullptr; }
  WiFiClientSecure client;
  client.setInsecure();                            // public, read-only list
  HTTPClient http;
  http.begin(client, FCSDIR_URL);
  http.setUserAgent("esp32-mmdvm-hotspot");
  http.setTimeout(max<uint16_t>(dmrApiTimeout, 8000));
  int code = http.GET();
  if (code != 200) {
    http.end();
    free(rooms);
    addLogMessage("[FCS list] Download failed (HTTP " + String(code) + "), using the built-in server list");
    return nullptr;
  }
  WiFiClient *s = http.getStreamPtr();
  int total = http.getSize();
  char line[96];
  int len = 0, count = 0, got = 0;
  FcsRoom r;
  unsigned long last = millis();
  while ((http.connected() || s->available()) && (total < 0 || got < total) && millis() - last < 8000) {
    int c = s->read();
    if (c < 0) { vTaskDelay(2 / portTICK_PERIOD_MS); continue; }
    got++;
    last = millis();
    if (c == '\n') {
      line[len] = 0;
      if (count < cap && fcsParseHostLine(line, r) && fcsRoomHasName(r.name)) rooms[count++] = r;
      len = 0;
    } else if (len < (int)sizeof(line) - 1) {
      line[len++] = (char)c;
    }
  }
  if (len) { line[len] = 0; if (count < cap && fcsParseHostLine(line, r) && fcsRoomHasName(r.name)) rooms[count++] = r; }
  http.end();
  if (count == 0) { free(rooms); addLogMessage("[FCS list] The list was empty, using the built-in server list"); return nullptr; }
  time_t now = time(nullptr);
  FcsDirData *d = finish(rooms, count, now > 1700000000 ? (uint32_t)now : 0);
  if (d) addLogMessage("[FCS list] " + String(count) + " named rooms downloaded");
  return d;
}

// ---- web server task -----------------------------------------------------------------------------
void processFcsDirectory() {
  if (!wantLoad) return;
  wantLoad = false;
  if (!current && !cacheTried) {
    cacheTried = true;
    FcsDirData *d = loadCache();
    if (d) {
      install(d, FSD_READY);
      addLogMessage("[FCS list] " + String(d->count) + " rooms from the cache");
      time_t now = time(nullptr);
      if (!forceLoad && (!d->savedEpoch || now < 1700000000 || (uint32_t)now - d->savedEpoch < FCSDIR_MAX_AGE_S)) return;
    }
  }
  if (!dirGateOpen(DIRL_FCS)) { wantLoad = true; return; }   // radio busy / low RAM: ask again later
  forceLoad = false;
  FcsDirData *d = download();
  dirGateDone(DIRL_FCS, d != nullptr);
  if (d) {
    saveCache(d);
    install(d, FSD_READY);
  } else if (current) {
    state = current->count ? FSD_READY : FSD_FAILED;
  } else {
    // Fallback: the built-in servers, no room names. Any room can still be typed.
    FcsDirData *fb = finish(nullptr, 0, 0);
    if (fb) install(fb, FSD_FAILED);
    else state = FSD_FAILED;
  }
}
