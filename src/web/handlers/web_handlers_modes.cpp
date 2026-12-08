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
 * web_handlers_modes.cpp - Multi-mode core and YSF routes. Same login as every other page (the
 * global auth middleware in system_webserver.cpp).
 *
 *   GET  /api/mode-core                 active mode, implemented modes, core counters (+ "ysf" block)
 *   POST /api/mode-select  mode=dmr|ysf|off   switch the active mode now (no reboot), saved
 *   GET  /api/ysf-status                reflector, link state, counters, last callers
 *   GET  /api/ysf-reflectors?q=&cc=&fav=1&off=0   the list (number, name, description), 300 per page
 *   POST /api/ysf-link     id=12345  or  host=&port=&name=   link and remember a reflector
 *   POST /api/ysf-unlink                unlink (YSFU) and forget the reflector
 *   POST /api/ysf-fav      id=12345     favourite on/off
 *   POST /api/ysf-settings suffix=&hang=&txl=&lodev=&autolink=
 */
#include "src/web/handlers/web_handlers_modes.h"
#include "src/system/system_webserver.h"
#include "src/system/system_logger.h"
#include "src/system/system_ysfdir.h"
#include "src/mmdvm/mmdvm_mode.h"
#include "src/mmdvm/mmdvm_ysf.h"

static String esc(const char *s) {
  String o;
  for (; *s; s++) {
    if (*s == '"' || *s == '\\') { o += '\\'; o += *s; }
    else if ((uint8_t)*s >= 0x20) o += *s;
  }
  return o;
}

static void sendReflectors() {
  ysfDirRequest();
  YsfDirState st = ysfDirState();
  const YsfDirData *d = ysfDirData();
  String q = server.arg("q");
  q.trim();
  String cc = server.arg("cc");
  bool favOnly = server.arg("fav") == "1";
  String j = "{\"state\":\"";
  j += st == YSD_READY ? "ready" : st == YSD_LOADING ? "loading" : st == YSD_FAILED ? "failed" : "empty";
  j += "\",\"http\":" + String(ysfDirHttpCode());
  j += ",\"total\":" + String(d ? d->count : 0) + ",\"countries\":[";
  if (d)
    for (int g = 0; g < d->groupCount; g++) {
      if (g) j += ',';
      j += "{\"cc\":\"" + String(d->groups[g].cc) + "\",\"n\":" + String(d->groups[g].count) + "}";
    }
  j += "],\"items\":[";
  int n = 0, matched = 0, off = server.arg("off").toInt(), next = -1;
  if (d) {
    for (int i = 0; i < d->count; i++) {
      const YsfReflector &r = d->entries[i];
      if (favOnly && !ysfIsFavorite(r.id)) continue;
      if (server.hasArg("cc") && !ysfDirInGroup(r, cc.c_str())) continue;
      if (q.length()) {
        char num[8];
        snprintf(num, sizeof(num), "%05lu", (unsigned long)r.id);
        String hay = String(r.name) + " " + r.desc + " " + num;
        hay.toLowerCase();
        String qq = q;
        qq.toLowerCase();
        if (hay.indexOf(qq) < 0) continue;
      }
      if (matched++ < off) continue;               // paging: 300 per answer, ?off=300 for the next ones
      if (n == 300) { next = off + 300; break; }
      if (n++) j += ',';
      j += "{\"id\":" + String(r.id) + ",\"name\":\"" + esc(r.name) + "\",\"desc\":\"" + esc(r.desc) +
           "\",\"fav\":" + (ysfIsFavorite(r.id) ? "true" : "false") + "}";
    }
  }
  j += "],\"next\":" + String(next) + "}";
  server.send(200, "application/json", j);
}

void registerModeRoutes() {
  server.on("/api/mode-core", HTTP_GET, []() { server.send(200, "application/json", mmdvmModeStatusJson()); });

  server.on("/api/mode-select", HTTP_POST, []() {
    String m = server.arg("mode");
    uint8_t mode = (m == "off" || m == "none") ? (uint8_t)MMDVM_MODE_NONE : mmdvmModeFromName(m.c_str());
    if (mode == MMDVM_MODE_NONE && m != "off" && m != "none") { server.send(400, "text/plain", "ERROR: unknown mode"); return; }
    if (!mmdvmRequestMode(mode, "web")) { server.send(400, "text/plain", "ERROR: this mode is not available yet"); return; }
    server.send(200, "text/plain", String("Switching to ") + mmdvmModeName(mode));
  });

  server.on("/api/ysf-status", HTTP_GET, []() { server.send(200, "application/json", ysfStatusJson()); });
  server.on("/api/ysf-reflectors", HTTP_GET, sendReflectors);

  server.on("/api/ysf-link", HTTP_POST, []() {
    if (server.hasArg("id") && server.arg("id").toInt() > 0) {
      const YsfReflector *r = ysfDirFind(server.arg("id").toInt());
      if (!r) { server.send(404, "text/plain", "ERROR: reflector not in the list (list not loaded yet?)"); return; }
      ysfRequestLink(r->id, r->name, r->host, r->port);
      server.send(200, "text/plain", String("Linking to ") + r->name);
      return;
    }
    String host = server.arg("host");
    host.trim();
    long port = server.hasArg("port") ? server.arg("port").toInt() : 42000;
    if (host.length() < 3 || host.length() > 47 || port <= 0 || port > 65535) {
      server.send(400, "text/plain", "ERROR: host and port");
      return;
    }
    String name = server.arg("name");
    name.trim();
    ysfRequestLink(0, name.c_str(), host.c_str(), (uint16_t)port);
    server.send(200, "text/plain", "Linking to " + (name.length() ? name : host));
  });

  server.on("/api/ysf-unlink", HTTP_POST, []() {
    ysfRequestUnlink();
    server.send(200, "text/plain", "Unlinked");
  });

  server.on("/api/ysf-fav", HTTP_POST, []() {
    long id = server.arg("id").toInt();
    if (id <= 0 || id > 99999) { server.send(400, "text/plain", "ERROR: id"); return; }
    bool on = ysfToggleFavorite(id);
    server.send(200, "application/json", String("{\"fav\":") + (on ? "true" : "false") + "}");
  });

  server.on("/api/ysf-settings", HTTP_POST, []() {
    if (server.hasArg("suffix")) {
      String s = server.arg("suffix");
      s.trim();
      s.toUpperCase();
      String clean;
      for (size_t i = 0; i < s.length() && clean.length() < 4; i++)
        if (isalnum((unsigned char)s[i])) clean += s[i];
      strlcpy(ysfSettings.suffix, clean.c_str(), sizeof(ysfSettings.suffix));
    }
    if (server.hasArg("hang")) ysfSettings.hang = constrain(server.arg("hang").toInt(), 0, 20);
    if (server.hasArg("txl")) ysfSettings.txLevel = constrain(server.arg("txl").toInt(), 0, 255);
    if (server.hasArg("lodev")) ysfSettings.lowDev = server.arg("lodev") == "true" || server.arg("lodev") == "1";
    if (server.hasArg("autolink")) ysfSettings.autoLink = server.arg("autolink") == "true" || server.arg("autolink") == "1";
    ysfSaveSettings();
    addLogMessage("[YSF] Settings saved (web)");
    if (mmdvmActiveMode == MMDVM_MODE_YSF) mmdvmReapplyConfig();   // level, hang, deviation to the modem now
    server.send(200, "text/plain", "Saved");
  });
}
