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
 * system_ysfdir.cpp - YSF reflector directory and caller name lookup (see system_ysfdir.h)
 * Written by Fernando (fernandofatech) for this project (multi-mode core and YSF reflectors, PR #12),
 * all credit to him.
 */
#include "src/system/system_ysfdir.h"
#include "src/system/system_logger.h"
#include "src/system/system_dirgate.h"
#include "src/system/system_eth.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <LittleFS.h>
#include <ArduinoJson.h>
#include <time.h>

extern uint16_t dmrApiTimeout;

// pistar.uk mirrors the official YSF reflector registry in the YSFGateway host file format
static const char *YSFDIR_URL = "https://www.pistar.uk/downloads/YSF_Hosts.txt";
static const char *YSFDIR_CACHE = "/ysf_hosts.bin";
static const uint32_t YSFDIR_MAGIC = 0x48465359;            // "YSFH"
static const uint32_t YSFDIR_FORMAT = 2;    // v2 adds savedRemoteSize (size-check before re-download)
static const uint32_t YSFDIR_MAX_AGE_S = 7UL * 24 * 3600;

static volatile YsfDirState state = YSD_EMPTY;
static volatile bool wantLoad = false;
static bool cacheTried = false;
static bool forceLoad = false;                     // Refresh button: download even when the cache is new
static int lastHttp = 0;
static YsfDirData *current = nullptr, *previous = nullptr;

static void *psAlloc(size_t n) {
  void *p = ps_malloc(n);
  return p ? p : malloc(n);                        // boards without PSRAM
}

static int maxEntries() { return psramFound() ? 4000 : 400; }   // ~90 bytes each

static bool networkUp() { return WiFi.status() == WL_CONNECTED || ethConnected; }

void ysfDirRequest() {
  if (state == YSD_LOADING) return;
  if (!dirGateDue(DIRL_YSF)) return;               // a failed download waits for its next try
  if (state == YSD_READY && current && current->savedEpoch) {
    time_t now = time(nullptr);
    if (now < 1700000000 || (uint32_t)now - current->savedEpoch < YSFDIR_MAX_AGE_S) return;
  } else if (state == YSD_READY) {
    return;
  }
  state = YSD_LOADING;
  wantLoad = true;
}

void ysfDirRefresh() {
  dirGateClearWait(DIRL_YSF);
  forceLoad = true;
  state = YSD_LOADING;
  wantLoad = true;
}

YsfDirState ysfDirState() { return state; }
int ysfDirHttpCode() { return lastHttp; }
const YsfDirData *ysfDirData() { return current; }

const YsfReflector *ysfDirFind(uint32_t id) {
  const YsfDirData *d = current;
  if (!d) return nullptr;
  for (int i = 0; i < d->count; i++) if (d->entries[i].id == id) return &d->entries[i];
  return nullptr;
}

const YsfReflector *ysfDirFindName(const char *name) {
  const YsfDirData *d = current;
  if (!d || !name) return nullptr;
  for (int i = 0; i < d->count; i++) if (!strcasecmp(d->entries[i].name, name)) return &d->entries[i];
  return nullptr;
}

bool ysfDirInGroup(const YsfReflector &r, const char *cc) {
  char p[4];
  ysfCountryPrefix(r.name, p);
  return strcasecmp(p, cc ? cc : "") == 0;
}

static bool containsNoCase(const char *hay, const char *needle) {
  size_t n = strlen(needle);
  if (!n) return true;
  for (const char *h = hay; *h; h++)
    if (!strncasecmp(h, needle, n)) return true;
  return false;
}

int ysfDirSearch(const char *text, const YsfReflector **out, int max) {
  const YsfDirData *d = current;
  if (!d || !text) return 0;
  int n = 0;
  char num[8];
  for (int i = 0; i < d->count && n < max; i++) {
    const YsfReflector &r = d->entries[i];
    snprintf(num, sizeof(num), "%05lu", (unsigned long)r.id);
    if (containsNoCase(r.name, text) || containsNoCase(r.desc, text) || strstr(num, text)) out[n++] = &r;
  }
  return n;
}

// ---- building the list ---------------------------------------------------------------------------
static int cmpName(const void *a, const void *b) {
  return strcasecmp(((const YsfReflector *)a)->name, ((const YsfReflector *)b)->name);
}

static void buildGroups(YsfDirData *d) {
  d->groupCount = 0;
  int other = 0;
  for (int i = 0; i < d->count; i++) {
    char cc[4];
    if (!ysfCountryPrefix(d->entries[i].name, cc)) { other++; continue; }
    int g = 0;
    while (g < d->groupCount && strcmp(d->groups[g].cc, cc)) g++;
    if (g == d->groupCount) {
      if (g >= YSFDIR_MAX_GROUPS - 1) { other++; continue; }
      memcpy(d->groups[g].cc, cc, 3);
      d->groups[g].count = 0;
      d->groupCount++;
    }
    d->groups[g].count++;
  }
  qsort(d->groups, d->groupCount, sizeof(YsfGroup),
        [](const void *a, const void *b) { return strcmp(((const YsfGroup *)a)->cc, ((const YsfGroup *)b)->cc); });
  if (other) {
    d->groups[d->groupCount].cc[0] = 0;
    d->groups[d->groupCount].count = other;
    d->groupCount++;
  }
}

static YsfDirData *finish(YsfReflector *e, int count, uint32_t epoch, uint32_t remoteSize) {
  YsfDirData *d = (YsfDirData *)psAlloc(sizeof(YsfDirData));
  if (!d) { free(e); return nullptr; }
  qsort(e, count, sizeof(YsfReflector), cmpName);
  d->savedEpoch = epoch;
  d->savedRemoteSize = remoteSize;
  d->count = count;
  d->entries = e;
  buildGroups(d);
  return d;
}

// Cheap check before a full re-download: HEAD request, just the Content-Length. -1 = could not tell
// (no network, no Content-Length header, timeout, ...) - the caller falls back to a real download.
static long headCheckSize(const char *url) {
  if (!networkUp()) return -1;
  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.begin(client, url);
  http.setUserAgent("esp32-mmdvm-hotspot");
  http.setTimeout(max<uint16_t>(dmrApiTimeout, 8000));
  int code = http.sendRequest("HEAD");
  long size = (code > 0) ? http.getSize() : -1;
  http.end();
  return size;
}

static void install(YsfDirData *d) {
  if (previous) { free(previous->entries); free(previous); }
  previous = current;                              // a screen may still be drawing from it
  current = d;
  state = YSD_READY;
}

static YsfDirData *loadCache() {
  File f = LittleFS.open(YSFDIR_CACHE, "r");
  if (!f) return nullptr;
  uint32_t hdr[5];
  YsfDirData *d = nullptr;
  if (f.read((uint8_t *)hdr, sizeof(hdr)) == sizeof(hdr) && hdr[0] == YSFDIR_MAGIC && hdr[1] == YSFDIR_FORMAT &&
      hdr[3] > 0 && (int)hdr[3] <= maxEntries()) {
    YsfReflector *e = (YsfReflector *)psAlloc(hdr[3] * sizeof(YsfReflector));
    if (e && f.read((uint8_t *)e, hdr[3] * sizeof(YsfReflector)) == hdr[3] * sizeof(YsfReflector))
      d = finish(e, hdr[3], hdr[2], hdr[4]);
    else free(e);
  }
  f.close();
  return d;
}

static void saveCache(const YsfDirData *d) {
  // Only when it fits with room to spare: boards with a small LittleFS (eth-elite) would otherwise
  // fill it with a cut file (call history and snapshots need the space)
  size_t need = 20 + (size_t)d->count * sizeof(YsfReflector);
  LittleFS.remove(YSFDIR_CACHE);
  if (LittleFS.totalBytes() - LittleFS.usedBytes() < need + 32768) {
    addLogMessage(String("[YSF list]") + " Not cached: little LittleFS space (downloaded again when needed)");
    return;
  }
  File f = LittleFS.open(YSFDIR_CACHE, "w");
  if (!f) return;
  uint32_t hdr[5] = {YSFDIR_MAGIC, YSFDIR_FORMAT, d->savedEpoch, (uint32_t)d->count, d->savedRemoteSize};
  bool ok = f.write((const uint8_t *)hdr, sizeof(hdr)) == sizeof(hdr) &&
            f.write((const uint8_t *)d->entries, d->count * sizeof(YsfReflector)) == d->count * sizeof(YsfReflector);
  f.close();
  if (!ok) { LittleFS.remove(YSFDIR_CACHE); addLogMessage(String("[YSF list]") + " LittleFS full: list not cached"); }
}

static YsfDirData *download() {
  lastHttp = 0;
  if (!networkUp()) return nullptr;
  int cap = maxEntries();
  YsfReflector *e = (YsfReflector *)psAlloc(cap * sizeof(YsfReflector));
  if (!e) { addLogMessage("[YSF list] Not enough memory"); return nullptr; }
  WiFiClientSecure client;
  client.setInsecure();                            // public, read-only list
  HTTPClient http;
  http.begin(client, YSFDIR_URL);
  http.setUserAgent("esp32-mmdvm-hotspot");
  http.setTimeout(max<uint16_t>(dmrApiTimeout, 8000));
  int code = http.GET();
  lastHttp = code;
  if (code != 200) {
    http.end();
    free(e);
    addLogMessage("[YSF list] Download failed (HTTP " + String(code) + ")");
    return nullptr;
  }
  WiFiClient *s = http.getStreamPtr();
  int total = http.getSize();                      // -1 = chunked / unknown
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
      if (count < cap && ysfParseHostLine(line, e[count])) count++;
      len = 0;
    } else if (len < (int)sizeof(line) - 1) {
      line[len++] = (char)c;
    }
  }
  if (len) { line[len] = 0; if (count < cap && ysfParseHostLine(line, e[count])) count++; }
  http.end();
  if (count == 0) { free(e); addLogMessage("[YSF list] The list was empty"); return nullptr; }
  time_t now = time(nullptr);
  YsfDirData *d = finish(e, count, now > 1700000000 ? (uint32_t)now : 0, total > 0 ? (uint32_t)total : 0);
  if (d) addLogMessage("[YSF list] " + String(count) + " reflectors downloaded");
  return d;
}

