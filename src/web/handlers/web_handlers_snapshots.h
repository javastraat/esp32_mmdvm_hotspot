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
 * web_handlers_snapshots.h — Configuration Snapshot Save/Load Routes
 *
 * Registers four API endpoints that let the user save and restore named
 * configuration snapshots to either the SD card (/config/) or internal
 * flash (LittleFS /config/).
 *
 * Routes:
 *   GET  /api/snapshots/list?storage=sd|flash
 *   POST /api/snapshots/save?storage=sd|flash&name=<filename>
 *   POST /api/snapshots/load?storage=sd|flash&name=<filename>
 *   POST /api/snapshots/delete?storage=sd|flash&name=<filename>
 */

#ifndef WEB_HANDLERS_SNAPSHOTS_H
#define WEB_HANDLERS_SNAPSHOTS_H

#include <Arduino.h>

void registerSnapshotRoutes();

// Snapshots on flash, shared by the web page and the TFT menu
bool snapshotNameValid(const String &name);                    // letters, digits, space, - and _, at most 48
bool snapshotSaveFlash(const String &name, size_t &bytes);     // the current settings; replaces one with this name

#endif // WEB_HANDLERS_SNAPSHOTS_H
