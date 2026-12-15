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
 * system_dmrhostdir.h - DMR master list (Homebrew servers) for the web form
 *
 * Same idea as the YSF / FCS / M17 / P25 / NXDN lists: pistar.uk DMR_Hosts.txt is downloaded over
 * HTTPS, parsed while it streams in (dmrhost_logic.h: XLX and local entries skipped, grouped by
 * network), kept in PSRAM and cached in LittleFS (/dmr_hosts.bin) for 7 days with the same free-space
 * guard as the other lists. Until it is loaded, or when it cannot be, the built-in list
 * (src/web/include/bm_servers.h) is used. Network work runs in the web server task
 * (processDmrHostDirectory()); the list is only read by web pages, which run in that task too.
 */
#pragma once
#include <Arduino.h>
#include "src/web/include/bm_servers.h"

void           dmrHostDirRequest();                 // load (cache or download); refresh when older than 7 days
void           dmrHostDirRefresh();                 // download now, even when the cache is new (Server Lists page)
bool           dmrHostDirRunning();                 // asked for or downloading right now
uint32_t       dmrHostDirSavedEpoch();              // when the loaded list was downloaded, 0 = built-in list / unknown
bool           dmrHostDirLoaded();                  // true = the downloaded list is in use
// The servers for the web form, grouped by network: the downloaded list, or the built-in one
const BMServer *dmrServerList(int &count);
const BMServer *dmrServerFind(const String &host);  // nullptr = not in the list (a custom server)
// Name of the DMR network ("BrandMeister", "TGIF", ...): the server's list group, or on a UniversalMesh
// node the network its sender reported. "" = unknown (XLX, a custom server, sender not heard yet).
String         dmrNetworkName();
// The DMR network is BrandMeister: BrandMeister talkgroup names and the Hoseline link apply (system_tgdir.h).
bool           dmrNetworkIsBrandMeister();

void           processDmrHostDirectory();           // web server task
