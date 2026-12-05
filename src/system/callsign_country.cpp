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
 * callsign_country.cpp - Country from the callsign prefix, see callsign_country.h
 *
 * Table: prefixes of the call sign series allocated per country (ITU Radio Regulations,
 * Appendix 42), for the countries with amateur radio activity. Longest matching prefix wins
 * (e.g. "HB0" Liechtenstein before "HB" Switzerland, "GD" Isle of Man before "G" United Kingdom).
 * Country names in the DMR database (RadioID) spelling, as used by the world map and the flags.
 */

#include "src/system/callsign_country.h"
#include <string.h>

struct PrefixCountry { const char *prefixes; const char *country; };   // prefixes: space separated

static const PrefixCountry PREFIX_TABLE[] = {
  // Europe
  {"PA PB PC PD PE PF PG PH PI", "Netherlands"},
  {"ON OO OP OQ OR OS OT", "Belgium"},
  {"DA DB DC DD DE DF DG DH DI DJ DK DL DM DN DO DP DQ DR", "Germany"},
  {"G M 2", "United Kingdom"},
  {"GD MD 2D", "Isle of Man"},
  {"GJ MJ 2J", "Jersey"},
  {"GU MU 2U", "Guernsey"},
  {"EI EJ", "Ireland"},
  {"F", "France"},
  {"I", "Italy"},
  {"EA EB EC ED EE EF EG EH", "Spain"},
  {"CT CQ CR CS CU", "Portugal"},
  {"LX", "Luxembourg"},
  {"OE", "Austria"},
  {"HB HE", "Switzerland"},
  {"HB0", "Liechtenstein"},
  {"OU OV OW OZ 5P 5Q", "Denmark"},
  {"OX", "Greenland"},
  {"OY", "Faroe Islands"},
  {"SA SB SC SD SE SF SG SH SI SJ SK SL SM 7S 8S", "Sweden"},
  {"LA LB LC LD LE LF LG LH LI LJ LK LL LM LN", "Norway"},
  {"OF OG OH OI OJ", "Finland"},
  {"TF", "Iceland"},
  {"SN SO SP SQ SR HF 3Z", "Poland"},
  {"OK OL", "Czech Republic"},
  {"OM", "Slovakia"},
  {"HA HG", "Hungary"},
  {"YO YP YQ YR", "Romania"},
  {"LZ", "Bulgaria"},
  {"SV SW SX SY SZ J4", "Greece"},
  {"TA TB TC YM", "Turkey"},
  {"9A", "Croatia"},
  {"S5", "Slovenia"},
  {"YT YU", "Serbia"},
  {"E7", "Bosnia and Herzegovina"},
  {"4O", "Montenegro"},
  {"Z3", "North Macedonia"},
  {"ZA", "Albania"},
  {"ES", "Estonia"},
  {"YL", "Latvia"},
  {"LY", "Lithuania"},
  {"EU EV EW", "Belarus"},
  {"UR US UT UU UV UW UX UY UZ EM EN EO", "Ukraine"},
  {"R UA UB UC UD UE UF UG UH UI", "Russia"},
  {"ER", "Moldova"},
  {"4L", "Georgia"},
  {"EK", "Armenia"},
  {"4J 4K", "Azerbaijan"},
  {"9H", "Malta"},
  {"5B C4 H2 P3", "Cyprus"},
  {"3A", "Monaco"},
  {"T7", "San Marino"},
  {"HV", "Vatican"},
  {"C3", "Andorra"},
  {"ZB", "Gibraltar"},
  // Americas
  {"K N W AA AB AC AD AE AF AG AH AI AJ AK AL", "United States"},
  {"KP3 KP4 NP3 NP4 WP3 WP4", "Puerto Rico"},
  {"KH2 NH2 WH2", "Guam"},
  {"VA VB VC VD VE VF VG VO VX VY CF CG CH CI CJ CK CY CZ XJ XK XL XM XN XO", "Canada"},
  {"XA XB XC XD XE XF XG XH XI 4A 4B 4C 6D 6E 6F 6G 6H 6I 6J", "Mexico"},
  {"PP PQ PR PS PT PU PV PW PX PY ZV ZW ZX ZY ZZ", "Brazil"},
  {"LO LP LQ LR LS LT LU LV LW AY AZ", "Argentina"},
  {"CA CB CC CD CE XQ XR 3G", "Chile"},
  {"CV CW CX", "Uruguay"},
  {"ZP", "Paraguay"},
  {"CP", "Bolivia"},
  {"OA OB OC", "Peru"},
  {"HC HD", "Ecuador"},
  {"HJ HK 5J 5K", "Colombia"},
  {"YV YW YX YY 4M", "Venezuela"},
  {"TI TE", "Costa Rica"},
  {"HP HO", "Panama"},
  {"TG TD", "Guatemala"},
  {"YS HU", "El Salvador"},
  {"HR HQ", "Honduras"},
  {"YN H6 H7", "Nicaragua"},
  {"CO CM CL T4", "Cuba"},
  {"HI", "Dominican Republic"},
  {"6Y", "Jamaica"},
  {"9Y 9Z", "Trinidad And Tobago"},
  {"PJ2 PJ3 PJ4", "Curacao"},
  {"P4", "Aruba"},
  // Asia / Oceania
  {"VH VI VJ VK VL VM VN AX", "Australia"},
  {"ZK ZL ZM", "New Zealand"},
  {"JA JB JC JD JE JF JG JH JI JJ JK JL JM JN JO JP JQ JR JS 7J 7K 7L 7M 7N 8J 8K 8L 8M 8N", "Japan"},
  {"B", "China"},
  {"BM BN BO BP BQ BU BV BW BX", "Taiwan"},
  {"VR", "Hong Kong"},
  {"HL DS DT 6K 6L 6M 6N", "South Korea"},
  {"VU AT AU AV AW 8T 8U 8V 8W 8X 8Y", "India"},
  {"YB YC YD YE YF YG YH 7A 7B 7C 7D 7E 7F 7G 7H 7I 8A 8B 8C 8D 8E 8F 8G 8H 8I PK PL PM PN PO", "Indonesia"},
  {"9M 9W", "Malaysia"},
  {"9V S6", "Singapore"},
  {"DU DV DW DX DY DZ 4D 4E 4F 4G 4H 4I", "Philippines"},
  {"HS E2", "Thailand"},
  {"XV 3W", "Vietnam"},
  {"UN UO UP UQ", "Kazakhstan"},
  {"4X 4Z", "Israel"},
  {"A6", "United Arab Emirates"},
  {"HZ 7Z 8Z", "Saudi Arabia"},
  {"A7", "Qatar"},
  {"A9", "Bahrain"},
  {"9K", "Kuwait"},
  {"A4", "Oman"},
  {"AP AQ AR AS 6P 6Q 6R 6S", "Pakistan"},
  {"4S", "Sri Lanka"},
  // Africa
  {"ZR ZS ZT ZU", "South Africa"},
  {"SU", "Egypt"},
  {"CN 5C 5D 5E 5F 5G", "Morocco"},
  {"5N", "Nigeria"},
  {"5Z", "Kenya"},
  {"9G", "Ghana"},
  {"7X", "Algeria"},
  {"3V TS", "Tunisia"},
};

