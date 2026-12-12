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
 * system_xlxdir.h - XLX reflector directory for DMR (number, address, name/country)
 *
 * Idea from fernandofatech's Community Edition fork. Addresses from pistar.uk's XLXHosts.txt (same
 * file DMRGateway uses); names/countries merged in from the XLX registry's own reflector list
 * (XML, best-effort - connecting only needs the address). Kept in PSRAM sorted by number, cached in
 * LittleFS for 7 days (and skips the re-download when a HEAD check says the host list is still the
 * same size), same pattern as system_ysfdir. Downloads run in the web server task
 * (processXlxDirectory()).
 */
#pragma once
#include <Arduino.h>
#include "src/mmdvm/xlx_logic.h"

struct XlxDirData {
  uint32_t savedEpoch;
  uint32_t savedRemoteSize;     // Content-Length of the source file at the last real download, 0 = unknown
  int count;
  XlxReflector *entries;        // sorted by number
};

enum XlxDirState : uint8_t { XLD_EMPTY, XLD_LOADING, XLD_READY, XLD_FAILED };

void                xlxDirRequest();          // load (cache or download); refresh when older than 7 days
void                xlxDirRefresh();          // download now, even when the cache is new (Server Lists page)
XlxDirState         xlxDirState();
int                 xlxDirHttpCode();
const XlxDirData   *xlxDirData();             // nullptr until loaded; stays valid until the next refresh
const XlxReflector *xlxDirFind(const char *num);    // "950", "XLX950"; nullptr when unknown
// Up to max reflectors whose number or address contains `text` (case-insensitive)
int                 xlxDirSearch(const char *text, const XlxReflector **out, int max);

void                processXlxDirectory();    // web server task
