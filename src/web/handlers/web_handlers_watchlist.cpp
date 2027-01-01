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
 * web_handlers_watchlist.cpp - Watch list, see web_handlers_watchlist.h
 */
#include "src/web/handlers/web_handlers_watchlist.h"
#include <vector>
#include "src/mmdvm/mmdvm_dmr.h"             // dmrTextState()
#include "src/services/service_telegram.h"
#include "src/system/system_watchlist.h"
#include "src/system/system_webserver.h"

String jsonEscape(const String &s);          // sdcard_handlers.cpp

static void sendResult(WatchResult r) {
  server.send(r == WLR_ADDED || r == WLR_SAVED ? 200 : 400, "text/plain", watchListResultText(r));
}

static bool onList(const String &text) {
  std::vector<WatchEntry> e(WATCH_MAX);
  return watchFind(e.data(), watchListGet(e.data()), text.c_str()) >= 0;
}

void registerWatchListRoutes() {
  server.on("/api/watchlist", HTTP_GET, []() {
    std::vector<WatchEntry> e(WATCH_MAX);    // 2 KB: not on the stack
    int n = watchListGet(e.data());
    uint32_t now = (uint32_t)time(nullptr);
    String j;
    j.reserve(80 + n * 130);
    j = "{\"max\":" + String(WATCH_MAX) + ",\"telegram\":" + (telegramEnabled ? "true" : "false") + ",\"pager\":" +
        String((int)watchListPager()) + ",\"dmr\":" + String((int)dmrTextState()) + ",\"items\":[";
    for (int i = 0; i < n; i++) {
      if (i) j += ',';
      long ago = !e[i].heardAt ? -1 : now > e[i].heardAt ? (long)(now - e[i].heardAt) : 0;
      j += "{\"t\":\"" + jsonEscape(e[i].text) + "\",\"w\":" + String(e[i].ways) + ",\"ago\":" + String(ago) +
           ",\"who\":\"" + jsonEscape(e[i].who) + "\",\"where\":\"" + jsonEscape(e[i].where) + "\"}";
    }
    server.send(200, "application/json", j + "]}");
  });

  server.on("/api/watchlist-add", HTTP_POST, []() {
    char text[sizeof(WatchEntry::text)];     // an entry that is there already keeps its ways
    if (watchClean(server.arg("text").c_str(), text, sizeof(text)) && onList(text)) {
      server.send(200, "text/plain", "Already on the watch list");
      return;
    }
    sendResult(watchListAdd(server.arg("text"), WATCH_DEFAULT));
  });

  server.on("/api/watchlist-set", HTTP_POST, []() {
    if (!onList(server.arg("text"))) { sendResult(WLR_UNKNOWN); return; }
    sendResult(watchListAdd(server.arg("text"), (uint8_t)server.arg("ways").toInt()));
  });

  server.on("/api/watchlist-del", HTTP_POST, []() {
    if (!onList(server.arg("text"))) { sendResult(WLR_UNKNOWN); return; }
    bool ok = watchListRemove(server.arg("text"));
    server.send(ok ? 200 : 400, "text/plain", ok ? "Removed from the watch list" : watchListResultText(WLR_NOT_SAVED));
  });
}
