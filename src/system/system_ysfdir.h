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
 * system_ysfdir.h - YSF reflector directory and the callsign -> name lookup for YSF calls
 * Written by Fernando (fernandofatech) for this project (multi-mode core and YSF reflectors, PR #12),
 * all credit to him.
 *
 * The public reflector list (YSF_Hosts.txt, about 1800 reflectors) is downloaded over HTTPS, parsed
 * line by line while it streams in, kept in PSRAM sorted by name, and cached in LittleFS for 7 days.
 * Everything that touches the network runs in the web server task (processYsfDirectory()), so the
 * mode core task never waits on HTTPS.
 */
#pragma once
#include <Arduino.h>
#include "src/mmdvm/ysf_codec.h"

static const int YSFDIR_MAX_GROUPS = 128;
struct YsfGroup { char cc[3]; uint16_t count; };   // country prefix of the names ("BR", "US"), "" = other

struct YsfDirData {
  uint32_t savedEpoch;
  uint32_t savedRemoteSize;    // Content-Length of the source file at the last real download, 0 = unknown
  int count;
  YsfReflector *entries;                           // sorted by name (case-insensitive)
  int groupCount;
  YsfGroup groups[YSFDIR_MAX_GROUPS];              // sorted by prefix, "other" last
};

enum YsfDirState : uint8_t { YSD_EMPTY, YSD_LOADING, YSD_READY, YSD_FAILED };

void              ysfDirRequest();                 // load (cache or download); refresh when older than 7 days
void              ysfDirRefresh();                 // download now, even when the cache is new (Server Lists page)
YsfDirState       ysfDirState();
int               ysfDirHttpCode();                // last HTTP answer (negative = connection error)
const YsfDirData *ysfDirData();                    // nullptr until loaded; stays valid until the next refresh
const YsfReflector *ysfDirFind(uint32_t id);       // by number, nullptr when unknown
const YsfReflector *ysfDirFindName(const char *name);   // exact name, case-insensitive
bool              ysfDirInGroup(const YsfReflector &r, const char *cc);   // cc "" = names without prefix
// Up to max reflectors whose number, name or description contains `text` (case-insensitive)
int               ysfDirSearch(const char *text, const YsfReflector **out, int max);

// Name of a YSF caller from radioid.net (by callsign, cached). Request when a call starts; read the
// cache while it lasts. Returns true when a name is known.
void              ysfNameRequest(const char *callsign);
bool              ysfNameLookup(const char *callsign, String &name, String &city, String &country);
uint32_t          ysfDmrIdLookup(const char *callsign);   // DMR ID from the same lookup, 0 = not known

void              processYsfDirectory();           // web server task
