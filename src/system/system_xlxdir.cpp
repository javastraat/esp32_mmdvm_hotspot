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
 * system_xlxdir.cpp - XLX reflector directory (see system_xlxdir.h)
 */
#include "src/system/system_xlxdir.h"
#include "src/system/system_logger.h"
#include "src/system/system_dirgate.h"
#include "src/system/system_eth.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <LittleFS.h>
#include <time.h>

extern uint16_t dmrApiTimeout;

// pistar.uk mirrors the file DMRGateway uses for the same purpose. Names/countries: the XLX
// registry's own reflector list (XML) - it only answers over plain HTTP, its certificate is for
// another name.
static const char *XLXDIR_URL = "https://www.pistar.uk/downloads/XLXHosts.txt";
static const char *XLXDIR_INFO_URL = "http://xlxapi.rlx.lu/api.php?do=GetReflectorList";
static const char *XLXDIR_CACHE = "/xlx_hosts.bin";
static const uint32_t XLXDIR_MAGIC = 0x484C5858;            // "XXLH"
static const uint32_t XLXDIR_FORMAT = 2;    // v2 adds savedRemoteSize (size-check before re-download)
static const uint32_t XLXDIR_MAX_AGE_S = 7UL * 24 * 3600;

static volatile XlxDirState state = XLD_EMPTY;
static volatile bool wantLoad = false;
static bool cacheTried = false;
static bool forceLoad = false;                     // Refresh button: download even when the cache is new
static int lastHttp = 0;
static XlxDirData *current = nullptr, *previous = nullptr;

static void *psAlloc(size_t n) {
  void *p = ps_malloc(n);
  return p ? p : malloc(n);                        // boards without PSRAM
}

static int maxEntries() { return psramFound() ? 2000 : 300; }   // ~48 bytes each, a much smaller list than YSF's

static bool networkUp() { return WiFi.status() == WL_CONNECTED || ethConnected; }

void xlxDirRequest() {
  if (state == XLD_LOADING) return;
  if (!dirGateDue(DIRL_XLX)) return;               // a failed download waits for its next try
  if (state == XLD_READY && current && current->savedEpoch) {
    time_t now = time(nullptr);
    if (now < 1700000000 || (uint32_t)now - current->savedEpoch < XLXDIR_MAX_AGE_S) return;
  } else if (state == XLD_READY) {
    return;
  }
  state = XLD_LOADING;
  wantLoad = true;
}

void xlxDirRefresh() {
  dirGateClearWait(DIRL_XLX);
  forceLoad = true;
  state = XLD_LOADING;
  wantLoad = true;
}

XlxDirState xlxDirState() { return state; }
int xlxDirHttpCode() { return lastHttp; }
const XlxDirData *xlxDirData() { return current; }

const XlxReflector *xlxDirFind(const char *num) {
  const XlxDirData *d = current;
  if (!d || !num) return nullptr;
  char n[4];
  if (!xlxNormaliseNumber(num, n)) return nullptr;
  int i = xlxFindIndex(d->entries, d->count, n);
  return i >= 0 ? &d->entries[i] : nullptr;
}

static bool containsNoCase(const char *hay, const char *needle) {
  size_t n = strlen(needle);
  if (!n) return true;
  for (const char *h = hay; *h; h++)
    if (!strncasecmp(h, needle, n)) return true;
  return false;
}

int xlxDirSearch(const char *text, const XlxReflector **out, int max) {
  const XlxDirData *d = current;
  if (!d || !text) return 0;
  int n = 0;
  for (int i = 0; i < d->count && n < max; i++) {
    const XlxReflector &r = d->entries[i];
    if (containsNoCase(r.num, text) || containsNoCase(r.host, text) || containsNoCase(r.country, text)) out[n++] = &r;
  }
  return n;
}

