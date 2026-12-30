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
 * system_watchlist.h - Watch list: a message when a callsign, talkgroup or reflector is heard
 *
 * Reads the call list of the main page (system_activity.h), so it works in every mode: whoever is shown
 * there is seen here. The rules are in watchlist_logic.h. NVS "mmdvm/watchlist" (one string), so the
 * configuration export and the snapshots carry the list. "Last heard" is kept in RAM only.
 * Screen: a star on the call screen of the TFT, a notice after the call on an OLED. Telegram: at once.
 * Pager: a page to your own number; it waits in the POCSAG queue until the call is over.
 */
#pragma once
#include <Arduino.h>
#include "src/system/watchlist_logic.h"

void        watchListLoad(const String &text);     // loadSettings()
int         watchListGet(WatchEntry *out);         // out[WATCH_MAX]
WatchResult watchListAdd(const String &text, uint8_t ways);   // also: other ways for an existing entry
bool        watchListRemove(const String &text);
const char *watchListResultText(WatchResult r);
uint8_t     watchListStars(const WatchCall &c);    // WatchStar bits for the call screen, any task
enum WatchPager : uint8_t { WATCH_PAGER_READY, WATCH_PAGER_OFF, WATCH_PAGER_NO_NUMBER };
WatchPager  watchListPager();                      // can a page go out now?
uint32_t    watchListRic();                        // your own pager number (also for the net reminder)
void        processWatchList();                    // web server loop: looks at the calls, once a second
