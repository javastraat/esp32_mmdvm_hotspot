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
 * system_p25nxdndir.cpp - P25 / NXDN reflector lists and NXDN names (see system_p25nxdndir.h)
 * Ported from fernandofatech's Community Edition fork (9a98529), all credit to him.
 */
#include "src/system/system_p25nxdndir.h"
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

static const uint32_t TGDIR_FORMAT = 1;
static const uint32_t TGDIR_MAX_AGE_S = 7UL * 24 * 3600;
static const int TGDIR_MAX = 2000;                 // ~56 bytes each; the lists have ~500

struct DirSlot {
  const char *tag;
  const char *url;
  const char *cache;
  uint32_t magic;
  volatile RefDirState state;
  volatile bool wantLoad;
  bool cacheTried;
  int lastHttp;
  RefDirData *current, *previous;
  bool forceLoad;                                  // Refresh button: download even when the cache is new
};

static DirSlot slots[2] = {
  {"P25", "https://www.pistar.uk/downloads/P25_Hosts.txt", "/p25_hosts.bin", 0x48353250, RFD_EMPTY, false, false, 0, nullptr, nullptr},
  {"NXDN", "https://www.pistar.uk/downloads/NXDN_Hosts.txt", "/nxdn_hosts.bin", 0x4E445848, RFD_EMPTY, false, false, 0, nullptr, nullptr},
};

static void *psAlloc(size_t n) {
  void *p = ps_malloc(n);
  return p ? p : malloc(n);                        // boards without PSRAM
}

static int maxEntries() { return psramFound() ? TGDIR_MAX : 700; }
static bool networkUp() { return WiFi.status() == WL_CONNECTED || ethConnected; }

static DirList gateId(const DirSlot &s) { return &s == &slots[RFD_P25] ? DIRL_P25 : DIRL_NXDN; }

void refDirRequest(RefDirKind k) {
  DirSlot &s = slots[k];
  if (s.state == RFD_LOADING) return;
  if (!dirGateDue(gateId(s))) return;              // a failed download waits for its next try
  if (s.state == RFD_READY && s.current && s.current->savedEpoch) {
    time_t now = time(nullptr);
    if (now < 1700000000 || (uint32_t)now - s.current->savedEpoch < TGDIR_MAX_AGE_S) return;
  } else if (s.state == RFD_READY) {
    return;
  }
  s.state = RFD_LOADING;
  s.wantLoad = true;
}

void refDirRefresh(RefDirKind k) {
  DirSlot &s = slots[k];
  dirGateClearWait(gateId(s));
  s.forceLoad = true;
  s.state = RFD_LOADING;
  s.wantLoad = true;
}

RefDirState refDirState(RefDirKind k) { return slots[k].state; }
int refDirHttpCode(RefDirKind k) { return slots[k].lastHttp; }
const RefDirData *refDirData(RefDirKind k) { return slots[k].current; }

const TgReflector *refDirFind(RefDirKind k, uint32_t id) {
  const RefDirData *d = slots[k].current;
  if (!d) return nullptr;
  int lo = 0, hi = d->count - 1;                   // sorted by number
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    if (d->entries[mid].id == id) return &d->entries[mid];
    if (d->entries[mid].id < id) lo = mid + 1; else hi = mid - 1;
  }
  return nullptr;
}

int refDirSearch(RefDirKind k, const char *text, const TgReflector **out, int max) {
  const RefDirData *d = slots[k].current;
  if (!d || !text) return 0;
  int n = 0;
  char num[8];
  for (int i = 0; i < d->count && n < max; i++) {
    const TgReflector &r = d->entries[i];
    snprintf(num, sizeof(num), "%lu", (unsigned long)r.id);
    if (strstr(num, text) || strcasestr(r.host, text)) out[n++] = &r;
  }
  return n;
}

static int cmpId(const void *a, const void *b) {
  uint32_t x = ((const TgReflector *)a)->id, y = ((const TgReflector *)b)->id;
  return x < y ? -1 : x > y ? 1 : 0;
}

static RefDirData *finish(TgReflector *e, int count, uint32_t epoch) {
  RefDirData *d = (RefDirData *)psAlloc(sizeof(RefDirData));
  if (!d) { free(e); return nullptr; }
  qsort(e, count, sizeof(TgReflector), cmpId);
  d->savedEpoch = epoch;
  d->count = count;
  d->entries = e;
  return d;
}

static void install(DirSlot &s, RefDirData *d) {
  if (s.previous) { free(s.previous->entries); free(s.previous); }
  s.previous = s.current;                          // a screen may still be drawing from it
  s.current = d;
  s.state = RFD_READY;
}

