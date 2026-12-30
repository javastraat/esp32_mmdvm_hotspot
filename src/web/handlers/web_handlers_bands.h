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
 * web_handlers_bands.h - Band conditions (system_bands.h)
 *
 *   GET  /api/bands         the switch and the data
 *   POST /api/bands on=0|1  switch it on or off
 */
#pragma once

void registerBandsRoutes();
