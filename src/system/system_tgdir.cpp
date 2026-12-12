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
 * system_tgdir.cpp - BrandMeister talkgroup directory (see system_tgdir.h)
 * Ported from fernandofatech's Community Edition fork (9a98529), all credit to him.
 */
#include "src/system/system_tgdir.h"
#include "src/system/system_logger.h"
#include "src/system/system_dirgate.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <LittleFS.h>
#include <time.h>

#include "src/system/system_eth.h"   // ethConnected
extern uint16_t dmrApiTimeout;

static const char *TGDIR_URL = "https://api.brandmeister.network/v2/talkgroup";
static const char *TGDIR_CACHE = "/bm_tg.bin";
static const uint32_t TGDIR_MAGIC = 0x47544D42;           // "BMTG"
static const uint32_t TGDIR_FORMAT = 1;
static const uint32_t TGDIR_MAX_AGE_S = 7UL * 24 * 3600;
static const int TGDIR_MAX_ENTRIES = 8192;

// ---- Country codes (ITU-T E.212 MCC). BrandMeister uses a few extra codes for big countries
// (Germany 262-265, United States 310-319, ...): those point to the main one. Sorted by MCC.
struct MccName { uint16_t mcc; uint16_t main; const char *name; };
static const MccName MCC_TABLE[] = {
  {202, 202, "Greece"}, {204, 204, "Netherlands"}, {206, 206, "Belgium"}, {208, 208, "France"},
  {212, 212, "Monaco"}, {213, 213, "Andorra"}, {214, 214, "Spain"}, {216, 216, "Hungary"},
  {218, 218, "Bosnia and Herzegovina"}, {219, 219, "Croatia"}, {220, 220, "Serbia"}, {221, 221, "Kosovo"},
  {222, 222, "Italy"}, {225, 225, "Vatican"}, {226, 226, "Romania"}, {228, 228, "Switzerland"},
  {230, 230, "Czech Republic"}, {231, 231, "Slovakia"}, {232, 232, "Austria"}, {234, 234, "United Kingdom"},
  {235, 234, "United Kingdom"}, {238, 238, "Denmark"}, {240, 240, "Sweden"}, {241, 240, "Sweden"},
  {242, 242, "Norway"}, {244, 244, "Finland"}, {246, 246, "Lithuania"}, {247, 247, "Latvia"},
  {248, 248, "Estonia"}, {250, 250, "Russia"}, {255, 255, "Ukraine"}, {257, 257, "Belarus"},
  {259, 259, "Moldova"}, {260, 260, "Poland"}, {262, 262, "Germany"}, {263, 262, "Germany"},
  {264, 262, "Germany"}, {265, 262, "Germany"}, {266, 266, "Gibraltar"}, {268, 268, "Portugal"},
  {270, 270, "Luxembourg"}, {272, 272, "Ireland"}, {274, 274, "Iceland"}, {276, 276, "Albania"},
  {278, 278, "Malta"}, {280, 280, "Cyprus"}, {282, 282, "Georgia"}, {283, 283, "Armenia"},
  {284, 284, "Bulgaria"}, {286, 286, "Turkey"}, {288, 288, "Faroe Islands"}, {290, 290, "Greenland"},
  {292, 292, "San Marino"}, {293, 293, "Slovenia"}, {294, 294, "North Macedonia"}, {295, 295, "Liechtenstein"},
  {297, 297, "Montenegro"}, {302, 302, "Canada"}, {308, 308, "Saint Pierre and Miquelon"},
  {310, 310, "United States"}, {311, 310, "United States"}, {312, 310, "United States"},
  {313, 310, "United States"}, {314, 310, "United States"}, {315, 310, "United States"},
  {316, 310, "United States"}, {317, 310, "United States"}, {318, 310, "United States"},
  {319, 310, "United States"}, {330, 330, "Puerto Rico"}, {332, 332, "US Virgin Islands"},
  {334, 334, "Mexico"}, {338, 338, "Jamaica"}, {340, 340, "French Antilles"}, {342, 342, "Barbados"},
  {344, 344, "Antigua and Barbuda"}, {346, 346, "Cayman Islands"}, {348, 348, "British Virgin Islands"},
  {350, 350, "Bermuda"}, {352, 352, "Grenada"}, {354, 354, "Montserrat"}, {356, 356, "Saint Kitts and Nevis"},
  {358, 358, "Saint Lucia"}, {360, 360, "Saint Vincent"}, {362, 362, "Curacao"}, {363, 363, "Aruba"},
  {364, 364, "Bahamas"}, {365, 365, "Anguilla"}, {366, 366, "Dominica"}, {368, 368, "Cuba"},
  {370, 370, "Dominican Republic"}, {372, 372, "Haiti"}, {374, 374, "Trinidad and Tobago"},
  {376, 376, "Turks and Caicos"}, {400, 400, "Azerbaijan"}, {401, 401, "Kazakhstan"}, {402, 402, "Bhutan"},
  {404, 404, "India"}, {405, 404, "India"}, {410, 410, "Pakistan"}, {412, 412, "Afghanistan"},
  {413, 413, "Sri Lanka"}, {414, 414, "Myanmar"}, {415, 415, "Lebanon"}, {416, 416, "Jordan"},
  {417, 417, "Syria"}, {418, 418, "Iraq"}, {419, 419, "Kuwait"}, {420, 420, "Saudi Arabia"},
  {421, 421, "Yemen"}, {422, 422, "Oman"}, {424, 424, "United Arab Emirates"}, {425, 425, "Israel"},
  {426, 426, "Bahrain"}, {427, 427, "Qatar"}, {428, 428, "Mongolia"}, {429, 429, "Nepal"},
  {432, 432, "Iran"}, {434, 434, "Uzbekistan"}, {436, 436, "Tajikistan"}, {437, 437, "Kyrgyzstan"},
  {438, 438, "Turkmenistan"}, {440, 440, "Japan"}, {441, 440, "Japan"}, {450, 450, "South Korea"},
  {452, 452, "Vietnam"}, {454, 454, "Hong Kong"}, {455, 455, "Macao"}, {456, 456, "Cambodia"},
  {457, 457, "Laos"}, {460, 460, "China"}, {466, 466, "Taiwan"}, {470, 470, "Bangladesh"},
  {472, 472, "Maldives"}, {502, 502, "Malaysia"}, {505, 505, "Australia"}, {510, 510, "Indonesia"},
  {514, 514, "Timor-Leste"}, {515, 515, "Philippines"}, {520, 520, "Thailand"}, {525, 525, "Singapore"},
  {528, 528, "Brunei"}, {530, 530, "New Zealand"}, {537, 537, "Papua New Guinea"}, {539, 539, "Tonga"},
  {540, 540, "Solomon Islands"}, {541, 541, "Vanuatu"}, {542, 542, "Fiji"}, {544, 544, "American Samoa"},
  {546, 546, "New Caledonia"}, {547, 547, "French Polynesia"}, {549, 549, "Samoa"}, {602, 602, "Egypt"},
  {603, 603, "Algeria"}, {604, 604, "Morocco"}, {605, 605, "Tunisia"}, {606, 606, "Libya"},
  {607, 607, "Gambia"}, {608, 608, "Senegal"}, {609, 609, "Mauritania"}, {610, 610, "Mali"},
  {611, 611, "Guinea"}, {612, 612, "Ivory Coast"}, {613, 613, "Burkina Faso"}, {614, 614, "Niger"},
  {615, 615, "Togo"}, {616, 616, "Benin"}, {617, 617, "Mauritius"}, {618, 618, "Liberia"},
  {619, 619, "Sierra Leone"}, {620, 620, "Ghana"}, {621, 621, "Nigeria"}, {622, 622, "Chad"},
  {624, 624, "Cameroon"}, {625, 625, "Cape Verde"}, {630, 630, "DR Congo"}, {634, 634, "Sudan"},
  {636, 636, "Ethiopia"}, {639, 639, "Kenya"}, {640, 640, "Tanzania"}, {641, 641, "Uganda"},
  {643, 643, "Mozambique"}, {645, 645, "Zambia"}, {646, 646, "Madagascar"}, {647, 647, "Reunion"},
  {648, 648, "Zimbabwe"}, {649, 649, "Namibia"}, {650, 650, "Malawi"}, {651, 651, "Lesotho"},
  {652, 652, "Botswana"}, {653, 653, "Eswatini"}, {655, 655, "South Africa"}, {702, 702, "Belize"},
  {704, 704, "Guatemala"}, {706, 706, "El Salvador"}, {708, 708, "Honduras"}, {710, 710, "Nicaragua"},
  {712, 712, "Costa Rica"}, {714, 714, "Panama"}, {716, 716, "Peru"}, {722, 722, "Argentina"},
  {724, 724, "Brazil"}, {730, 730, "Chile"}, {732, 732, "Colombia"}, {734, 734, "Venezuela"},
  {736, 736, "Bolivia"}, {738, 738, "Guyana"}, {740, 740, "Ecuador"}, {744, 744, "Paraguay"},
  {746, 746, "Suriname"}, {748, 748, "Uruguay"}, {750, 750, "Falkland Islands"},
};
static const int MCC_COUNT = sizeof(MCC_TABLE) / sizeof(MCC_TABLE[0]);