static RefDirData *loadCache(DirSlot &s) {
  File f = LittleFS.open(s.cache, "r");
  if (!f) return nullptr;
  uint32_t hdr[4];
  RefDirData *d = nullptr;
  if (f.read((uint8_t *)hdr, sizeof(hdr)) == sizeof(hdr) && hdr[0] == s.magic && hdr[1] == TGDIR_FORMAT &&
      hdr[3] > 0 && (int)hdr[3] <= maxEntries()) {
    TgReflector *e = (TgReflector *)psAlloc(hdr[3] * sizeof(TgReflector));
    if (e && f.read((uint8_t *)e, hdr[3] * sizeof(TgReflector)) == hdr[3] * sizeof(TgReflector))
      d = finish(e, hdr[3], hdr[2]);
    else free(e);
  }
  f.close();
  return d;
}

static void saveCache(DirSlot &s, const RefDirData *d) {
  // Only when it fits with room to spare: boards with a 192 KB LittleFS (eth-elite, T-Watch) would
  // otherwise fill it with a cut file (profiles, call history and snapshots need the space)
  size_t need = 16 + (size_t)d->count * sizeof(TgReflector);
  LittleFS.remove(s.cache);
  if (LittleFS.totalBytes() - LittleFS.usedBytes() < need + 32768) {
    addLogMessage((String("[") + s.tag + " list]") + " Not cached: little LittleFS space (downloaded again when needed)");
    return;
  }
  File f = LittleFS.open(s.cache, "w");
  if (!f) return;
  uint32_t hdr[4] = {s.magic, TGDIR_FORMAT, d->savedEpoch, (uint32_t)d->count};
  bool ok = f.write((const uint8_t *)hdr, sizeof(hdr)) == sizeof(hdr) &&
            f.write((const uint8_t *)d->entries, d->count * sizeof(TgReflector)) == d->count * sizeof(TgReflector);
  f.close();
  if (!ok) { LittleFS.remove(s.cache); addLogMessage((String("[") + s.tag + " list]") + " LittleFS full: list not cached"); }
}

static RefDirData *download(DirSlot &s) {
  s.lastHttp = 0;
  if (!networkUp()) return nullptr;
  int cap = maxEntries();
  TgReflector *e = (TgReflector *)psAlloc(cap * sizeof(TgReflector));
  if (!e) { addLogMessage(String("[") + s.tag + " list] Not enough memory"); return nullptr; }
  WiFiClientSecure client;
  client.setInsecure();                            // public, read-only list
  HTTPClient http;
  http.begin(client, s.url);
  http.setUserAgent("esp32-mmdvm-hotspot");
  http.setTimeout(max<uint16_t>(dmrApiTimeout, 8000));
  int code = http.GET();
  s.lastHttp = code;
  if (code != 200) {
    http.end();
    free(e);
    addLogMessage(String("[") + s.tag + " list] Download failed (HTTP " + String(code) + ")");
    return nullptr;
  }
  WiFiClient *st = http.getStreamPtr();
  int total = http.getSize();
  char line[120];
  int len = 0, count = 0, got = 0;
  unsigned long last = millis();
  while ((http.connected() || st->available()) && (total < 0 || got < total) && millis() - last < 8000) {
    int c = st->read();
    if (c < 0) { vTaskDelay(2 / portTICK_PERIOD_MS); continue; }
    got++;
    last = millis();
    if (c == '\n') {
      line[len] = 0;
      if (count < cap && tgParseHostLine(line, e[count])) count++;
      len = 0;
    } else if (len < (int)sizeof(line) - 1) {
      line[len++] = (char)c;
    }
  }
  if (len) { line[len] = 0; if (count < cap && tgParseHostLine(line, e[count])) count++; }
  http.end();
  if (count == 0) { free(e); addLogMessage(String("[") + s.tag + " list] The list was empty"); return nullptr; }
  time_t now = time(nullptr);
  RefDirData *d = finish(e, count, now > 1700000000 ? (uint32_t)now : 0);
  if (d) addLogMessage(String("[") + s.tag + " list] " + String(count) + " reflectors downloaded");
  return d;
}

static void processSlot(DirSlot &s) {
  if (!s.wantLoad) return;
  s.wantLoad = false;
  if (!s.current && !s.cacheTried) {
    s.cacheTried = true;
    RefDirData *d = loadCache(s);
    if (d) {
      install(s, d);
      addLogMessage(String("[") + s.tag + " list] " + String(d->count) + " reflectors from the cache");
      time_t now = time(nullptr);
      if (!s.forceLoad && (!d->savedEpoch || now < 1700000000 || (uint32_t)now - d->savedEpoch < TGDIR_MAX_AGE_S)) return;
      addLogMessage(String("[") + s.tag + (s.forceLoad ? " list] Refresh asked: downloading" : " list] Cache is older than 7 days: downloading again"));
    }
  }
  if (!dirGateOpen(gateId(s))) { s.wantLoad = true; return; }   // radio busy / low RAM: ask again later
  s.forceLoad = false;
  RefDirData *d = download(s);
  dirGateDone(gateId(s), d != nullptr);
  if (d) {
    saveCache(s, d);
    install(s, d);
  } else if (s.current) {
    s.state = RFD_READY;
  } else {
    s.state = RFD_FAILED;
  }
}

