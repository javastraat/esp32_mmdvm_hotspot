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
 * web_handlers_watchlist.h - Watch list (system_watchlist.h)
 *
 *   GET  /api/watchlist        the list, with when each entry was last heard
 *   POST /api/watchlist-add    text=<callsign, talkgroup or reflector>
 *   POST /api/watchlist-set    text=<entry>&ways=<bits: 1 screen, 2 Telegram, 4 pager>
 *   POST /api/watchlist-del    text=<entry>
 * Behind the global login like every other route.
 */
#pragma once

void registerWatchListRoutes();
