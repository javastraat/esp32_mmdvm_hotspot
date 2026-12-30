/*
 * ESP32 MMDVM Hotspot
 * Copyright (c) 2025-2026 PD2EMC and PD8JO
 *
 * Amateur Radio Non-Commercial License: free for licensed radio amateurs,
 * no commercial use without the written consent of the authors.
 * See LICENSE in the project root:
 * https://github.com/javastraat/esp32_mmdvm_hotspot
 */

// Host tests of the band conditions (src/system/bands_logic.h). Build and run from the repo root:
//   c++ -std=c++17 -I. -o test_bands test/test_bands.cpp && ./test_bands
#include <string>
#include "src/system/bands_logic.h"

static int failures = 0, checks = 0;
#define CHECK(cond) do { checks++; if (!(cond)) { failures++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

static const char *FEED = R"(<?xml version="1.0" encoding="UTF-8" ?>
<solar>
	<solardata>
		<source url="http://www.hamqsl.com/solar.html">N0NBH</source>
		<updated> 30 Dec 2026 1549 GMT</updated>
		<solarflux>111</solarflux>
		<aindex> 16</aindex>
		<kindex> 3</kindex>
		<kindexnt>No Report</kindexnt>
		<xray>B7.2</xray>
		<sunspots>83</sunspots>
		<calculatedconditions>
			<band name="80m-40m" time="day">Poor</band>
			<band name="30m-20m" time="day">Good</band>
			<band name="17m-15m" time="day">Fair</band>
			<band name="12m-10m" time="day">Poor</band>
			<band name="80m-40m" time="night">Fair</band>
			<band name="30m-20m" time="night">Good</band>
			<band name="17m-15m" time="night">Fair</band>
			<band name="12m-10m" time="night">Poor</band>
		</calculatedconditions>
		<geomagfield>UNSETTLD</geomagfield>
		<signalnoise>S2-S3</signalnoise>
	</solardata>
</solar>
)";
static const char *SCALES = R"({"0": {"DateStamp": "2026-12-30", "TimeStamp": "16:05:00", "R": {"Scale": "0", "Text": "none", "MinorProb": null, "MajorProb": null}, "S": {"Scale": "0", "Text": "none", "Prob": null}, "G": {"Scale": "0", "Text": "none"}}, "1": {"DateStamp": "2026-12-30", "TimeStamp": "16:05:00", "R": {"Scale": null, "Text": null, "MinorProb": "5", "MajorProb": "1"}, "S": {"Scale": null, "Text": null, "Prob": "1"}, "G": {"Scale": "1", "Text": "minor"}}, "2": {"DateStamp": "2026-12-31", "TimeStamp": "00:00:00", "R": {"Scale": null, "Text": null, "MinorProb": "5", "MajorProb": "1"}, "S": {"Scale": null, "Text": null, "Prob": "1"}, "G": {"Scale": "0", "Text": "none"}}, "3": {"DateStamp": "2027-01-01", "TimeStamp": "00:00:00", "R": {"Scale": null, "Text": null, "MinorProb": "5", "MajorProb": "1"}, "S": {"Scale": null, "Text": null, "Prob": "1"}, "G": {"Scale": "0", "Text": "none"}}, "-1": {"DateStamp": "2026-12-29", "TimeStamp": "16:05:00", "R": {"Scale": "0", "Text": "none", "MinorProb": null, "MajorProb": null}, "S": {"Scale": "0", "Text": "none", "Prob": null}, "G": {"Scale": "0", "Text": "none"}}})";
static const char *WWV = R"(:Product: Geophysical Alert Message wwv.txt
:Issued: 2026 Dec 30 1510 UTC
# Prepared by the US Dept. of Commerce, NOAA, Space Weather Prediction Center
#
#          Geophysical Alert Message
#
Solar-terrestrial indices for 29 December follow.
Solar flux 111 and estimated planetary A-index 16.
The estimated planetary K-index at 1500 UTC on 30 December was 3.00.

No space weather storms were observed for the past 24 hours.

