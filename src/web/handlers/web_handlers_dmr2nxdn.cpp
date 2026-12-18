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
 * web_handlers_dmr2nxdn.cpp - DMR > NXDN cross mode routes. Same login as every other page (the global
 * auth middleware in system_webserver.cpp).
 *
 *   GET  /api/dmr2nxdn-status        reflector, link, the radio's talkgroup, NXDN ID, counters, last note
 *   POST /api/dmr2nxdn-tg   tg=9     the DMR talkgroup the radio hears the reflector on (saved)
 *   POST /api/dmr2nxdn-id   id=1234  the user's NXDN ID on the reflector (1-65519, 0 = default; saved)
 * The reflector: /api/nxdn-link (the NXDN page's). Making the mode active: POST /api/mode-select mode=dmr2nxdn
 */
#include "src/web/handlers/web_handlers_dmr2nxdn.h"
#include "src/system/system_webserver.h"
#include "src/mmdvm/mmdvm_dmr2nxdn.h"

void registerDmr2NxdnRoutes() {
  server.on("/api/dmr2nxdn-status", HTTP_GET, []() { server.send(200, "application/json", dmr2nxdnStatusJson()); });
  server.on("/api/dmr2nxdn-tg", HTTP_POST, []() {
    long tg = server.arg("tg").toInt();
    if (!dmr2nxdnSetRadioTg((uint32_t)(tg > 0 ? tg : 0))) {
      server.send(400, "text/plain", "ERROR: talkgroup 1-16776415 (not 4000 or 9990)");
      return;
    }
    server.send(200, "text/plain", "The radio hears the reflector on TG " + String(tg));
  });
  server.on("/api/dmr2nxdn-id", HTTP_POST, []() {
    String a = server.arg("id");
    a.trim();
    long id = a.length() ? a.toInt() : 0;
    if (id < 0 || !dmr2nxdnSetNxdnId((uint32_t)id)) {
      server.send(400, "text/plain", "ERROR: NXDN ID 1-65519 (empty = default)");
      return;
    }
    server.send(200, "text/plain", "NXDN ID " + String(dmr2nxdnNxdnId()) + (id ? "" : " (default)"));
  });
}
