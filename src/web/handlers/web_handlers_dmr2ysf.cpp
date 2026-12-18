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
 * web_handlers_dmr2ysf.cpp - DMR > YSF cross mode routes. Same login as every other page (the global
 * auth middleware in system_webserver.cpp).
 *
 *   GET  /api/dmr2ysf-status        reflector, link, the radio's talkgroup, counters, last note
 *   POST /api/dmr2ysf-tg   tg=9     the talkgroup the radio hears the reflector on (saved)
 * The reflector: /api/ysf-link (the YSF page's). Making the mode active: POST /api/mode-select mode=dmr2ysf
 */
#include "src/web/handlers/web_handlers_dmr2ysf.h"
#include "src/system/system_webserver.h"
#include "src/mmdvm/mmdvm_dmr2ysf.h"

void registerDmr2YsfRoutes() {
  server.on("/api/dmr2ysf-status", HTTP_GET, []() { server.send(200, "application/json", dmr2ysfStatusJson()); });
  server.on("/api/dmr2ysf-tg", HTTP_POST, []() {
    long tg = server.arg("tg").toInt();
    if (!dmr2ysfSetRadioTg((uint32_t)(tg > 0 ? tg : 0))) {
      server.send(400, "text/plain", "ERROR: talkgroup 1-16776415 (not 4000 or 9990)");
      return;
    }
    server.send(200, "text/plain", "The radio hears the reflector on TG " + String(tg));
  });
}
