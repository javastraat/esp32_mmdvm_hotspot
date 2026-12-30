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
 * web_handlers_quiet.cpp - Quiet hours, see web_handlers_quiet.h
 */
#include "src/web/handlers/web_handlers_quiet.h"
#include <time.h>
#include "src/system/system_quiet.h"
#include "src/system/system_webserver.h"

void registerQuietRoutes() {
  server.on("/api/quiet-hours", HTTP_GET, []() {
    QuietHours q = quietHoursGet();
    char from[8], to[8], json[120];
    quietText(q.from, from, sizeof(from));
    quietText(q.to, to, sizeof(to));
    snprintf(json, sizeof(json), "{\"on\":%s,\"from\":\"%s\",\"to\":\"%s\",\"now\":%s,\"clock\":%s}", q.on ? "true" : "false", from, to,
             quietHoursNow() ? "true" : "false", time(nullptr) >= 1600000000 ? "true" : "false");
    server.send(200, "application/json", json);
  });

  server.on("/api/quiet-hours", HTTP_POST, []() {
    int from = quietMinutes(server.arg("from").c_str()), to = quietMinutes(server.arg("to").c_str());
    if (from < 0 || to < 0) { server.send(400, "text/plain", "Fill in both times, for example 23:00 and 07:00"); return; }
    if (from == to) { server.send(400, "text/plain", "From and to must be different"); return; }
    QuietHours q;
    q.on = server.arg("on") == "1";
    q.from = (uint16_t)from;
    q.to = (uint16_t)to;
    bool ok = quietHoursSet(q);
    server.send(ok ? 200 : 500, "text/plain", ok ? (q.on ? "Saved. Quiet hours are on" : "Saved. Quiet hours are off") : "Could not be saved (settings memory full?)");
  });
}
