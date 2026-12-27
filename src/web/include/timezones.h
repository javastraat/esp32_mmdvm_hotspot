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
 * timezones.h - Time zones for the Network page and the setup wizard
 *
 * posix = POSIX TZ rule (what the ESP32 clock uses; summer time switches by itself), from the IANA
 * tz database (tzdata, public domain). iana = browser zone names (Intl...timeZone) that map to this
 * entry, space separated, so the setup wizard can preselect the visitor's zone.
 * Empty posix ("Custom") = use the GMT/DST offsets in seconds instead.
 * Use every rule only once: the hotspot saves the rule, so a second entry with the same rule would show
 * the name of the first one after saving. Browsers can report old names (Asia/Saigon): list those too.
 */

#ifndef WEB_TIMEZONES_H
#define WEB_TIMEZONES_H

struct TimeZoneEntry { const char *label; const char *posix; const char *iana; };

static const TimeZoneEntry TIME_ZONES[] = {
  {"UTC",                                        "UTC0", "UTC Etc/UTC Etc/GMT"},
  // Europe
  {"UK, Ireland (London)",                       "GMT0BST,M3.5.0/1,M10.5.0", "Europe/London Europe/Dublin"},
  {"Portugal (Lisbon)",                          "WET0WEST,M3.5.0/1,M10.5.0", "Europe/Lisbon Atlantic/Canary Atlantic/Madeira"},
  {"Central Europe (NL, BE, DE, FR, ES, IT, PL, ...)", "CET-1CEST,M3.5.0,M10.5.0/3",
   "Europe/Amsterdam Europe/Brussels Europe/Berlin Europe/Paris Europe/Madrid Europe/Rome Europe/Vienna "
   "Europe/Zurich Europe/Stockholm Europe/Oslo Europe/Copenhagen Europe/Warsaw Europe/Prague Europe/Budapest "
   "Europe/Luxembourg Europe/Belgrade Europe/Zagreb Europe/Ljubljana Europe/Bratislava Europe/Malta Africa/Ceuta"},
  {"Eastern Europe (GR, FI, RO, BG, UA, Baltics)", "EET-2EEST,M3.5.0/3,M10.5.0/4",
   "Europe/Athens Europe/Helsinki Europe/Bucharest Europe/Sofia Europe/Kiev Europe/Kyiv Europe/Riga "
   "Europe/Tallinn Europe/Vilnius Asia/Nicosia Europe/Chisinau"},
  {"Turkey (Istanbul)",                          "<+03>-3", "Europe/Istanbul Asia/Istanbul"},
  {"Russia (Moscow)",                            "MSK-3", "Europe/Moscow"},
  {"Azores",                                     "<-01>1<+00>,M3.5.0/0,M10.5.0/1", "Atlantic/Azores"},
  // Africa / Middle East
  {"West Africa (Lagos)",                        "WAT-1", "Africa/Lagos Africa/Algiers Africa/Tunis"},
  {"South Africa (Johannesburg)",                "SAST-2", "Africa/Johannesburg Africa/Maputo Africa/Harare"},
  {"East Africa (Nairobi)",                      "EAT-3", "Africa/Nairobi Africa/Addis_Ababa Africa/Kampala"},
  {"Israel (Jerusalem)",                         "IST-2IDT,M3.4.4/26,M10.5.0", "Asia/Jerusalem Asia/Tel_Aviv"},
  {"Gulf (Dubai)",                               "<+04>-4", "Asia/Dubai Asia/Muscat"},
  {"Iran (Tehran)",                              "<+0330>-3:30", "Asia/Tehran"},
  // Asia / Pacific
  {"Pakistan (Karachi)",                         "PKT-5", "Asia/Karachi"},
  {"India (Kolkata)",                            "IST-5:30", "Asia/Kolkata Asia/Calcutta"},
  {"Nepal (Kathmandu)",                          "<+0545>-5:45", "Asia/Kathmandu Asia/Katmandu"},
  {"Bangladesh (Dhaka)",                         "<+06>-6", "Asia/Dhaka"},
  {"Thailand, Vietnam, Indonesia West (Bangkok)", "<+07>-7", "Asia/Bangkok Asia/Ho_Chi_Minh Asia/Saigon Asia/Jakarta"},
  {"China, Taiwan, Hong Kong, Singapore, Philippines", "CST-8",
   "Asia/Shanghai Asia/Taipei Asia/Hong_Kong Asia/Singapore Asia/Manila Asia/Kuala_Lumpur Asia/Macau"},
  {"Australia West (Perth)",                     "AWST-8", "Australia/Perth"},
  {"Japan, Korea (Tokyo)",                       "JST-9", "Asia/Tokyo Asia/Seoul"},
  {"Australia Central (Adelaide)",               "ACST-9:30ACDT,M10.1.0,M4.1.0/3", "Australia/Adelaide Australia/Broken_Hill"},
  {"Australia North (Darwin)",                   "ACST-9:30", "Australia/Darwin"},
  {"Australia Queensland (Brisbane)",            "AEST-10", "Australia/Brisbane Australia/Lindeman"},
  {"Australia East (Sydney, Melbourne)",         "AEST-10AEDT,M10.1.0,M4.1.0/3",
   "Australia/Sydney Australia/Melbourne Australia/Canberra Australia/Hobart"},
  {"New Zealand (Auckland)",                     "NZST-12NZDT,M9.5.0,M4.1.0/3", "Pacific/Auckland"},
  // Americas
  {"Brazil (Sao Paulo, Brasilia, Rio), Argentina, Uruguay", "<-03>3",
   "America/Sao_Paulo America/Fortaleza America/Recife America/Bahia America/Belem America/Maceio "
   "America/Argentina/Buenos_Aires America/Buenos_Aires America/Montevideo"},
  {"Brazil Amazon (Manaus), Venezuela, Bolivia", "<-04>4",
   "America/Manaus America/Cuiaba America/Porto_Velho America/Caracas America/La_Paz"},
  {"Chile (Santiago)",                           "<-04>4<-03>,M9.1.6/24,M4.1.6/24", "America/Santiago"},
  {"Colombia, Peru, Ecuador (Bogota)",           "<-05>5", "America/Bogota America/Lima America/Guayaquil"},
  {"Atlantic (Puerto Rico)",                     "AST4", "America/Puerto_Rico America/Santo_Domingo"},
  {"Canada Atlantic (Halifax)",                  "AST4ADT,M3.2.0,M11.1.0", "America/Halifax"},
  {"Newfoundland (St. John's)",                  "NST3:30NDT,M3.2.0,M11.1.0", "America/St_Johns"},
  {"US / Canada Eastern (New York)",             "EST5EDT,M3.2.0,M11.1.0",
   "America/New_York America/Toronto America/Detroit America/Indiana/Indianapolis America/Indianapolis"},
  // Manitoba, Alberta and British Columbia no longer change their clocks since 2026 (tzdata 2026f)
  {"US Central (Chicago)",                       "CST6CDT,M3.2.0,M11.1.0", "America/Chicago"},
  {"Canada Manitoba (Winnipeg)",                 "EST5", "America/Winnipeg"},
  {"Mexico, Canada Alberta (Mexico City, Edmonton)", "CST6", "America/Mexico_City America/Monterrey America/Edmonton"},
  {"US Mountain (Denver)",                       "MST7MDT,M3.2.0,M11.1.0", "America/Denver America/Boise"},
  {"US Arizona, Canada BC (Phoenix, Vancouver)", "MST7", "America/Phoenix America/Vancouver"},
  {"US Pacific (Los Angeles)",                   "PST8PDT,M3.2.0,M11.1.0", "America/Los_Angeles"},
  {"Alaska (Anchorage)",                         "AKST9AKDT,M3.2.0,M11.1.0", "America/Anchorage"},
  {"Hawaii (Honolulu)",                          "HST10", "Pacific/Honolulu"},
};
static const int TIME_ZONE_COUNT = sizeof(TIME_ZONES) / sizeof(TIME_ZONES[0]);

#include <Arduino.h>

// <option> list for a time zone <select>: data-iana carries the browser zone names, value the POSIX
// rule. Last option "Custom" (value "") = GMT/DST offsets. The current rule is selected.
inline String timeZoneOptions(const String &current) {
  String html;
  bool found = false;
  for (int i = 0; i < TIME_ZONE_COUNT; i++) {
    bool sel = !found && current == TIME_ZONES[i].posix;
    if (sel) found = true;
    html += "<option value='" + String(TIME_ZONES[i].posix) + "' data-iana='" + String(TIME_ZONES[i].iana) + "'" +
            (sel ? " selected" : "") + ">" + String(TIME_ZONES[i].label) + "</option>";
  }
  html += "<option value=''" + String(found ? "" : " selected") + ">Custom (offsets in seconds)</option>";
  return html;
}

#endif // WEB_TIMEZONES_H
