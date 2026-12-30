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
 * bands_logic.h - Band conditions: reads the solar data of HamQSL.com (no Arduino), tested on the host (test/)
 *
 * The source is the XML feed of N0NBH (Paul Herrman), https://www.hamqsl.com/solar.html: free to use, asked at
 * most once an hour, with credit to HAMQSL.com. Storm warnings, and the numbers when that feed is down: NOAA Space
 * Weather Prediction Center (public domain).
 */
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

static const int BANDS = 4;
static const char *const BAND_NAMES[BANDS] = {"80m-40m", "30m-20m", "17m-15m", "12m-10m"};
enum BandCond : uint8_t { BC_UNKNOWN, BC_POOR, BC_FAIR, BC_GOOD };
static const uint32_t BANDS_EVERY_S = 3 * 3600, BANDS_MIN_S = 3600, BANDS_OLD_S = 12 * 3600;

struct BandWarn {                                  // NOAA scales, 0 = none, 1-5 = minor to extreme
  uint32_t at;                                     // clock of the download, 0 = none
  uint8_t  radio;                                  // R: radio blackout now
  uint8_t  storm, stormNext;                       // G: magnetic storm now, expected today or tomorrow
};

struct BandData {
  uint32_t updated;                                // when the source made it (UTC), 0 = unknown
  uint8_t  cond[BANDS][2];                         // BandCond, day and night
  int16_t  flux, a, k, spots;                      // -1 = unknown
  char     xray[8], field[12], noise[10];          // "B7.2", "UNSETTLD", "S2-S3"; "" = unknown
  bool     noaa;                                   // only the numbers, from NOAA
  BandWarn warn;
};

inline const char *bandCondText(uint8_t c) { return c == BC_GOOD ? "Good" : c == BC_FAIR ? "Fair" : c == BC_POOR ? "Poor" : "-"; }