static const MccName *mccFind(uint16_t mcc) {
  int lo = 0, hi = MCC_COUNT - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    if (MCC_TABLE[mid].mcc == mcc) return &MCC_TABLE[mid];
    if (MCC_TABLE[mid].mcc < mcc) lo = mid + 1; else hi = mid - 1;
  }
  return nullptr;
}

const char *tgDirCountryName(uint16_t mcc) {
  const MccName *m = mccFind(mcc);
  return m ? m->name : nullptr;
}

uint16_t tgDirGroupOfMcc(uint16_t mcc) {
  const MccName *m = mccFind(mcc);
  if (m) return m->main;
  return (mcc >= 200 && mcc <= 799) ? mcc : TGDIR_OTHER;   // a country code we have no name for
}

// First 3 digits of a talkgroup with 4 or more digits
static uint16_t tgPrefix(uint32_t tg) {
  while (tg >= 1000) tg /= 10;
  return (uint16_t)tg;
}

static uint16_t groupOf(uint32_t tg) {
  if (tg < 1000) return TGDIR_WORLDWIDE;
  return tgDirGroupOfMcc(tgPrefix(tg));
}

// A 3-digit talkgroup that is a country code (724 Brazil) is in Worldwide and in its country
bool tgDirInGroup(uint32_t tg, uint16_t key) {
  if (key == TGDIR_WORLDWIDE) return tg < 1000;
  if (tg < 1000) return key >= 200 && tgDirGroupOfMcc((uint16_t)tg) == key && tg >= 200;
  return groupOf(tg) == key;
}

