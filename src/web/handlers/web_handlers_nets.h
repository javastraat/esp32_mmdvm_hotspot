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
 * web_handlers_nets.h - Net reminder (system_nets.h)
 *
 *   GET  /api/nets        the list, with the minutes until each net starts
 *   POST /api/nets-save   id=<0 = new>&day=<0-7>&time=<hh:mm>&before=<minutes>&where=<talkgroup or reflector>&name=<text>
 *   POST /api/nets-set    id=<net>&ways=<bits: 1 screen, 2 Telegram, 4 pager>
 *   POST /api/nets-del    id=<net>
 * Behind the global login like every other route.
 */
#pragma once

void registerNetsRoutes();
