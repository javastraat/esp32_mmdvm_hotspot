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
 * system_fcsdir.h - FCS room directory (names of the rooms of each FCS server)
 * Ported from fernandofatech's Community Edition fork (9a98529), all credit to him.
 *
 * The room list (pistar.uk FCS_Hosts.txt, about 3000 lines, half of them unused "nn" rooms) is
 * downloaded over HTTPS, parsed while it streams in, kept in PSRAM sorted by room number (only the
 * rooms with a name), and cached in LittleFS for 7 days with the same free-space guard as the YSF
 * list. It only adds names: when the list cannot be loaded the built-in server list
 * (FCS_KNOWN_SERVERS) still lets the user type any room. Network work runs in the web server task
 * (processFcsDirectory(), called next to processYsfDirectory()).
 */
#pragma once
#include <Arduino.h>
#include "src/mmdvm/fcs_codec.h"

static const int FCSDIR_MAX_SERVERS = 64;

struct FcsDirData {
  uint32_t savedEpoch;
  int count;
  FcsRoom *rooms;                                  // named rooms, sorted by number
  int serverCount;
  uint16_t servers[FCSDIR_MAX_SERVERS];            // built-in servers + servers in the list, sorted
  uint16_t serverRooms[FCSDIR_MAX_SERVERS];        // named rooms per server
};

enum FcsDirState : uint8_t { FSD_EMPTY, FSD_LOADING, FSD_READY, FSD_FAILED };

void              fcsDirRequest();                 // load (cache or download); refresh when older than 7 days
void              fcsDirRefresh();                 // download now, even when the cache is new (Server Lists page)
FcsDirState       fcsDirState();
const FcsDirData *fcsDirData();                    // nullptr until loaded (or after a failed download
                                                   // a list with the built-in servers and no names)
const FcsRoom    *fcsDirFind(uint32_t room);       // nullptr when the room has no name in the list
// Range of one server's rooms in rooms[] (sorted by number). Returns the count.
int               fcsDirServerRooms(uint16_t server, int &first);
// Up to max rooms whose number ("FCS00290", "002-90") or name contains `text` (case-insensitive)
int               fcsDirSearch(const char *text, const FcsRoom **out, int max);

void              processFcsDirectory();           // web server task