// ---- caller names (radioid.net by callsign) ---------------------------------------------------------
struct NameEntry { char call[11]; char name[24]; char city[24]; char country[24]; uint8_t st; uint32_t used; uint32_t dmrId; };
enum : uint8_t { NE_FREE, NE_WANTED, NE_FOUND, NE_NONE };
static const int NAME_SLOTS = 24;
static NameEntry *names = nullptr;                // PSRAM, made at the first request
static portMUX_TYPE nameMux = portMUX_INITIALIZER_UNLOCKED;
static uint32_t nameTick = 0;

void ysfNameRequest(const char *callsign) {
  char base[11];
  if (!ysfBaseCallsign(callsign, base, sizeof(base))) return;
  if (!names) {
    NameEntry *n = (NameEntry *)psAlloc(NAME_SLOTS * sizeof(NameEntry));
    if (!n) return;
    memset(n, 0, NAME_SLOTS * sizeof(NameEntry));
    names = n;
  }
  portENTER_CRITICAL(&nameMux);
  int freeSlot = -1, oldest = 0;
  for (int i = 0; i < NAME_SLOTS; i++) {
    if (names[i].st != NE_FREE && !strcmp(names[i].call, base)) { names[i].used = ++nameTick; portEXIT_CRITICAL(&nameMux); return; }
    if (names[i].st == NE_FREE && freeSlot < 0) freeSlot = i;
    if (names[i].used < names[oldest].used) oldest = i;
  }
  int i = freeSlot >= 0 ? freeSlot : oldest;
  memset(&names[i], 0, sizeof(NameEntry));
  strlcpy(names[i].call, base, sizeof(names[i].call));
  names[i].st = NE_WANTED;
  names[i].used = ++nameTick;
  portEXIT_CRITICAL(&nameMux);
}

