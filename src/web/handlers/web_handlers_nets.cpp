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
 * web_handlers_nets.cpp - Net reminder, see web_handlers_nets.h
 */
#include "src/web/handlers/web_handlers_nets.h"
#include <vector>
#include "src/mmdvm/mmdvm_dmr.h"             // dmrTextState()
#include "src/services/service_telegram.h"
#include "src/system/system_nets.h"
#include "src/system/system_watchlist.h"     // watchListPager()
#include "src/system/system_webserver.h"

String jsonEscape(const String &s);          // sdcard_handlers.cpp

static void sendResult(NetResult r, const char *text = nullptr) {
  bool ok = r == NET_ADDED || r == NET_SAVED;
  server.send(ok ? 200 : 400, "text/plain", ok && text ? text : netsResultText(r));
}

static uint32_t argId() { return (uint32_t)strtoul(server.arg("id").c_str(), nullptr, 10); }

// A number from the form, -1 = not a number
static int argNumber(const char *name) {
  String s = server.arg(name);
  return watchDigits(s.c_str()) && s.length() < 5 ? (int)s.toInt() : -1;
}

void registerNetsRoutes() {
  server.on("/api/nets", HTTP_GET, []() {
    std::vector<NetEntry> e(NETS_MAX);
    int n = netsGet(e.data()), wday = 0, minute = 0;
    bool clock = netsClock(wday, minute);
    char hhmm[8];
    quietText((uint16_t)minute, hhmm, sizeof(hhmm));
    String j;
    j.reserve(100 + n * 170);
    j = "{\"max\":" + String(NETS_MAX) + ",\"telegram\":" + (telegramEnabled ? "true" : "false") + ",\"pager\":" +
        String((int)watchListPager()) + ",\"dmr\":" + String((int)dmrTextState()) + ",\"clock\":" + (clock ? "true" : "false") + ",\"day\":" + String(wday ? wday : 7) + ",\"time\":\"" + hhmm + "\",\"items\":[";
    for (int i = 0; i < n; i++) {
      quietText(e[i].minute, hhmm, sizeof(hhmm));
      if (i) j += ',';
      j += "{\"id\":" + String(e[i].id) + ",\"day\":" + String(e[i].day) + ",\"time\":\"" + hhmm + "\",\"before\":" +
           String(e[i].before) + ",\"w\":" + String(e[i].ways) + ",\"in\":" + String(clock ? netMinutesTo(e[i], wday, minute) : -1) +
           ",\"where\":\"" + jsonEscape(e[i].where) + "\",\"name\":\"" + jsonEscape(e[i].name) + "\"}";
    }
    server.send(200, "application/json", j + "]}");
  });

  server.on("/api/nets-save", HTTP_POST, []() {
    uint32_t id = argId();
    int ways = WATCH_DEFAULT;                // a changed net keeps its ways
    std::vector<NetEntry> l(NETS_MAX);
    int at = netFind(l.data(), netsGet(l.data()), id);
    if (at >= 0) ways = l[at].ways;
    NetEntry e;
    NetResult r = netMake(argNumber("day"), server.arg("time").c_str(), argNumber("before"), ways,
                          server.arg("where").c_str(), server.arg("name").c_str(), e);
    sendResult(r == NET_ADDED ? netsPut(id, e) : r);
  });

  server.on("/api/nets-set", HTTP_POST, []() { sendResult(netsSetWays(argId(), (uint8_t)server.arg("ways").toInt())); });
  server.on("/api/nets-del", HTTP_POST, []() { sendResult(netsRemove(argId()), "Removed"); });
}
