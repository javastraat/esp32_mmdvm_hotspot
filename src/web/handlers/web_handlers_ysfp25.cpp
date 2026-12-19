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
 * web_handlers_ysfp25.cpp - C4FM > P25 and P25 > YSF cross mode routes. Same login as every other page.
 *   GET /api/ysf2p25-status   C4FM > P25: reflector, link, NAC, the user's DMR ID, counters, last note
 *   GET /api/p252ysf-status   P25 > YSF: reflector, link, NAC, the radio's P25 talkgroup, counters, last note
 * The settings are the other pages': the P25 reflector (/api/p25-link) and NAC (/api/p25-settings), the YSF reflector
 * (/api/ysf-link). Making a mode active: POST /api/mode-select mode=ysf2p25 / p252ysf.
 */
#include "src/web/handlers/web_handlers_ysfp25.h"
#include "src/system/system_webserver.h"
#include "src/mmdvm/mmdvm_ysf2p25.h"
#include "src/mmdvm/mmdvm_p252ysf.h"

void registerYsfP25Routes() {
  server.on("/api/ysf2p25-status", HTTP_GET, []() { server.send(200, "application/json", ysf2p25StatusJson()); });
  server.on("/api/p252ysf-status", HTTP_GET, []() { server.send(200, "application/json", p252ysfStatusJson()); });
}