Space weather for the next 24 hours is predicted to be minor.
Geomagnetic storms reaching the G1 level are likely.
)";
static std::string with(std::string s, const std::string &a, const std::string &b) { size_t i = s.find(a); CHECK(i != std::string::npos); return s.replace(i, a.size(), b); }

int main() {
  BandData d;
  CHECK(bandsParse(FEED, d));
  CHECK(d.flux == 111 && d.a == 16 && d.k == 3 && d.spots == 83 && !strcmp(d.xray, "B7.2") && !strcmp(d.field, "UNSETTLD") && !strcmp(d.noise, "S2-S3"));
  const uint8_t want[BANDS][2] = {{BC_POOR, BC_FAIR}, {BC_GOOD, BC_GOOD}, {BC_FAIR, BC_FAIR}, {BC_POOR, BC_POOR}};
  CHECK(!memcmp(d.cond, want, sizeof(want)));
  CHECK(d.updated == 1798645740u);

  // The time
  CHECK(bandsTime("01 Jan 2027 0000 GMT") == 1798761600u && bandsTime("29 Feb 2028 2359 GMT") == 1835481540u && bandsTime("1 Mar 2028 0000 GMT") == 1835481600u);
  for (const char *bad : {"", "No Report", "30 Dez 2026 1549 GMT", "30 anF 2026 1549", "32 Dec 2026 1549", "30 Dec 1926 1549", "30 Dec 2026 2460", "30 Dec 2026"}) CHECK(bandsTime(bad) == 0);

  // Missing or strange values: unknown, the rest is kept
  CHECK(bandsParse(with(FEED, "<kindex> 3<", "<kindex>No Report<").c_str(), d) && d.k == -1 && d.a == 16);
  CHECK(bandsParse(with(FEED, "<aindex> 16<", "<aindex><").c_str(), d) && d.a == -1);
  CHECK(bandsParse(with(FEED, ">111<", ">111.4<").c_str(), d) && d.flux == 111);
  CHECK(bandsParse(with(FEED, ">111<", ">-5<").c_str(), d) && d.flux == -1);
  CHECK(bandsParse(with(FEED, "\"day\">Good<", "\"day\">Super<").c_str(), d) && d.cond[1][0] == BC_UNKNOWN && d.cond[1][1] == BC_GOOD && !strcmp(bandCondText(BC_UNKNOWN), "-"));
  CHECK(bandsParse(with(FEED, "UNSETTLD", "\"\\&<b>").c_str(), d) && !strcmp(d.field, ""));
  CHECK(bandsParse(with(FEED, "UNSETTLD", std::string(500, 'x')).c_str(), d) && strlen(d.field) == sizeof(d.field) - 1);

  // Not the feed, or cut off anywhere: refused, no reading outside the text
  CHECK(!bandsParse(nullptr, d) && !bandsParse("", d) && !bandsParse("<html>Access denied</html>", d) && !bandsParse("<solardata></solardata>", d));
  std::string feed = FEED;
  for (size_t n = 0; n < feed.find("</solardata>") + 11; n++) CHECK(!bandsParse(feed.substr(0, n).c_str(), d));

  // When to download
  uint32_t t = 1798645740u;
  CHECK(bandsDue(0, t, 0) && !bandsDue(t, t, 0) && !bandsDue(t, t + BANDS_EVERY_S + 99, 100) && bandsDue(t, t + BANDS_EVERY_S + 100, 100) && bandsDue(t, t - 1, 0));
  d.updated = t;
  CHECK(!bandsOld(d, t + BANDS_OLD_S) && bandsOld(d, t + BANDS_OLD_S + 1) && !bandsOld(d, t - 100));
  d.updated = 0;
  CHECK(bandsOld(d, t));

  // NOAA: the warnings
  BandWarn w = {};
  CHECK(bandsParseScales(SCALES, t, w) && w.at == t && !w.radio && !w.storm && w.stormNext == 1);
  CHECK(bandsWarnText(w, t) == "Magnetic storm expected by tomorrow: G1 (minor)" && bandsWarnText(w, t + BANDS_OLD_S + 1) == "" && bandsWarnText(BandWarn(), t) == "");
  CHECK(bandsParseScales(with(SCALES, "\"G\": {\"Scale\": \"0\"", "\"G\": {\"Scale\": \"3\"").c_str(), t, w) && w.storm == 3 && bandsWarnText(w, t) == "Magnetic storm now: G3 (strong)");
  CHECK(bandsParseScales(with(SCALES, "\"R\": {\"Scale\": \"0\"", "\"R\": {\"Scale\": \"2\"").c_str(), t, w) && w.radio == 2 && bandsWarnText(w, t) == "Radio blackout now: R2 (moderate)");
  CHECK(bandsParseScales(with(SCALES, "\"1\", \"Text\": \"minor\"", "null, \"Text\": null").c_str(), t, w) && !w.stormNext && bandsWarnText(w, t) == "");
  CHECK(!bandsParseScales(with(SCALES, "\"Scale\": \"1\"", "\"Scale\": \"9\"").c_str(), t, w) && !bandsParseScales("", t, w) && !bandsParseScales(nullptr, t, w) && !bandsParseScales("<html>", t, w));
  std::string scales = SCALES;
  size_t enough = scales.find("\"3\": {");          // all that is used comes before "3"
  for (size_t i = 0; i <= scales.size(); i++) if (bandsParseScales(scales.substr(0, i).c_str(), t, w)) CHECK(i + 40 > enough && w.stormNext == 1);
  for (int n = 0; n < 6; n++)
    for (int m = 0; m < 6; m++)
      for (int r = 0; r < 6; r++) CHECK(bandsWarnText(BandWarn{t, (uint8_t)r, (uint8_t)n, (uint8_t)m}, t).size() <= 52);
  // The cached file: both after each other
  std::string both = "1798645740\r\n" + feed + scales;
  CHECK(bandsParse(both.c_str(), d) && d.flux == 111 && bandsParseScales(strstr(both.c_str(), "</solar>") + 8, t, d.warn) && d.warn.stormNext == 1);

  // NOAA: the numbers
  CHECK(bandsParseWwv(WWV, d) && d.noaa && d.flux == 111 && d.a == 16 && d.k == 3 && d.spots == -1 && d.updated == t - 39 * 60 && !d.cond[0][0]);
  CHECK(bandsParseWwv(with(WWV, "was 3.00", "was 4.67").c_str(), d) && d.k == 5);
  CHECK(!bandsParseWwv(nullptr, d) && !bandsParseWwv("", d) && !bandsParseWwv(with(WWV, "flux 111", "flux unknown").c_str(), d) && !bandsParseWwv(with(WWV, "2026 Dec", "2026 Xyz").c_str(), d));
  std::string text = WWV;
  for (size_t i = 0; i < text.size(); i++) bandsParseWwv(text.substr(0, i).c_str(), d);   // cut off anywhere: no reading outside the text

  // Day or night: Amsterdam on 30 December, the sun is up from 07:50 to 15:36 UTC
  const uint32_t day0 = 1798588800u;               // 2026-12-30 00:00 UTC
  auto at = [&](double lat, double lon, int hhmm) { return bandsIsDay(lat, lon, day0 + hhmm / 100 * 3600 + hhmm % 100 * 60); };
  CHECK(!at(52.37, 4.9, 745) && at(52.37, 4.9, 755) && at(52.37, 4.9, 1530) && !at(52.37, 4.9, 1541) && !at(52.37, 4.9, 0));
  CHECK(at(-33.87, 151.2, 0) && !at(-33.87, 151.2, 1200) && !at(-33.87, 151.2, 1840) && at(-33.87, 151.2, 1855));   // Sydney: up at 18:47 UTC
  int dark = 0, light = 0;
  for (int m = 0; m < 1440; m++) { dark += !bandsIsDay(69.65, 18.96, day0 + m * 60); light += bandsIsDay(-75, 0, day0 + m * 60); }
  CHECK(dark == 1440 && light == 1440);            // Tromso: no sun; Antarctica: all day

  printf("%d checks, %d failures\n", checks, failures);
  return failures != 0;
}
