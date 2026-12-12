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
 * system_m17dir.h - M17 reflector directory (mrefd reflectors)
 *
 * The host file Pi-Star uses (pistar.uk M17_Hosts.txt, about 180 reflectors, built from dvref.com) is
 * downloaded over HTTPS, kept in PSRAM sorted by name and cached in LittleFS for 7 days, like the D-Star
 * list (system_dstardir). Network work runs in the web server task (processM17Directory()).
 *
 * Ported from fernandofatech's (Fernando) Community Edition fork
 * (github.com/fernandofatech/esp32-mmdvm-hotspot-ce, commits 082e0e7..c89eb91): all credit to him.
 */
#pragma once
#include <Arduino.h>
#include "src/mmdvm/m17_codec.h"

struct M17DirData {
  uint32_t savedEpoch;
  int count;
  M17Reflector *entries;                           // sorted by name
};

enum M17DirState : uint8_t { M7D_EMPTY, M7D_LOADING, M7D_READY, M7D_FAILED };

void                 m17DirRequest();              // load (cache or download); refresh when older than 7 days
void                 m17DirRefresh();              // download now, even when the cache is new (Server Lists page)
M17DirState          m17DirState();
int                  m17DirHttpCode();
const M17DirData    *m17DirData();                 // nullptr until loaded; stays valid until the next refresh
const M17Reflector  *m17DirFind(const char *name); // "M17-XOR" / "XOR"; nullptr when unknown

void                 processM17Directory();        // web server task