// The text between open and the next '<', without the spaces around it. false = not there, or empty
inline bool bandsTag(const char *xml, const char *open, char *out, size_t size) {
  out[0] = 0;
  const char *p = strstr(xml, open);
  if (!p) return false;
  p += strlen(open);
  while (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t') p++;
  size_t n = 0;
  for (; *p && *p != '<' && n + 1 < size; p++)     // plain characters only: it goes to a screen and a web page
    if (*p >= ' ' && *p < 0x7F && *p != '"' && *p != '\\' && *p != '&' && *p != '>') out[n++] = *p;
  while (n && out[n - 1] == ' ') n--;
  out[n] = 0;
  return n > 0;
}

inline int bandsNumber(const char *xml, const char *open) {     // "No Report" and nonsense = -1
  char s[12], *end;
  if (!bandsTag(xml, open, s, sizeof(s))) return -1;
  long v = strtol(s, &end, 10);
  return end == s || (*end && *end != '.') || v < 0 || v > 9999 ? -1 : (int)v;
}

// "30 Dec 2026 1549 GMT" -> seconds since 1970, 0 = not a time
inline uint32_t bandsTime(const char *s) {
  static const char MONTHS[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
  int day, year, hhmm;
  char mon[4];
  if (sscanf(s, "%d %3s %d %d", &day, mon, &year, &hhmm) != 4 || strlen(mon) != 3) return 0;
  const char *m = strstr(MONTHS, mon);
  if (!m || (m - MONTHS) % 3 || day < 1 || day > 31 || year < 2020 || year > 2099 || hhmm < 0 || hhmm / 100 > 23 || hhmm % 100 > 59) return 0;
  int month = (int)(m - MONTHS) / 3 + 1, y = year - (month <= 2);
  int doy = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
  long days = 365L * y + y / 4 - y / 100 + y / 400 + doy - 719468L;
  return (uint32_t)days * 86400UL + (uint32_t)(hhmm / 100 * 3600 + hhmm % 100 * 60);
}

// The whole feed -> the data. false = not the feed, cut off, or nothing useful in it
inline bool bandsParse(const char *xml, BandData &out) {
  BandData d = {};
  char s[40];
  if (!xml || !strstr(xml, "<solardata>") || !strstr(xml, "</solardata>")) return false;
  if (bandsTag(xml, "<updated>", s, sizeof(s))) d.updated = bandsTime(s);
  d.flux  = (int16_t)bandsNumber(xml, "<solarflux>");
  d.a     = (int16_t)bandsNumber(xml, "<aindex>");
  d.k     = (int16_t)bandsNumber(xml, "<kindex>");
  d.spots = (int16_t)bandsNumber(xml, "<sunspots>");
  bandsTag(xml, "<xray>", d.xray, sizeof(d.xray));
  bandsTag(xml, "<geomagfield>", d.field, sizeof(d.field));
  bandsTag(xml, "<signalnoise>", d.noise, sizeof(d.noise));
  bool any = false;
  for (int i = 0; i < BANDS; i++)
    for (int night = 0; night < 2; night++) {
      char open[60];
      snprintf(open, sizeof(open), "<band name=\"%s\" time=\"%s\">", BAND_NAMES[i], night ? "night" : "day");
      bandsTag(xml, open, s, sizeof(s));
      uint8_t c = !strcmp(s, "Good") ? BC_GOOD : !strcmp(s, "Fair") ? BC_FAIR : !strcmp(s, "Poor") ? BC_POOR : BC_UNKNOWN;
      d.cond[i][night] = c;
      if (c) any = true;
    }
  if (!any && d.flux < 0) return false;
  out = d;
  return true;
}

// ---- NOAA ----
// products/noaa-scales.json: "0" = now, "1" = today, "2" = tomorrow, each with "G": {"Scale": "1", ...}
inline int bandsScale(const std::string &j, const char *day, const char *scale) {   // j without spaces. -1 = not there
  size_t at = j.find(std::string("\"") + day + "\":{\"DateStamp\"");
  if (at == std::string::npos) return -1;
  size_t next = j.find("\"DateStamp\"", at + strlen(day) + 18), p = j.find(std::string("\"") + scale + "\":{\"Scale\":", at);
  if (p == std::string::npos || p > next) return -1;
  p += strlen(scale) + 12;
  if (!j.compare(p, 4, "null")) return 0;
  return p + 2 < j.size() && j[p] == '"' && j[p + 1] >= '0' && j[p + 1] <= '5' && j[p + 2] == '"' ? j[p + 1] - '0' : -1;
}
inline bool bandsParseScales(const char *json, uint32_t now, BandWarn &out) {
  std::string j;
  for (; json && *json; json++) if (!strchr(" \t\r\n", *json)) j += *json;
  int r = bandsScale(j, "0", "R"), g = bandsScale(j, "0", "G"), g1 = bandsScale(j, "1", "G"), g2 = bandsScale(j, "2", "G");
  if (r < 0 || g < 0 || g1 < 0 || g2 < 0) return false;
  out.at = now;
  out.radio = (uint8_t)r;
  out.storm = (uint8_t)g;
  out.stormNext = (uint8_t)(g1 > g2 ? g1 : g2);
  return true;
}

// text/wwv.txt: only the numbers
inline bool bandsParseWwv(const char *t, BandData &out) {
  static const char *const FLUX = "Solar flux ", *const A = "A-index ", *const K = "K-index at ", *const ISSUED = ":Issued: ";
  BandData d = {};
  const char *f = t ? strstr(t, FLUX) : nullptr, *a = f ? strstr(f, A) : nullptr, *k = a ? strstr(a, K) : nullptr, *i = t ? strstr(t, ISSUED) : nullptr;
  if (k) k = strstr(k, " was ");
  if (!f || !a || !k || !i) return false;
  int year, day, hhmm;
  char mon[4], s[40];
  if (sscanf(i + strlen(ISSUED), "%d %3s %d %d", &year, mon, &day, &hhmm) != 4) return false;
  snprintf(s, sizeof(s), "%d %s %d %04d", day, mon, year, hhmm);
  int flux = atoi(f + strlen(FLUX)), ai = atoi(a + strlen(A));
  float kp = strtof(k + 5, nullptr);
  if (!(d.updated = bandsTime(s)) || flux < 40 || flux > 999 || ai < 0 || ai > 500 || !(kp >= 0 && kp <= 9)) return false;
  d.flux = (int16_t)flux;
  d.a = (int16_t)ai;
  d.k = (int16_t)(kp + 0.5f);
  d.spots = -1;
  d.noaa = true;
  out = d;
  return true;
}

// One line (at most 52 characters, for the TFT), the worst first: "Magnetic storm expected by tomorrow: G1 (minor)". "" = nothing, or the data is old
inline std::string bandsWarnText(const BandWarn &w, uint32_t now) {
  static const char *const HOW[6] = {"", "minor", "moderate", "strong", "severe", "extreme"};
  if (!w.at || now > w.at + BANDS_OLD_S) return "";
  auto text = [](const char *what, char scale, int n) { return std::string(what) + ": " + scale + std::to_string(n) + " (" + HOW[n] + ")"; };
  if (w.radio && w.radio >= w.storm) return text("Radio blackout now", 'R', w.radio);
  if (w.storm) return text("Magnetic storm now", 'G', w.storm);
  if (w.stormNext) return text("Magnetic storm expected by tomorrow", 'G', w.stormNext);
  return "";
}

// ---- Day or night at this place: is the sun up? (position of the sun to about 0.01 degree, sunrise = -0.833) ----
inline bool bandsIsDay(double lat, double lon, uint32_t utc) {
  const double RAD = 3.14159265358979 / 180;
  double n = utc / 86400.0 - 10957.5;              // days since 2000-01-01 12:00
  double g = fmod(357.529 + 0.98560028 * n, 360) * RAD, q = fmod(280.459 + 0.98564736 * n, 360);
  double l = (q + 1.915 * sin(g) + 0.020 * sin(2 * g)) * RAD, e = (23.439 - 0.00000036 * n) * RAD;
  double ra = atan2(cos(e) * sin(l), cos(l)), dec = asin(sin(e) * sin(l));
  double hour = fmod(280.46062 + 360.98564737 * n + lon, 360) * RAD - ra;
  return asin(sin(lat * RAD) * sin(dec) + cos(lat * RAD) * cos(dec) * cos(hour)) > -0.833 * RAD;
}

// Time for a new download? fetched = the last good one (0 = none), extra = a random part, so not every hotspot asks at once
inline bool bandsDue(uint32_t fetched, uint32_t now, uint32_t extra) {
  return !fetched || now < fetched || now - fetched >= BANDS_EVERY_S + extra;
}
inline bool bandsOld(const BandData &d, uint32_t now) { return !d.updated || now > d.updated + BANDS_OLD_S; }
