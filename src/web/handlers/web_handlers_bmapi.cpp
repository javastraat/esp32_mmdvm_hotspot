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
 * web_handlers_bmapi.cpp - BrandMeister / TGIF Manager routes (see web_handlers_bmapi.h)
 *
 * The handlers run in the web server task, so the HTTPS calls are made right here and the answer
 * already has the new list (a few seconds at most).
 *
 * Ported from fernandofatech's (Fernando Francisco Azevedo, PU2TQF) Community Edition fork
 * (github.com/fernandofatech/esp32-mmdvm-hotspot-ce), all credit to him.
 */
#include "src/web/handlers/web_handlers_bmapi.h"
#include "src/system/system_webserver.h"
#include "src/system/system_bmapi.h"
#include "src/system/system_tgdir.h"
#include <ArduinoJson.h>

static void addList(JsonArray a, const BmTgSlot *l, int n, bool names) {
  for (int i = 0; i < n; i++) {
    JsonObject o = a.add<JsonObject>();
    o["tg"] = l[i].tg;
    o["slot"] = l[i].slot;
    if (names) {
      const char *name = tgDirName(l[i].tg);
      if (*name) o["name"] = name;
    }
  }
}

static void sendState() {
  BmApiState *s = (BmApiState *)ps_malloc(sizeof(BmApiState));
  if (!s) s = (BmApiState *)malloc(sizeof(BmApiState));
  if (!s) { server.send(500, "text/plain", "Out of memory"); return; }
  bmApiSnapshot(s);
  JsonDocument d;
  d["net"] = s->net == BMNET_BM ? "bm" : s->net == BMNET_TGIF ? "tgif" : "";
  d["id"] = s->deviceId;
  d["key"] = s->keySet;
  d["busy"] = s->busy;
  d["fetched"] = s->fetched;
  d["err"] = bmApiErrCode(s->err);
  d["http"] = s->http;
  d["detail"] = s->detail;
  bool names = s->net == BMNET_BM && tgDirData() != nullptr;   // names from the BrandMeister list, if loaded
  addList(d["statics"].to<JsonArray>(), s->statics, s->staticCount, names);
  if (s->dynamicCount >= 0) addList(d["dynamics"].to<JsonArray>(), s->dynamics, s->dynamicCount, names);
  if (s->net == BMNET_BM && s->devFound) {
    JsonObject dev = d["device"].to<JsonObject>();
    dev["call"] = s->devCallsign;
    dev["master"] = s->devMaster;
    dev["seen"] = s->devLastSeen;
  }
  if (s->net == BMNET_TGIF && s->fetched) {
    JsonObject t = d["tgif"].to<JsonObject>();
    t["enabled"] = s->tgifEnabled;
    t["limit"] = s->tgifLimit;
    t["ts1"] = s->tgifTs1;
    t["ts2"] = s->tgifTs2;
  }
  free(s);
  String out;
  serializeJson(d, out);
  server.send(200, "application/json", out);
}

static bool tgSlotArgs(uint32_t &tg, uint8_t &slot) {
  long t = server.arg("tg").toInt();
  long s = server.hasArg("slot") ? server.arg("slot").toInt() : 2;
  if (t < 1 || t > 16777215 || s < 0 || s > 2) { server.send(400, "text/plain", "Invalid talkgroup or slot"); return false; }
  tg = t; slot = s;
  return true;
}

void registerBmApiRoutes() {
  server.on("/api/bm/state", HTTP_GET, []() { sendState(); });
  server.on("/api/bm/refresh", HTTP_POST, []() {
    if (bmApiNet() == BMNET_BM && !tgDirData()) tgDirRequest();   // talkgroup names (cached in LittleFS)
    bmApiRun(BMOP_LIST);
    sendState();
  });
  server.on("/api/bm/add", HTTP_POST, []() {
    uint32_t tg; uint8_t slot;
    if (!tgSlotArgs(tg, slot)) return;
    bmApiRun(BMOP_ADD, tg, slot);
    sendState();
  });
  server.on("/api/bm/del", HTTP_POST, []() {
    uint32_t tg; uint8_t slot;
    if (!tgSlotArgs(tg, slot)) return;
    bmApiRun(BMOP_DEL, tg, slot);
    sendState();
  });
  server.on("/api/bm/drop", HTTP_POST, []() { bmApiRun(BMOP_DROP); sendState(); });
  server.on("/api/bm/key", HTTP_POST, []() {
    String n = server.arg("net");
    uint8_t net = n == "bm" ? BMNET_BM : n == "tgif" ? BMNET_TGIF : BMNET_OTHER;
    String key = server.arg("key");
    if (net == BMNET_OTHER) { server.send(400, "text/plain", "Unknown network"); return; }
    if (!key.length() && server.arg("clear") != "1") { server.send(200, "text/plain", "API key not changed"); return; }
    bool ok = bmApiSetKey(net, key.c_str());
    key = String();
    server.send(ok ? 200 : 400, "text/plain", ok ? (server.arg("clear") == "1" ? "API key removed" : "API key saved")
                                                   : "API key not saved (too long?)");
  });
}
