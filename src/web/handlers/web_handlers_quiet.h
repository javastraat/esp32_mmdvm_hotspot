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
 * web_handlers_quiet.h - Quiet hours (system_quiet.h, card on the Hotspot Config page)
 *
 *   GET  /api/quiet-hours    on, from, to, now (quiet at this moment), clock
 *   POST /api/quiet-hours    on=<0|1>&from=<hh:mm>&to=<hh:mm>, applies at once
 * Behind the global login like every other route.
 */
#pragma once

void registerQuietRoutes();
