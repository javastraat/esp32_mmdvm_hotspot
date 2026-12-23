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
 * web_handlers_bmapi.h - BrandMeister / TGIF Manager routes (card on the DMR page)
 *
 *   GET  /api/bm/state     cached result (no network call)
 *   POST /api/bm/refresh   read the static (and dynamic) talkgroups
 *   POST /api/bm/add       tg=<n>&slot=<0-2>
 *   POST /api/bm/del       tg=<n>&slot=<0-2>
 *   POST /api/bm/drop      drop the dynamic talkgroups (BrandMeister)
 *   POST /api/bm/key       net=bm|tgif&key=<key> (empty key + clear=1 removes it); never read back
 * Behind the global login like every other route.
 *
 * Ported from fernandofatech's (Fernando Francisco Azevedo, PU2TQF) Community Edition fork
 * (github.com/fernandofatech/esp32-mmdvm-hotspot-ce), all credit to him.
 */
#pragma once

void registerBmApiRoutes();