// Callsign part that carries the country: "PA/DL1ABC" → "PA" (operating in that country),
// "DL1ABC/P" → "DL1ABC", "PD2EMC Albert" → "PD2EMC"
static String countryPart(const String &in) {
  String cs = in;
  cs.trim();
  int sp = cs.indexOf(' ');
  if (sp > 0) cs = cs.substring(0, sp);
  cs.toUpperCase();
  int slash = cs.indexOf('/');
  if (slash > 0) {
    // short first part (1-3 chars) = location prefix ("PA/DL1ABC"), longer = the callsign ("DL1ABC/P");
    // either way the first part decides the country
    return cs.substring(0, slash);
  }
  return cs;
}

String countryFromCallsign(const String &callsign) {
  String cs = countryPart(callsign);
  // location prefix before a slash ("PA/DL1ABC"): 1-3 characters, no digit needed
  String trimmed = callsign;
  trimmed.trim();
  bool locationPrefix = trimmed.indexOf('/') > 0 && cs.length() <= 3;
  // otherwise a callsign has letters and at least one digit: skip DMR IDs and names ("Bob" ≠ China)
  bool digit = false, letter = false;
  for (unsigned i = 0; i < cs.length(); i++) {
    if (isdigit((unsigned char)cs[i])) digit = true;
    else if (isalpha((unsigned char)cs[i])) letter = true;
  }
  if (!letter || (!locationPrefix && (!digit || cs.length() < 3))) return "";

  const char *best = nullptr;
  size_t bestLen = 0;
  for (const PrefixCountry &e : PREFIX_TABLE) {
    const char *p = e.prefixes;
    while (*p) {
      const char *end = strchr(p, ' ');
      size_t len = end ? (size_t)(end - p) : strlen(p);
      if (len > bestLen && len <= cs.length() && strncmp(cs.c_str(), p, len) == 0) {
        best = e.country;
        bestLen = len;
      }
      p += len;
      while (*p == ' ') p++;
    }
  }
  return best ? String(best) : String("");
}
