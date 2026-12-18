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
 * D-Star mode ported from fernandofatech's Community Edition fork
 * (github.com/fernandofatech/esp32-mmdvm-hotspot-ce), all credit to him.
 *
 * web_handlers_dstar.cpp - D-Star routes. Same login as every other page (the global auth middleware
 * in system_webserver.cpp).
 *
 *   GET  /api/dstar-status                    reflector, link state, counters, last callers
 *   GET  /api/dstar-reflectors?q=&proto=dcs|xrf&fav=1&off=0   the list (name, host), 300 per answer
 *   POST /api/dstar-link     name=XLX123&module=B   link and remember a reflector + module
 *   POST /api/dstar-unlink                    unlink and forget the reflector
 *   POST /api/dstar-fav      name=&module=    favourite on/off
 *   POST /api/dstar-settings module=&suffix=&txl=&autolink=&replies=
 */
#include "src/web/handlers/web_handlers_dstar.h"
#include "src/system/system_webserver.h"
#include "src/system/system_logger.h"
#include "src/system/system_dstardir.h"
#include "src/mmdvm/mmdvm_mode.h"
#include "src/mmdvm/mmdvm_dstar.h"

static String esc(const char *s) {
  String o;
  for (; *s; s++) {
    if (*s == '"' || *s == '\\') { o += '\\'; o += *s; }
    else if ((uint8_t)*s >= 0x20) o += *s;
  }
  return o;
}

static char argModule(const char *name, char def) {
  String m = server.arg(name);
  m.trim();
  m.toUpperCase();
  return (m.length() == 1 && m[0] >= 'A' && m[0] <= 'Z') ? m[0] : def;
}

static void sendReflectors() {
  dstarDirRequest();
  DStarDirState st = dstarDirState();
  const DStarDirData *d = dstarDirData();
  String q = server.arg("q");
  q.trim();
  q.toLowerCase();
  String pr = server.arg("proto");
  uint8_t only = pr == "dcs" ? DSP_DCS : pr == "xrf" ? DSP_DEXTRA : DSP_NONE;
  bool favOnly = server.arg("fav") == "1";
  String j = "{\"state\":\"";
  j += st == DSD_READY ? "ready" : st == DSD_LOADING ? "loading" : st == DSD_FAILED ? "failed" : "empty";
  j += "\",\"http\":" + String(dstarDirHttpCode());
  j += ",\"total\":" + String(d ? d->count : 0) + ",\"items\":[";
  int n = 0, matched = 0, off = server.arg("off").toInt(), next = -1;
  if (d) {
    for (int i = 0; i < d->count; i++) {
      const DStarReflector &r = d->entries[i];
      if (only && r.proto != only) continue;
      if (favOnly) {
        bool any = false;
        for (int k = 0; k < dstarFavoriteCount && !any; k++) any = !strncmp(dstarFavorites[k], r.name, 6);
        if (!any) continue;
      }
      if (q.length()) {
        String hay = String(r.name) + " " + r.host;
        hay.toLowerCase();
        if (hay.indexOf(q) < 0) continue;
      }
      if (matched++ < off) continue;               // paging: 300 per answer, ?off=300 for the next ones
      if (n == 300) { next = off + 300; break; }
      if (n++) j += ',';
      j += "{\"name\":\"" + esc(r.name) + "\",\"host\":\"" + esc(r.host) + "\",\"proto\":\"" +
           dstarProtoName((DStarProto)r.proto) + "\"}";
    }
  }
  j += "],\"next\":" + String(next) + ",\"favs\":[";
  for (int k = 0; k < dstarFavoriteCount; k++) {
    if (k) j += ',';
    j += "\"" + String(dstarFavorites[k]) + "\"";
  }
  j += "]}";
  server.send(200, "application/json", j);
}

void registerDstarRoutes() {
#ifdef CE_EDITION_BM
  return;                            // BrandMeister Edition: no D-Star
#endif
  server.on("/api/dstar-status", HTTP_GET, []() { server.send(200, "application/json", dstarStatusJson()); });
  server.on("/api/dstar-reflectors", HTTP_GET, sendReflectors);

  server.on("/api/dstar-link", HTTP_POST, []() {
    String name = server.arg("name");
    char mod = argModule("module", 0);
    if (!mod) { server.send(400, "text/plain", "ERROR: module A-Z"); return; }
    String host = server.arg("host");               // optional: own host, for a reflector not in the list (saved)
    host.trim();
    if (host.length() > 39) { server.send(400, "text/plain", "ERROR: host too long"); return; }
    if (!dstarRequestLink(name.c_str(), mod, host.c_str())) { server.send(400, "text/plain", "ERROR: reflector name (XLX123, DCS001, XRF012)"); return; }
    String n = name;
    n.toUpperCase();
    server.send(200, "text/plain", "Linking to " + n + " " + mod);
  });

  server.on("/api/dstar-unlink", HTTP_POST, []() {
    dstarRequestUnlink();
    server.send(200, "text/plain", "Unlinked");
  });

  server.on("/api/dstar-fav", HTTP_POST, []() {
    char mod = argModule("module", 0);
    if (!mod) { server.send(400, "text/plain", "ERROR: module"); return; }
    bool on = dstarToggleFavorite(server.arg("name").c_str(), mod);
    server.send(200, "application/json", String("{\"fav\":") + (on ? "true" : "false") + "}");
  });

  server.on("/api/dstar-settings", HTTP_POST, []() {
    char oldModule = dstarSettings.module;
    if (server.hasArg("module")) dstarSettings.module = argModule("module", dstarSettings.module);
    if (server.hasArg("suffix")) {
      String s = server.arg("suffix");
      s.trim();
      s.toUpperCase();
      String clean;
      for (size_t i = 0; i < s.length() && clean.length() < 4; i++)
        if (isalnum((unsigned char)s[i])) clean += s[i];
      strlcpy(dstarSettings.suffix, clean.c_str(), sizeof(dstarSettings.suffix));
    }
    if (server.hasArg("txl")) dstarSettings.txLevel = constrain(server.arg("txl").toInt(), 0, 255);
    if (server.hasArg("autolink")) dstarSettings.autoLink = server.arg("autolink") == "true" || server.arg("autolink") == "1";
    if (server.hasArg("replies")) dstarSettings.replies = server.arg("replies") == "true" || server.arg("replies") == "1";
    dstarSaveSettings();
    addLogMessage("[D-Star] Settings saved (web)");
    if (mmdvmActiveMode == MMDVM_MODE_DSTAR) mmdvmReapplyConfig();   // TX level to the modem now
    if (oldModule != dstarSettings.module && dstarSettings.reflName[0] && mmdvmActiveMode == MMDVM_MODE_DSTAR)
      dstarRequestLink(dstarSettings.reflName, dstarSettings.reflModule);   // the module is part of the link
    server.send(200, "text/plain", "Saved");
  });
}
