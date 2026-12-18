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
 * web_handlers_p25nxdn.cpp - P25 and NXDN routes. Same login as every other page (the global auth
 * middleware in system_webserver.cpp). <m> is p25 or nxdn:
 *
 *   GET  /api/<m>-status                 talkgroup, link state, counters, last callers
 *   GET  /api/<m>-reflectors?q=&fav=1     the list (number, host, port), 300 per page (&off=300)
 *   POST /api/<m>-link     tg=31665  or  tg=&host=&port=    link and remember a talkgroup
 *   POST /api/<m>-unlink                 unlink and forget it
 *   POST /api/<m>-fav      tg=31665      favourite on/off
 *   POST /api/<m>-settings code=&hang=&txl=&autolink=&follow=   code = NAC (hex, P25) / RAN (NXDN)
 * Ported from fernandofatech's Community Edition fork (9a98529), all credit to him.
 */
#include "src/web/handlers/web_handlers_p25nxdn.h"
#include "src/system/system_webserver.h"
#include "src/system/system_logger.h"
#include "src/system/system_p25nxdndir.h"
#include "src/system/system_dirgate.h"
#include "src/mmdvm/mmdvm_mode.h"
#include "src/mmdvm/mmdvm_p25.h"
#include "src/mmdvm/mmdvm_nxdn.h"

static String esc(const char *s) {
  String o;
  for (; *s; s++) {
    if (*s == '"' || *s == '\\') { o += '\\'; o += *s; }
    else if ((uint8_t)*s >= 0x20) o += *s;
  }
  return o;
}

static bool argOn(const char *name) { return server.arg(name) == "true" || server.arg(name) == "1"; }

static void sendList(RefDirKind k, TgReflLink &link) {
  refDirRequest(k);
  RefDirState st = refDirState(k);
  const RefDirData *d = refDirData(k);
  String q = server.arg("q");
  q.trim();
  q.toLowerCase();
  bool favOnly = server.arg("fav") == "1";
  String j = "{\"state\":\"";
  j += st == RFD_READY ? "ready" : st == RFD_LOADING ? "loading" : st == RFD_FAILED ? "failed" : "empty";
  j += "\",\"wait\":\"" + (st == RFD_LOADING ? esc(dirGateWaitText(k == RFD_P25 ? DIRL_P25 : DIRL_NXDN).c_str()) : String("")) +
       "\",\"http\":" + String(refDirHttpCode(k)) + ",\"total\":" + String(d ? d->count : 0) + ",\"items\":[";
  int n = 0, matched = 0, off = server.arg("off").toInt(), next = -1;
  if (d) {
    for (int i = 0; i < d->count; i++) {
      const TgReflector &r = d->entries[i];
      if (favOnly && !link.isFavorite(r.id)) continue;
      if (q.length()) {
        String hay = String(r.id) + " " + r.host;
        hay.toLowerCase();
        if (hay.indexOf(q) < 0) continue;
      }
      if (matched++ < off) continue;
      if (n == 300) { next = off + 300; break; }
      if (n++) j += ',';
      j += "{\"tg\":" + String(r.id) + ",\"host\":\"" + esc(r.host) + "\",\"port\":" + String(r.port) +
           ",\"fav\":" + (link.isFavorite(r.id) ? "true" : "false") + "}";
    }
  }
  j += "],\"next\":" + String(next) + "}";
  server.send(200, "application/json", j);
}

static void link(RefDirKind k, TgReflLink &l, uint16_t defPort) {
  long tg = server.arg("tg").toInt();
  if (tg <= 0 || tg > 65535) { server.send(400, "text/plain", "ERROR: talkgroup 1-65535"); return; }
  String host = server.arg("host");
  host.trim();
  if (host.length()) {
    long port = server.hasArg("port") ? server.arg("port").toInt() : defPort;
    if (host.length() < 3 || host.length() > 47 || port <= 0 || port > 65535) {
      server.send(400, "text/plain", "ERROR: host and port");
      return;
    }
    l.requestLink(tg, host.c_str(), (uint16_t)port);
    server.send(200, "text/plain", String("Linking to TG ") + String(tg));
    return;
  }
  const TgReflector *r = refDirFind(k, tg);
  if (!r) { server.send(404, "text/plain", "ERROR: talkgroup not in the list (list not loaded yet?)"); return; }
  l.requestLink(r->id, r->host, r->port);
  server.send(200, "text/plain", String("Linking to TG ") + String(tg));
}

static void settings(TgReflLink &l, bool p25) {
  if (server.hasArg("code")) {
    String c = server.arg("code");
    c.trim();
    if (p25) {
      char *end = nullptr;
      long v = strtol(c.c_str(), &end, 16);
      if (!c.length() || *end || v < 0 || v > 0xFFF) { server.send(400, "text/plain", "ERROR: NAC is 3 hex digits (000-FFF)"); return; }
      l.s.code = (uint16_t)v;
    } else {
      long v = c.toInt();
      if (!c.length() || v < 0 || v > 63) { server.send(400, "text/plain", "ERROR: RAN is 0-63"); return; }
      l.s.code = (uint16_t)v;
    }
  }
  if (server.hasArg("hang")) l.s.hang = constrain(server.arg("hang").toInt(), 0, 20);
  if (server.hasArg("txl")) l.s.txLevel = constrain(server.arg("txl").toInt(), 0, 255);
  if (server.hasArg("autolink")) l.s.autoLink = argOn("autolink");
  if (server.hasArg("follow")) l.s.followRf = argOn("follow");
  l.save();
  addLogMessage(String(p25 ? "[P25]" : "[NXDN]") + " Settings saved (web)");
  if (mmdvmActiveMode == (p25 ? MMDVM_MODE_P25 : MMDVM_MODE_NXDN)) mmdvmReapplyConfig();
  server.send(200, "text/plain", "Saved");
}

static void fav(TgReflLink &l) {
  long tg = server.arg("tg").toInt();
  if (tg <= 0 || tg > 65535) { server.send(400, "text/plain", "ERROR: talkgroup"); return; }
  bool on = l.toggleFavorite(tg);
  server.send(200, "application/json", String("{\"fav\":") + (on ? "true" : "false") + "}");
}

void registerP25NxdnRoutes() {
  server.on("/api/p25-status", HTTP_GET, []() { server.send(200, "application/json", p25StatusJson()); });
  server.on("/api/p25-reflectors", HTTP_GET, []() { sendList(RFD_P25, p25Link); });
  server.on("/api/p25-link", HTTP_POST, []() { link(RFD_P25, p25Link, 41000); });
  server.on("/api/p25-unlink", HTTP_POST, []() { p25Link.requestUnlink(); server.send(200, "text/plain", "Unlinked"); });
  server.on("/api/p25-fav", HTTP_POST, []() { fav(p25Link); });
  server.on("/api/p25-settings", HTTP_POST, []() { settings(p25Link, true); });

  server.on("/api/nxdn-status", HTTP_GET, []() { server.send(200, "application/json", nxdnStatusJson()); });
  server.on("/api/nxdn-reflectors", HTTP_GET, []() { sendList(RFD_NXDN, nxdnLink); });
  server.on("/api/nxdn-link", HTTP_POST, []() { link(RFD_NXDN, nxdnLink, 41400); });
  server.on("/api/nxdn-unlink", HTTP_POST, []() { nxdnLink.requestUnlink(); server.send(200, "text/plain", "Unlinked"); });
  server.on("/api/nxdn-fav", HTTP_POST, []() { fav(nxdnLink); });
  server.on("/api/nxdn-settings", HTTP_POST, []() { settings(nxdnLink, false); });
}
