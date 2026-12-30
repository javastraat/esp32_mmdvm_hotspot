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
 * system_bands.cpp - Band conditions, see system_bands.h
 */
#include "src/system/system_bands.h"
#include <HTTPClient.h>
#include <LittleFS.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <time.h>
#include "src/system/system_dirgate.h"
#include "src/system/system_logger.h"

extern uint16_t dmrApiTimeout;
extern String hotspotLatitude, hotspotLongitude;

static const char *BANDS_URL = "https://www.hamqsl.com/solarxml.php";
static const char *NOAA_SCALES_URL = "https://services.swpc.noaa.gov/products/noaa-scales.json";
static const char *NOAA_WWV_URL = "https://services.swpc.noaa.gov/text/wwv.txt";
static const char *BANDS_CACHE = "/bands.txt";     // the clock of the download on the first line, then the feed and the warnings
static const size_t BANDS_MAX_BYTES = 8192;        // it is about 1.7 KB

static volatile bool on = false;
static BandData data;
static bool have = false;
static portMUX_TYPE bandsMux = portMUX_INITIALIZER_UNLOCKED;   // web task and screen task
static volatile uint32_t fetched = 0;
static uint32_t extra = 0;
static bool cacheTried = false, askNow = false;
static int lastHttp = 0;
static volatile int dayNow = -1;

void bandsLoad(bool v) { on = v; }
bool bandsOn() { return on; }
uint32_t bandsFetched() { return fetched; }
int bandsHttpCode() { return lastHttp; }

bool bandsSet(bool v) {
  Preferences p;
  bool ok = false;
  if (p.begin("mmdvm", false)) {
    ok = p.putBool("bands", v) == 1;
    p.end();
  }
  if (!ok) { addLogMessage("[Bands] ERROR: could not be saved (NVS full?)"); return false; }
  on = v;
  if (v) dirGateClearWait(DIRL_BANDS);
  addLogMessage(String("[Bands] Band conditions ") + (v ? "on" : "off"));
  return true;
}

bool bandsGet(BandData &out) {
  portENTER_CRITICAL(&bandsMux);
  bool ok = on && have;
  if (ok) out = data;
  portEXIT_CRITICAL(&bandsMux);
  return ok;
}

static void install(const BandData &d, uint32_t at) {
  portENTER_CRITICAL(&bandsMux);
  data = d;
  have = true;
  portEXIT_CRITICAL(&bandsMux);
  fetched = at;
  extra = esp_random() % 1200;
}

String bandsWhen(const BandData &d) {
  if (!d.updated) return "";
  time_t t = d.updated, now = time(nullptr);
  struct tm a, b;
  localtime_r(&t, &a);
  localtime_r(&now, &b);
  char s[20];
  strftime(s, sizeof(s), a.tm_yday == b.tm_yday && a.tm_year == b.tm_year ? "%H:%M" : "%d %b %H:%M", &a);
  return s;
}

String bandsWhy() {
  if (!on) return "";
  if (time(nullptr) < 1700000000) return "The clock is not set yet";
  if (!askNow && !bandsDue(fetched, (uint32_t)time(nullptr), extra)) return "";
  String w = dirGateWaitText(DIRL_BANDS);
  if (w.length()) return w;
  DirGateInfo g = dirGateInfo(DIRL_BANDS);
  if (g.fails && g.retryInMs) return "Download failed, next try in " + String(g.retryInMs / 60000 + 1) + " min";
  return "Loading...";
}

bool bandsRefresh() {
  uint32_t now = (uint32_t)time(nullptr);
  if (!on || (fetched && now >= fetched && now - fetched < BANDS_MIN_S)) return false;
  dirGateClearWait(DIRL_BANDS);
  askNow = true;
  return true;
}

static void loadCache() {
  if (!LittleFS.exists(BANDS_CACHE)) return;
  File f = LittleFS.open(BANDS_CACHE, "r");
  if (!f) return;
  if (f.size() <= 2 * BANDS_MAX_BYTES + 16) {
    String s = f.readString();
    BandData d;
    uint32_t at = (uint32_t)strtoul(s.c_str(), nullptr, 10);
    if (bandsParse(s.c_str(), d)) {
      const char *json = strstr(s.c_str(), "</solar>");
      if (json) bandsParseScales(json + 8, at, d.warn);
      install(d, at);
    }
  }
  f.close();
}

static void saveCache(const char *xml, const char *json, uint32_t at) {
  if (LittleFS.totalBytes() - LittleFS.usedBytes() < 2 * BANDS_MAX_BYTES + 32768) return;   // keep room for the rest
  File f = LittleFS.open(BANDS_CACHE, "w");
  if (!f) return;
  bool ok = f.println(at) && f.print(xml) == strlen(xml) && f.print(json) == strlen(json);
  f.close();
  if (!ok) LittleFS.remove(BANDS_CACHE);
}

