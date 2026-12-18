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
 * web_handlers_nxdn2dmr.cpp - NXDN > DMR cross mode routes. Same login as every other page (the global
 * auth middleware in system_webserver.cpp). Built like the C4FM > DMR routes (fernandofatech).
 *
 *   GET  /api/nxdn2dmr-status        DMR talkgroup, the radio's NXDN talkgroup, DMR network, counters, note
 *   POST /api/nxdn2dmr-tg   tg=91    DMR talkgroup (saved; linked at once when the mode is active)
 * Making the mode active: POST /api/mode-select mode=nxdn2dmr (web_handlers_modes.cpp)
 */
#include "src/web/handlers/web_handlers_nxdn2dmr.h"
#include "src/system/system_webserver.h"
#include "src/mmdvm/mmdvm_mode.h"
#include "src/mmdvm/mmdvm_nxdn2dmr.h"

void registerNxdn2DmrRoutes() {
  server.on("/api/nxdn2dmr-status", HTTP_GET, []() { server.send(200, "application/json", nxdn2dmrStatusJson()); });
  server.on("/api/nxdn2dmr-tg", HTTP_POST, []() {
    long tg = server.arg("tg").toInt();
    if (!nxdn2dmrSetTg((uint32_t)(tg > 0 ? tg : 0), "web")) {
      server.send(400, "text/plain", "ERROR: talkgroup 1-16776415 (not 4000 or 9990)");
      return;
    }
    server.send(200, "text/plain", String("Talkgroup ") + String(tg) +
                (mmdvmActiveMode == MMDVM_MODE_NXDN2DMR ? " (linking)" : " saved"));
  });
}
