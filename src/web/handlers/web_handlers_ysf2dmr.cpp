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
 * web_handlers_ysf2dmr.cpp - C4FM > DMR cross mode routes. Same login as every other page (the global
 * auth middleware in system_webserver.cpp).
 * Ported from fernandofatech's Community Edition fork (5637ebf, C4FM > DMR), all credit to him.
 *
 *   GET  /api/ysf2dmr-status        talkgroup, DMR network, counters, last note
 *   POST /api/ysf2dmr-tg   tg=91    talkgroup (saved; linked at once when the mode is active)
 * Making the mode active: POST /api/mode-select mode=ysf2dmr (web_handlers_modes.cpp)
 */
#include "src/web/handlers/web_handlers_ysf2dmr.h"
#include "src/system/system_webserver.h"
#include "src/mmdvm/mmdvm_mode.h"
#include "src/mmdvm/mmdvm_ysf2dmr.h"

void registerYsf2DmrRoutes() {
  server.on("/api/ysf2dmr-status", HTTP_GET, []() { server.send(200, "application/json", ysf2dmrStatusJson()); });
  server.on("/api/ysf2dmr-tg", HTTP_POST, []() {
    long tg = server.arg("tg").toInt();
    if (!ysf2dmrSetTg((uint32_t)(tg > 0 ? tg : 0), "web")) {
      server.send(400, "text/plain", "ERROR: talkgroup 1-16776415 (not 4000 or 9990)");
      return;
    }
    server.send(200, "text/plain", String("Talkgroup ") + String(tg) +
                (mmdvmActiveMode == MMDVM_MODE_YSF2DMR ? " (linking)" : " saved"));
  });
}