bool ysfNameLookup(const char *callsign, String &name, String &city, String &country) {
  char base[11];
  if (!names || !ysfBaseCallsign(callsign, base, sizeof(base))) return false;
  NameEntry copy;
  bool found = false;
  portENTER_CRITICAL(&nameMux);
  for (int i = 0; i < NAME_SLOTS; i++)
    if (names[i].st == NE_FOUND && !strcmp(names[i].call, base)) { copy = names[i]; found = true; break; }
  portEXIT_CRITICAL(&nameMux);
  if (!found) return false;
  name = copy.name;
  city = copy.city;
  country = copy.country;
  return true;
}

// DMR ID of a callsign from the same lookup (0 = not known yet / none). DMR > YSF: the ID a YSF caller
// gets on the DMR radio.
uint32_t ysfDmrIdLookup(const char *callsign) {
  char base[11];
  if (!names || !ysfBaseCallsign(callsign, base, sizeof(base))) return 0;
  uint32_t id = 0;
  portENTER_CRITICAL(&nameMux);
  for (int i = 0; i < NAME_SLOTS; i++)
    if (names[i].st == NE_FOUND && !strcmp(names[i].call, base)) { id = names[i].dmrId; break; }
  portEXIT_CRITICAL(&nameMux);
  return id;
}