// ---- State shared with the screen / console ---------------------------------------------------
static TgDirData *volatile current = nullptr;
static TgDirData *retired = nullptr;             // the list before the last refresh (see header)
static volatile TgDirState state = TGD_EMPTY;
static volatile TgDirError lastError = TGE_NONE;
static volatile int lastHttp = 0;
static volatile bool wantLoad = false;
static bool cacheTried = false;
static bool forceLoad = false;                     // Refresh button: download even when the cache is new
static volatile bool cacheOnly = false;            // main page: load the cached list, never download

TgDirState tgDirState() { return state; }
TgDirError tgDirError() { return lastError; }
int tgDirHttpCode() { return lastHttp; }
const TgDirData *tgDirData() { return current; }

static bool clockValid(time_t now) { return now > 1700000000; }

static bool stale(const TgDirData *d) {
  time_t now = time(nullptr);
  return d && d->savedEpoch && clockValid(now) && (uint32_t)now - d->savedEpoch > TGDIR_MAX_AGE_S;
}

void tgDirRequest() {
  if (state == TGD_LOADING) return;
  if (!dirGateDue(DIRL_TG)) return;                // a failed download waits for its next try
  if (state == TGD_READY && !stale(current)) return;
  if (state != TGD_READY) state = TGD_LOADING;     // READY + old list: refreshed in the background
  cacheOnly = false;
  wantLoad = true;
}

void tgDirLoadCache() {
  if (current || cacheTried || wantLoad) return;
  cacheOnly = true;
  wantLoad = true;
}

void tgDirRefresh() {
  dirGateClearWait(DIRL_TG);
  forceLoad = true;
  cacheOnly = false;
  if (state != TGD_READY) state = TGD_LOADING;
  wantLoad = true;
}

