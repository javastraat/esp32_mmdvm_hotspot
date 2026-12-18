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
 * system_dstardir.h - D-Star reflector directory (DExtra XRF and DCS hosts; XLX names go through DCS)
 * D-Star mode ported from fernandofatech's Community Edition fork
 * (github.com/fernandofatech/esp32-mmdvm-hotspot-ce), all credit to him.
 *
 * The host files Pi-Star uses (pistar.uk DExtra_Hosts.txt and DCS_Hosts.txt, about 2800 reflectors)
 * are downloaded over HTTPS, parsed while they stream in, kept in PSRAM sorted by name and cached in
 * LittleFS for 7 days. Network work runs in the web server task (processDstarDirectory()), like the YSF
 * list. The DCS list is built from the XLX registry, so "XLX123" is found as "DCS123" (same server),
 * which is what ircDDBGateway does too.
 */
#pragma once
#include <Arduino.h>
#include "src/mmdvm/dstar_codec.h"

struct DStarDirData {
  uint32_t savedEpoch;
  int count;
  DStarReflector *entries;                         // sorted by name: DCS..., XRF...
  int dcsCount, xrfCount;
};

enum DStarDirState : uint8_t { DSD_EMPTY, DSD_LOADING, DSD_READY, DSD_FAILED };

void                  dstarDirRequest();           // load (cache or download); refresh when older than 7 days
void                  dstarDirRefresh();           // download now (Lists page Refresh button)
DStarDirState         dstarDirState();
int                   dstarDirHttpCode();
const DStarDirData   *dstarDirData();              // nullptr until loaded; stays valid until the next refresh
// By name ("DCS001", "XRF012"; "XLX123" finds DCS123, then XRF123). nullptr when unknown.
const DStarReflector *dstarDirFind(const char *name);
// Up to max reflectors whose name or host contains `text` (case-insensitive)
int                   dstarDirSearch(const char *text, const DStarReflector **out, int max);

void                  processDstarDirectory();     // web server task