// ---- NXDN caller names (radioid.net by NXDN id) ------------------------------------------------
struct NameEntry { uint16_t id; char call[11]; char name[24]; char city[24]; char country[24]; uint8_t st; uint32_t used; };
enum : uint8_t { NE_FREE, NE_WANTED, NE_FOUND, NE_NONE };
static const int NAME_SLOTS = 24;
static NameEntry *names = nullptr;
static portMUX_TYPE nameMux = portMUX_INITIALIZER_UNLOCKED;
static uint32_t nameTick = 0;

void nxdnNameRequest(uint16_t id) {
  if (!id) return;
  if (!names) {
    NameEntry *n = (NameEntry *)psAlloc(NAME_SLOTS * sizeof(NameEntry));
    if (!n) return;
    memset(n, 0, NAME_SLOTS * sizeof(NameEntry));
    names = n;
  }
  portENTER_CRITICAL(&nameMux);
  int freeSlot = -1, oldest = 0;
  for (int i = 0; i < NAME_SLOTS; i++) {
    if (names[i].st != NE_FREE && names[i].id == id) { names[i].used = ++nameTick; portEXIT_CRITICAL(&nameMux); return; }
    if (names[i].st == NE_FREE && freeSlot < 0) freeSlot = i;
    if (names[i].used < names[oldest].used) oldest = i;
  }
  int i = freeSlot >= 0 ? freeSlot : oldest;
  memset(&names[i], 0, sizeof(NameEntry));
  names[i].id = id;
  names[i].st = NE_WANTED;
  names[i].used = ++nameTick;
  portEXIT_CRITICAL(&nameMux);
}

bool nxdnNameLookup(uint16_t id, String &callsign, String &name, String &city, String &country) {
  if (!names || !id) return false;
  NameEntry copy;
  bool found = false;
  portENTER_CRITICAL(&nameMux);
  for (int i = 0; i < NAME_SLOTS; i++)
    if (names[i].st == NE_FOUND && names[i].id == id) { copy = names[i]; found = true; break; }
  portEXIT_CRITICAL(&nameMux);
  if (!found) return false;
  callsign = copy.call;
  name = copy.name;
  city = copy.city;
  country = copy.country;
  return true;
}

static void lookupOneName() {
  uint16_t id = 0;
  if (!names) return;
  portENTER_CRITICAL(&nameMux);
  for (int i = 0; i < NAME_SLOTS; i++)
    if (names[i].st == NE_WANTED) { id = names[i].id; break; }
  portEXIT_CRITICAL(&nameMux);
  if (!id || !networkUp()) return;
  WiFiClientSecure client;
  client.setInsecure();                            // public lookup, same as the DMR user lookup
  HTTPClient http;
  http.begin(client, String("https://radioid.net/api/nxdn/user/?id=") + String(id));
  http.setTimeout(max<uint16_t>(dmrApiTimeout, 5000));
  int code = http.GET();
  NameEntry res;
  memset(&res, 0, sizeof(res));
  res.st = NE_NONE;
  if (code == 200) {
    JsonDocument filter;
    filter["results"][0]["callsign"] = true;
    filter["results"][0]["fname"] = true;
    filter["results"][0]["city"] = true;
    filter["results"][0]["country"] = true;
    JsonDocument doc;
    if (!deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter))) {
      JsonObject r = doc["results"][0];
      if (!r.isNull()) {
        strlcpy(res.call, r["callsign"] | "", sizeof(res.call));
        strlcpy(res.name, r["fname"] | "", sizeof(res.name));
        strlcpy(res.city, r["city"] | "", sizeof(res.city));
        strlcpy(res.country, r["country"] | "", sizeof(res.country));
        if (res.call[0]) res.st = NE_FOUND;
      }
    }
  }
  http.end();
  portENTER_CRITICAL(&nameMux);
  for (int i = 0; i < NAME_SLOTS; i++)
    if (names[i].st == NE_WANTED && names[i].id == id) {
      memcpy(names[i].call, res.call, sizeof(res.call));
      memcpy(names[i].name, res.name, sizeof(res.name));
      memcpy(names[i].city, res.city, sizeof(res.city));
      memcpy(names[i].country, res.country, sizeof(res.country));
      names[i].st = res.st;
      break;
    }
  portEXIT_CRITICAL(&nameMux);
}

void processP25NxdnDirectories() {
  lookupOneName();
  processSlot(slots[RFD_P25]);
  processSlot(slots[RFD_NXDN]);
}