const char *tgDirName(uint32_t tg) {
  const TgDirData *d = current;
  if (!d) return "";
  int lo = 0, hi = d->count - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    if (d->entries[mid].tg == tg) return d->entries[mid].name;
    if (d->entries[mid].tg < tg) lo = mid + 1; else hi = mid - 1;
  }
  return "";
}

static void *psAlloc(size_t n) {
  void *p = ps_malloc(n);
  return p ? p : malloc(n);                        // boards without PSRAM
}

static void freeData(TgDirData *d) {
  if (!d) return;
  free(d->entries);
  free(d);
}

static int cmpEntry(const void *a, const void *b) {
  uint32_t x = ((const TgEntry *)a)->tg, y = ((const TgEntry *)b)->tg;
  return x < y ? -1 : x > y ? 1 : 0;
}

static const char *groupSortName(uint16_t key) {
  const char *n = tgDirCountryName(key);
  return n ? n : "~";                              // countries without a name after the named ones
}

// Groups: Worldwide, the countries by name, Other
static void buildGroups(TgDirData *d) {
  d->groupCount = 0;
  auto add = [&](uint16_t key) {
    for (int i = 0; i < d->groupCount; i++) if (d->groups[i].key == key) { d->groups[i].count++; return; }
    if (d->groupCount < TGDIR_MAX_GROUPS) d->groups[d->groupCount++] = {key, 1};
  };
  add(TGDIR_WORLDWIDE); d->groups[0].count = 0;
  for (int i = 0; i < d->count; i++) {
    uint32_t tg = d->entries[i].tg;
    add(groupOf(tg));
    if (tg >= 200 && tg < 1000) {                  // a national talkgroup: also in its country
      uint16_t k = tgDirGroupOfMcc((uint16_t)tg);
      if (k >= 200) add(k);
    }
  }
  // sort the countries (index 1 ..) by name, numbers for the same name; Other last
  for (int a = 2; a < d->groupCount; a++)
    for (int b = a; b > 1; b--) {
      TgGroup &x = d->groups[b - 1], &y = d->groups[b];
      bool xOther = x.key == TGDIR_OTHER, yOther = y.key == TGDIR_OTHER;
      int c = strcmp(groupSortName(x.key), groupSortName(y.key));
      bool swap = xOther ? !yOther : (!yOther && (c > 0 || (c == 0 && x.key > y.key)));
      if (!swap) break;
      TgGroup t = x; x = y; y = t;
    }
}

// ---- Cache in LittleFS ------------------------------------------------------------------------
static TgDirData *loadCache() {
  File f = LittleFS.open(TGDIR_CACHE, "r");
  if (!f) return nullptr;
  uint32_t hdr[4];
  TgDirData *d = nullptr;
  if (f.read((uint8_t *)hdr, sizeof(hdr)) == sizeof(hdr) && hdr[0] == TGDIR_MAGIC && hdr[1] == TGDIR_FORMAT &&
      hdr[3] > 0 && hdr[3] <= (uint32_t)TGDIR_MAX_ENTRIES &&
      f.size() == sizeof(hdr) + hdr[3] * sizeof(TgEntry)) {
    d = (TgDirData *)psAlloc(sizeof(TgDirData));
    TgEntry *e = (TgEntry *)psAlloc(hdr[3] * sizeof(TgEntry));
    if (d && e && f.read((uint8_t *)e, hdr[3] * sizeof(TgEntry)) == hdr[3] * sizeof(TgEntry)) {
      d->savedEpoch = hdr[2];
      d->count = hdr[3];
      d->entries = e;
      for (int i = 0; i < d->count; i++) d->entries[i].name[sizeof(d->entries[i].name) - 1] = 0;
      buildGroups(d);
    } else {
      free(e); free(d); d = nullptr;
    }
  }
  f.close();
  return d;
}

static void saveCache(const TgDirData *d) {
  File f = LittleFS.open(TGDIR_CACHE, "w");
  if (!f) { addLogMessage("[TG list] Cannot write the cache to LittleFS"); return; }
  uint32_t hdr[4] = {TGDIR_MAGIC, TGDIR_FORMAT, d->savedEpoch, (uint32_t)d->count};
  bool ok = f.write((const uint8_t *)hdr, sizeof(hdr)) == sizeof(hdr) &&
            f.write((const uint8_t *)d->entries, d->count * sizeof(TgEntry)) == d->count * sizeof(TgEntry);
  f.close();
  if (!ok) { LittleFS.remove(TGDIR_CACHE); addLogMessage("[TG list] LittleFS full: list not cached"); }
}