// The text of a small file into buf (BANDS_MAX_BYTES + 1), returns the HTTP code. end = its last words, nullptr = until the server closes
static int fetch(const char *url, char *buf, const char *end) {
  buf[0] = 0;
  WiFiClientSecure client;
  client.setInsecure();                            // public, read-only data
  HTTPClient http;
  http.useHTTP10(true);                            // the text as it is, not in chunks
  http.begin(client, url);
  http.setUserAgent("esp32-mmdvm-hotspot");
  http.setTimeout(max<uint16_t>(dmrApiTimeout, 8000));
  int code = http.GET();
  size_t got = 0;
  if (code == 200) {
    WiFiClient *s = http.getStreamPtr();
    int size = http.getSize();                     // -1 = not told
    unsigned long last = millis(), start = last;
    while ((http.connected() || s->available()) && got < BANDS_MAX_BYTES && (size < 0 || got < (size_t)size) &&
           millis() - last < 8000 && millis() - start < 20000) {
      int n = s->available() ? s->read((uint8_t *)buf + got, BANDS_MAX_BYTES - got) : 0;
      if (n <= 0) { vTaskDelay(pdMS_TO_TICKS(5)); continue; }
      got += n;
      last = millis();
      buf[got] = 0;
      if (end && strstr(buf, end)) break;          // complete: do not wait for the server to close
    }
  }
  http.end();
  return code;
}

// HamQSL.com, then the warnings of NOAA. true = the conditions are new
static bool download() {
  const size_t SIZE = BANDS_MAX_BYTES + 1;
  char *xml = (char *)ps_malloc(2 * SIZE);
  if (!xml) xml = (char *)malloc(2 * SIZE);
  if (!xml) { addLogMessage("[Bands] Not enough memory"); return false; }
  char *json = xml + SIZE;
  BandData d;
  lastHttp = fetch(BANDS_URL, xml, "</solar>");
  bool ok = bandsParse(xml, d);
  if (!ok) addLogMessage("[Bands] HAMQSL.com: download failed (HTTP " + String(lastHttp) + ", " + String(strlen(xml)) + " bytes)");
  uint32_t now = (uint32_t)time(nullptr);
  BandWarn warn = data.warn;                       // written by this task only
  int code = fetch(NOAA_SCALES_URL, json, nullptr);
  bool warned = bandsParseScales(json, now, warn);
  if (!warned) addLogMessage("[Bands] NOAA: download failed (HTTP " + String(code) + ")");
  if (ok) {
    d.warn = warn;
    install(d, now);
    saveCache(xml, warned ? json : "", now);
    addLogMessage("[Bands] Band conditions downloaded, solar flux " + String(d.flux) + ", K " + String(d.k));
  } else {
    if ((!have || data.noaa || bandsOld(data, now)) && fetch(NOAA_WWV_URL, xml, nullptr) == 200 && bandsParseWwv(xml, d))
      addLogMessage("[Bands] Only the numbers, from NOAA: solar flux " + String(d.flux) + ", K " + String(d.k));
    else if (have) d = data;
    else d.updated = 0;
    if (d.updated) { d.warn = warn; install(d, fetched); }
  }
  free(xml);
  return ok;
}

String bandsWarning(const BandData &d) { return bandsWarnText(d.warn, (uint32_t)time(nullptr)).c_str(); }

int bandsDayNow() { return dayNow; }

static void lookAtSun(uint32_t now) {              // once a minute
  static unsigned long lastMs = 0;
  if (lastMs && millis() - lastMs < 60000) return;
  lastMs = millis() | 1;
  float lat = hotspotLatitude.toFloat(), lon = hotspotLongitude.toFloat();
  dayNow = lat == 0 && lon == 0 ? -1 : bandsIsDay(lat, lon, now) ? 1 : 0;
}

void processBands() {
  static unsigned long lastMs = 0;
  if (millis() - lastMs < 1000) return;
  lastMs = millis();
  if (!on) {
    if (askNow || dirGateInfo(DIRL_BANDS).waiting) { askNow = false; dirGateCancel(DIRL_BANDS); }
    return;
  }
  if (!cacheTried) { cacheTried = true; loadCache(); }
  uint32_t now = (uint32_t)time(nullptr);
  if (now < 1700000000) return;
  lookAtSun(now);
  if ((!askNow && !bandsDue(fetched, now, extra)) || !dirGateDue(DIRL_BANDS)) return;
  if (!dirGateOpen(DIRL_BANDS)) return;            // radio busy / low RAM: asked again in a second
  askNow = false;
  dirGateDone(DIRL_BANDS, download());
}