static void lookupOneName() {
  char call[11] = {0};
  if (!names) return;
  portENTER_CRITICAL(&nameMux);
  for (int i = 0; i < NAME_SLOTS; i++)
    if (names[i].st == NE_WANTED) { strlcpy(call, names[i].call, sizeof(call)); break; }
  portEXIT_CRITICAL(&nameMux);
  if (!call[0] || !networkUp()) return;
  WiFiClientSecure client;
  client.setInsecure();                            // public lookup, same as the DMR user lookup
  HTTPClient http;
  http.begin(client, String("https://radioid.net/api/dmr/user/?callsign=") + call);
  http.setTimeout(max<uint16_t>(dmrApiTimeout, 5000));
  int code = http.GET();
  NameEntry res;
  memset(&res, 0, sizeof(res));
  res.st = NE_NONE;
  if (code == 200) {
    JsonDocument filter;
    filter["results"][0]["fname"] = true;
    filter["results"][0]["id"] = true;
    filter["results"][0]["city"] = true;
    filter["results"][0]["country"] = true;
    JsonDocument doc;
    if (!deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter))) {
      JsonObject r = doc["results"][0];
      if (!r.isNull()) {
        strlcpy(res.name, r["fname"] | "", sizeof(res.name));
        strlcpy(res.city, r["city"] | "", sizeof(res.city));
        strlcpy(res.country, r["country"] | "", sizeof(res.country));
        res.dmrId = r["id"] | 0u;
        if (res.name[0]) res.st = NE_FOUND;
      }
    }
  }
  http.end();
  portENTER_CRITICAL(&nameMux);
  for (int i = 0; i < NAME_SLOTS; i++)
    if (names[i].st == NE_WANTED && !strcmp(names[i].call, call)) {
      // a failed request (no answer) is not retried for this callsign until it drops out of the cache
      memcpy(names[i].name, res.name, sizeof(res.name));
      memcpy(names[i].city, res.city, sizeof(res.city));
      memcpy(names[i].country, res.country, sizeof(res.country));
      names[i].dmrId = res.dmrId;
      names[i].st = res.st;
      break;
    }
  portEXIT_CRITICAL(&nameMux);
}

// ---- web server task -----------------------------------------------------------------------------
void processYsfDirectory() {
  lookupOneName();
  if (!wantLoad) return;
  wantLoad = false;
  if (!current && !cacheTried) {
    cacheTried = true;
    YsfDirData *d = loadCache();
    if (d) {
      install(d);
      addLogMessage("[YSF list] " + String(d->count) + " reflectors from the cache");
      time_t now = time(nullptr);
      if (!forceLoad && (!d->savedEpoch || now < 1700000000 || (uint32_t)now - d->savedEpoch < YSFDIR_MAX_AGE_S)) return;
      addLogMessage(forceLoad ? "[YSF list] Refresh asked: checking for a new one" : "[YSF list] Cache is older than 7 days: checking for a new one");
    }
  }
  if (!dirGateOpen(DIRL_YSF)) { wantLoad = true; return; }   // radio busy / low RAM: ask again later
  forceLoad = false;
  // Older than 7 days, but still have a list in RAM: a HEAD request is far cheaper than the full
  // file, skip the re-download when the source hasn't actually changed size.
  if (current && current->savedRemoteSize) {
    long size = headCheckSize(YSFDIR_URL);
    if (size > 0 && (uint32_t)size == current->savedRemoteSize) {
      current->savedEpoch = (uint32_t)time(nullptr);
      saveCache(current);
      addLogMessage("[YSF list] Unchanged (" + String(size) + " bytes) - kept the cached list");
      state = YSD_READY;
      dirGateDone(DIRL_YSF, true);
      return;
    }
  }
  YsfDirData *d = download();
  dirGateDone(DIRL_YSF, d != nullptr);
  if (d) {
    saveCache(d);
    install(d);
  } else if (current) {
    state = YSD_READY;
  } else {
    state = YSD_FAILED;
  }
}