// ---- building the list ---------------------------------------------------------------------------
static XlxDirData *finish(XlxReflector *e, int count, uint32_t epoch, uint32_t remoteSize) {
  count = xlxSortUnique(e, count);
  XlxDirData *d = (XlxDirData *)psAlloc(sizeof(XlxDirData));
  if (!d) { free(e); return nullptr; }
  d->savedEpoch = epoch;
  d->savedRemoteSize = remoteSize;
  d->count = count;
  d->entries = e;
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

static void install(XlxDirData *d) {
  if (previous) { free(previous->entries); free(previous); }
  previous = current;                              // a screen may still be drawing from it
  current = d;
  state = XLD_READY;
}

static XlxDirData *loadCache() {
  File f = LittleFS.open(XLXDIR_CACHE, "r");
  if (!f) return nullptr;
  uint32_t hdr[5];
  XlxDirData *d = nullptr;
  if (f.read((uint8_t *)hdr, sizeof(hdr)) == sizeof(hdr) && hdr[0] == XLXDIR_MAGIC && hdr[1] == XLXDIR_FORMAT &&
      hdr[3] > 0 && (int)hdr[3] <= maxEntries()) {
    XlxReflector *e = (XlxReflector *)psAlloc(hdr[3] * sizeof(XlxReflector));
    if (e && f.read((uint8_t *)e, hdr[3] * sizeof(XlxReflector)) == hdr[3] * sizeof(XlxReflector))
      d = finish(e, hdr[3], hdr[2], hdr[4]);
    else free(e);
  }
  f.close();
  return d;
}

static void saveCache(const XlxDirData *d) {
  size_t need = 20 + (size_t)d->count * sizeof(XlxReflector);
  LittleFS.remove(XLXDIR_CACHE);
  if (LittleFS.totalBytes() - LittleFS.usedBytes() < need + 32768) {
    addLogMessage("[XLX list] Not cached: little LittleFS space (downloaded again when needed)");
    return;
  }
  File f = LittleFS.open(XLXDIR_CACHE, "w");
  if (!f) return;
  uint32_t hdr[5] = {XLXDIR_MAGIC, XLXDIR_FORMAT, d->savedEpoch, (uint32_t)d->count, d->savedRemoteSize};
  bool ok = f.write((const uint8_t *)hdr, sizeof(hdr)) == sizeof(hdr) &&
            f.write((const uint8_t *)d->entries, d->count * sizeof(XlxReflector)) == d->count * sizeof(XlxReflector);
  f.close();
  if (!ok) { LittleFS.remove(XLXDIR_CACHE); addLogMessage("[XLX list] LittleFS full: list not cached"); }
}

static XlxDirData *download() {
  lastHttp = 0;
  if (!networkUp()) return nullptr;
  int cap = maxEntries();
  XlxReflector *e = (XlxReflector *)psAlloc(cap * sizeof(XlxReflector));
  if (!e) { addLogMessage("[XLX list] Not enough memory"); return nullptr; }
  WiFiClientSecure client;
  client.setInsecure();                            // public, read-only list
  HTTPClient http;
  http.begin(client, XLXDIR_URL);
  http.setUserAgent("esp32-mmdvm-hotspot");
  http.setTimeout(max<uint16_t>(dmrApiTimeout, 8000));
  int code = http.GET();
  lastHttp = code;
  if (code != 200) {
    http.end();
    free(e);
    addLogMessage("[XLX list] Download failed (HTTP " + String(code) + ")");
    return nullptr;
  }
  WiFiClient *s = http.getStreamPtr();
  int total = http.getSize();                      // -1 = chunked / unknown
  char line[64];
  int len = 0, count = 0, got = 0;
  unsigned long last = millis();
  while ((http.connected() || s->available()) && (total < 0 || got < total) && millis() - last < 8000) {
    int c = s->read();
    if (c < 0) { vTaskDelay(2 / portTICK_PERIOD_MS); continue; }
    got++;
    last = millis();
    if (c == '\n') {
      line[len] = 0;
      if (count < cap && xlxParseHostLine(line, e[count])) count++;
      len = 0;
    } else if (len < (int)sizeof(line) - 1) {
      line[len++] = (char)c;
    }
  }
  if (len) { line[len] = 0; if (count < cap && xlxParseHostLine(line, e[count])) count++; }
  http.end();
  if (count == 0) { free(e); addLogMessage("[XLX list] The list was empty"); return nullptr; }
  int hostCount = count;
  int sorted = xlxSortUnique(e, count);
  count = sorted;

  // Names/countries: the registry's reflector list (XML, streamed line by line). Best-effort - the
  // host list above already has everything needed to connect, this just adds display names.
  int added = 0;
  bool infoOk = false;
  {
    WiFiClient plain;
    HTTPClient infoHttp;
    infoHttp.begin(plain, XLXDIR_INFO_URL);
    infoHttp.setUserAgent("esp32-mmdvm-hotspot");
    infoHttp.setTimeout(max<uint16_t>(dmrApiTimeout, 8000));
    int infoCode = infoHttp.GET();
    if (infoCode == 200) {
      infoOk = true;
      WiFiClient *is = infoHttp.getStreamPtr();
      int infoTotal = infoHttp.getSize();
      char infoLine[160];
      int infoLen = 0, infoGot = 0;
      unsigned long infoLast = millis();
      XlxXmlState st;
      XlxReflector r;
      while ((infoHttp.connected() || is->available()) && (infoTotal < 0 || infoGot < infoTotal) &&
             millis() - infoLast < 8000) {
        int c = is->read();
        if (c < 0) { vTaskDelay(2 / portTICK_PERIOD_MS); continue; }
        infoGot++;
        infoLast = millis();
        if (c == '\n' || c == '\r') {
          infoLine[infoLen] = 0;
          if (infoLen && xlxXmlFeed(st, infoLine, r)) added += xlxMergeInfo(e, sorted, count, cap, r);
          infoLen = 0;
        } else if (infoLen < (int)sizeof(infoLine) - 1) {
          infoLine[infoLen++] = (char)c;
        }
      }
      if (infoLen) { infoLine[infoLen] = 0; if (xlxXmlFeed(st, infoLine, r)) added += xlxMergeInfo(e, sorted, count, cap, r); }
    }
    infoHttp.end();
  }
  (void)added;

  time_t now = time(nullptr);
  XlxDirData *d = finish(e, count, now > 1700000000 ? (uint32_t)now : 0, total > 0 ? (uint32_t)total : 0);
  if (d) addLogMessage("[XLX list] " + String(d->count) + " reflectors downloaded (" + String(hostCount) +
                       " with an address" + (infoOk ? "" : ", registry did not answer: no names") + ")");
  return d;
}

// ---- web server task -----------------------------------------------------------------------------
void processXlxDirectory() {
  if (!wantLoad) return;
  wantLoad = false;
  if (!current && !cacheTried) {
    cacheTried = true;
    XlxDirData *d = loadCache();
    if (d) {
      install(d);
      addLogMessage("[XLX list] " + String(d->count) + " reflectors from the cache");
      time_t now = time(nullptr);
      if (!forceLoad && (!d->savedEpoch || now < 1700000000 || (uint32_t)now - d->savedEpoch < XLXDIR_MAX_AGE_S)) return;
      addLogMessage(forceLoad ? "[XLX list] Refresh asked: checking for a new one" : "[XLX list] Cache is older than 7 days: checking for a new one");
    }
  }
  if (!dirGateOpen(DIRL_XLX)) { wantLoad = true; return; }   // radio busy / low RAM: ask again later
  forceLoad = false;
  // Older than 7 days, but still have a list in RAM (just loaded from cache, or an earlier
  // download): a HEAD request is far cheaper than the full file, skip the re-download when the
  // source hasn't actually changed size (just extends the 7-day clock on what we already have).
  if (current && current->savedRemoteSize) {
    long size = headCheckSize(XLXDIR_URL);
    if (size > 0 && (uint32_t)size == current->savedRemoteSize) {
      current->savedEpoch = (uint32_t)time(nullptr);
      saveCache(current);
      addLogMessage("[XLX list] Unchanged (" + String(size) + " bytes) - kept the cached list");
      state = XLD_READY;
      dirGateDone(DIRL_XLX, true);
      return;
    }
  }
  XlxDirData *d = download();
  dirGateDone(DIRL_XLX, d != nullptr);
  if (d) {
    saveCache(d);
    install(d);
  } else if (current) {
    state = XLD_READY;
  } else {
    state = XLD_FAILED;
  }
}
