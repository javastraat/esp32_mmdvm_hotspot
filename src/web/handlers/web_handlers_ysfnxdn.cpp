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
 * web_handlers_ysfnxdn.cpp - C4FM > NXDN and NXDN > YSF cross mode routes. Same login as every other page.
 *   GET /api/ysf2nxdn-status   C4FM > NXDN: reflector, link, the user's NXDN ID, counters, last note
 *   GET /api/nxdn2ysf-status   NXDN > YSF: reflector, link, the radio's NXDN talkgroup, counters, last note
 * The settings are the other pages': the NXDN reflector (/api/nxdn-link), the YSF reflector (/api/ysf-link),
 * the NXDN ID (/api/dmr2nxdn-id). Making a mode active: POST /api/mode-select mode=ysf2nxdn / nxdn2ysf.
 */
#include "src/web/handlers/web_handlers_ysfnxdn.h"
#include "src/system/system_webserver.h"
#include "src/mmdvm/mmdvm_ysf2nxdn.h"
#include "src/mmdvm/mmdvm_nxdn2ysf.h"

void registerYsfNxdnRoutes() {
  server.on("/api/ysf2nxdn-status", HTTP_GET, []() { server.send(200, "application/json", ysf2nxdnStatusJson()); });
  server.on("/api/nxdn2ysf-status", HTTP_GET, []() { server.send(200, "application/json", nxdn2ysfStatusJson()); });
}
