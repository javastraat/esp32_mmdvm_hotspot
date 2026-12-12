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
 * system_p25nxdndir.h - P25 and NXDN reflector lists and the NXDN id -> callsign lookup
 * Ported from fernandofatech's Community Edition fork (9a98529), all credit to him.
 *
 * The public lists (P25_Hosts.txt, NXDN_Hosts.txt from pistar.uk, about 500 reflectors each) are
 * downloaded over HTTPS, parsed while they stream in, kept in PSRAM sorted by number and cached in
 * LittleFS for 7 days, like the YSF list (system_ysfdir.cpp). Everything that touches the network runs
 * in the web server task (processP25NxdnDirectories()).
 *
 * Names: P25 radio ids are DMR ids, so P25 uses the DMR lookup (cache, SD database, radioid.net).
 * NXDN ids (16 bits) have their own radioid.net database: looked up here, cached in RAM.
 */
#pragma once
#include <Arduino.h>
#include "src/mmdvm/tgrefl_logic.h"

enum RefDirKind : uint8_t { RFD_P25 = 0, RFD_NXDN = 1 };
enum RefDirState : uint8_t { RFD_EMPTY, RFD_LOADING, RFD_READY, RFD_FAILED };

struct RefDirData {
  uint32_t savedEpoch;
  int count;
  TgReflector *entries;                            // sorted by number
};

void             refDirRequest(RefDirKind k);        // load (cache or download); refresh when older than 7 days
void             refDirRefresh(RefDirKind k);        // download now, even when the cache is new (Server Lists page)
RefDirState       refDirState(RefDirKind k);
int              refDirHttpCode(RefDirKind k);
const RefDirData *refDirData(RefDirKind k);           // nullptr until loaded; stays valid until the next refresh
const TgReflector *refDirFind(RefDirKind k, uint32_t id);
// Up to max reflectors whose number or host contains `text`
int              refDirSearch(RefDirKind k, const char *text, const TgReflector **out, int max);

// NXDN caller names from radioid.net (by NXDN id). Request when a call starts, read while cached.
void             nxdnNameRequest(uint16_t id);
bool             nxdnNameLookup(uint16_t id, String &callsign, String &name, String &city, String &country);

void             processP25NxdnDirectories();      // web server task
