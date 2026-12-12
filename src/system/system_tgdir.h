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
 * system_tgdir.h - BrandMeister talkgroup directory (talkgroup names)
 *
 *   - The list comes from https://api.brandmeister.network/v2/talkgroup ({"<tg>":"<name>",...}),
 *     is kept in PSRAM sorted by number and cached in LittleFS (/bm_tg.bin), refreshed after 7 days.
 *   - Talkgroups are grouped by region: Worldwide (below 1000), one group per country (the first
 *     3 digits of a talkgroup with 4 or more digits are the country code, MCC), and "Other".
 * Downloads run in the web server task (enough internal RAM for HTTPS, like the online update); the
 * web pages and the screen only ask for them and read the state.
 * Ported from fernandofatech's Community Edition fork (9a98529), all credit to him (his RadioID
 * private-call lookup is not part of this port).
 */
#pragma once
#include <Arduino.h>

struct TgEntry { uint32_t tg; char name[28]; };          // name: UTF-8, cut on a character boundary

// Group keys: 0 = Worldwide (TG < 1000), 1 = Other (no country code), else the country code (MCC)
static const uint16_t TGDIR_WORLDWIDE = 0;
static const uint16_t TGDIR_OTHER = 1;
static const int TGDIR_MAX_GROUPS = 160;
struct TgGroup { uint16_t key; uint16_t count; };

struct TgDirData {
  uint32_t savedEpoch;          // when the list was downloaded (0 = clock was not set)
  int count;
  TgEntry *entries;             // sorted by number
  int groupCount;
  TgGroup groups[TGDIR_MAX_GROUPS];   // Worldwide, the countries by name, Other
};

enum TgDirState : uint8_t { TGD_EMPTY, TGD_LOADING, TGD_READY, TGD_FAILED };
enum TgDirError : uint8_t { TGE_NONE, TGE_NO_NETWORK, TGE_HTTP, TGE_PARSE, TGE_MEMORY };

void        tgDirRequest();                 // load (cache or download); refresh when older than 7 days
void        tgDirLoadCache();               // the cached list only, never a download (main page call list)
void        tgDirRefresh();                 // download now, even when the cache is new (Server Lists page)
TgDirState  tgDirState();
TgDirError  tgDirError();
int         tgDirHttpCode();                // with TGE_HTTP (negative = connection error)
// The current list, or nullptr. A refresh puts a new list in place and keeps the old one until the
// next refresh, so a pointer taken for one screen drawing stays valid.
const TgDirData *tgDirData();
const char *tgDirName(uint32_t tg);         // name in the loaded list, "" when unknown / not loaded
bool        tgDirInGroup(uint32_t tg, uint16_t key);
uint16_t    tgDirGroupOfMcc(uint16_t mcc);  // the group a country code belongs to (MCC 263 -> 262 Germany)
const char *tgDirCountryName(uint16_t mcc); // English name, nullptr when not in the table
void        processTgDirectory();           // web server task