// ---- Download: a small streaming parser for {"<tg>":"<name>", ...} (no 45 KB string in RAM) ----
struct TgParser {
  enum { SEEK_KEY, KEY, SEEK_VALUE, VALUE, ESC, UHEX } st = SEEK_KEY;
  uint32_t key = 0; bool keyOk = true;
  char name[sizeof(TgEntry::name)]; int nameLen = 0;
  uint32_t uhex = 0; int uDigits = 0;
  TgEntry *e = nullptr; int count = 0, cap = 0;
  bool oom = false;

  void putUtf8(uint32_t cp) {
    char b[4]; int n;
    if (cp < 0x80)       { b[0] = (char)cp; n = 1; }
    else if (cp < 0x800) { b[0] = 0xC0 | (cp >> 6); b[1] = 0x80 | (cp & 0x3F); n = 2; }
    else                 { b[0] = 0xE0 | (cp >> 12); b[1] = 0x80 | ((cp >> 6) & 0x3F); b[2] = 0x80 | (cp & 0x3F); n = 3; }
    if (nameLen + n < (int)sizeof(name)) { memcpy(name + nameLen, b, n); nameLen += n; }
    else nameLen = sizeof(name);                   // full: drop the rest (never half a character)
  }
  void putRaw(char c) {                            // UTF-8 bytes as they come, cut on a character start
    if (nameLen >= (int)sizeof(name) - 1) { nameLen = sizeof(name); return; }
    uint8_t u = (uint8_t)c;
    if (u >= 0xC0) {                               // start of a multi-byte character: room for all of it?
      int n = u >= 0xF0 ? 4 : u >= 0xE0 ? 3 : 2;
      if (nameLen + n >= (int)sizeof(name)) { nameLen = sizeof(name); return; }
    }
    name[nameLen++] = c;
  }
  void finish() {
    if (!keyOk || key == 0 || key > 16776415) return;
    int n = min(nameLen, (int)sizeof(name) - 1);
    while (n > 0 && name[n - 1] == ' ') n--;
    if (count == cap) {
      int ncap = cap ? cap * 2 : 2048;
      if (ncap > TGDIR_MAX_ENTRIES) ncap = TGDIR_MAX_ENTRIES;
      if (count >= ncap) return;
      TgEntry *ne = (TgEntry *)ps_realloc(e, ncap * sizeof(TgEntry));
      if (!ne) ne = (TgEntry *)realloc(e, ncap * sizeof(TgEntry));
      if (!ne) { oom = true; return; }
      e = ne; cap = ncap;
    }
    e[count].tg = key;
    memcpy(e[count].name, name, n);
    e[count].name[n] = 0;
    count++;
  }
  void feed(char c) {
    switch (st) {
      case SEEK_KEY:   if (c == '"') { st = KEY; key = 0; keyOk = true; } break;
      case KEY:
        if (c == '"') st = SEEK_VALUE;
        else if (c >= '0' && c <= '9' && key < 100000000UL) key = key * 10 + (c - '0');
        else keyOk = false;
        break;
      case SEEK_VALUE: if (c == '"') { st = VALUE; nameLen = 0; } break;
      case VALUE:
        if (c == '"') { finish(); st = SEEK_KEY; }
        else if (c == '\\') st = ESC;
        else putRaw(c);
        break;
      case ESC:
        st = VALUE;
        if (c == 'u') { st = UHEX; uhex = 0; uDigits = 0; }
        else if (c == 'n' || c == 'r' || c == 't') putRaw(' ');
        else putRaw(c);                            // \" \\ \/
        break;
      case UHEX: {
        int v = (c >= '0' && c <= '9') ? c - '0' : (c >= 'a' && c <= 'f') ? c - 'a' + 10
              : (c >= 'A' && c <= 'F') ? c - 'A' + 10 : -1;
        if (v < 0) { st = VALUE; break; }
        uhex = (uhex << 4) | v;
        if (++uDigits == 4) {
          st = VALUE;
          if (uhex >= 0xD800 && uhex <= 0xDFFF) { if (uhex < 0xDC00) putUtf8('?'); }   // surrogates: one '?'
          else putUtf8(uhex);
        }
        break;
      }
    }
  }
};

static bool networkUp() { return WiFi.status() == WL_CONNECTED || ethConnected; }

static TgDirData *download() {
  lastHttp = 0;
  if (!networkUp()) { lastError = TGE_NO_NETWORK; return nullptr; }
  WiFiClientSecure client;
  client.setInsecure();                            // public, read-only list (like the RadioID lookup)
  HTTPClient http;
  http.setConnectTimeout(8000);
  http.setTimeout(15000);
  http.begin(client, TGDIR_URL);
  http.setUserAgent("esp32-mmdvm-hotspot");
  int code = http.GET();
  lastHttp = code;
  if (code != 200) {
    http.end();
    lastError = TGE_HTTP;
    addLogMessage("[TG list] BrandMeister answered " + String(code));
    return nullptr;
  }
  TgParser p;
  WiFiClient *s = http.getStreamPtr();
  int len = http.getSize();                        // -1 = chunked / unknown
  size_t got = 0;
  uint8_t buf[512];
  unsigned long lastData = millis();
  while ((len < 0 || got < (size_t)len) && millis() - lastData < 15000 && !p.oom) {
    size_t avail = s->available();
    if (!avail) { if (!http.connected()) break; delay(2); continue; }
    size_t n = s->read(buf, min(avail, sizeof(buf)));
    if (!n) continue;
    lastData = millis();
    got += n;
    for (size_t i = 0; i < n; i++) p.feed((char)buf[i]);
  }
  http.end();
  if (p.oom) { free(p.e); lastError = TGE_MEMORY; return nullptr; }
  if (p.count < 50 || (len > 0 && got < (size_t)len)) {
    free(p.e);
    lastError = TGE_PARSE;
    addLogMessage("[TG list] Incomplete answer from BrandMeister (" + String(got) + " bytes, " + String(p.count) + " talkgroups)");
    return nullptr;
  }
  TgDirData *d = (TgDirData *)psAlloc(sizeof(TgDirData));
  if (!d) { free(p.e); lastError = TGE_MEMORY; return nullptr; }
  qsort(p.e, p.count, sizeof(TgEntry), cmpEntry);
  time_t now = time(nullptr);
  d->savedEpoch = clockValid(now) ? (uint32_t)now : 0;
  d->count = p.count;
  d->entries = p.e;
  buildGroups(d);
  addLogMessage("[TG list] " + String(d->count) + " BrandMeister talkgroups in " + String(d->groupCount) +
                " groups (" + String(got) + " bytes)");
  return d;
}

static void install(TgDirData *d) {
  freeData(retired);                               // two refreshes ago: nobody holds it any more
  retired = current;
  current = d;
  lastError = TGE_NONE;
  state = TGD_READY;
}

// ---- Web server task ----------------------------------------------------------------------------
void processTgDirectory() {
  if (!wantLoad) return;
  wantLoad = false;
  if (!current && !cacheTried) {                   // first time: the copy in LittleFS
    cacheTried = true;
    TgDirData *d = loadCache();
    if (d) {
      install(d);
      addLogMessage("[TG list] " + String(d->count) + " talkgroups from the cache");
      if (!stale(d) && !forceLoad) return;
      if (!cacheOnly) addLogMessage(forceLoad ? "[TG list] Refresh asked: downloading" : "[TG list] Cache is older than 7 days: downloading again");
    }
  }
  if (cacheOnly) {                                 // the main page only reads the cache: no download
    cacheOnly = false;
    return;
  }
  if (!dirGateOpen(DIRL_TG)) { wantLoad = true; return; }   // radio busy / low RAM: ask again later
  forceLoad = false;
  TgDirData *d = download();
  dirGateDone(DIRL_TG, d != nullptr);
  if (d) {
    saveCache(d);
    install(d);
  } else if (current) {
    state = TGD_READY;                             // keep the old list
    addLogMessage("[TG list] Refresh failed, the cached list stays");
  } else {
    state = TGD_FAILED;
  }
}
