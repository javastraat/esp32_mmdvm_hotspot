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
 * web_handlers_m17.cpp - M17 routes. Same login as every other page (the global auth middleware in
 * system_webserver.cpp).
 *
 *   (the page itself, /mode-m17, is served by system_webserver.cpp: the page headers live in one unit)
 *   GET  /api/m17-status                         reflector, link state, counters, last callers
 *   GET  /api/m17-reflectors                     the list (name, host, port)
 *   POST /api/m17-link     name=M17-XOR&module=C[&host=&port=]   link and remember (host = typed by hand)
 *   POST /api/m17-unlink                         unlink and forget the reflector
 *   POST /api/m17-parrot                         3 s test to #PARROT and back
 *   POST /api/m17-settings suffix=&txl=&autolink=
 *   POST /api/m17-talk     s=<session>&d=<hex, 32 per frame>[&e=1]   the player's talk button (m17WebTalk)
 *
 * Ported from fernandofatech's (Fernando) Community Edition fork
 * (github.com/fernandofatech/esp32-mmdvm-hotspot-ce, commits 082e0e7..c89eb91): all credit to him.
 * The talk button (POST /api/m17-talk) from his CE commit 83e7eb8 (CE PR #56), PU2TQF.
 */
#include "src/web/handlers/web_handlers_m17.h"
#include "src/system/system_webserver.h"
#include "src/system/system_logger.h"
#include "src/system/system_m17dir.h"
#include "src/mmdvm/mmdvm_mode.h"
#include "src/mmdvm/mmdvm_m17.h"

static String esc(const char *s) {
  String o;
  for (; *s; s++) {
    if (*s == '"' || *s == '\\') { o += '\\'; o += *s; }
    else if ((uint8_t)*s >= 0x20) o += *s;
  }
  return o;
}

static void sendReflectors() {
  m17DirRequest();
  M17DirState st = m17DirState();
  const M17DirData *d = m17DirData();
  String j = "{\"state\":\"";
  j += st == M7D_READY ? "ready" : st == M7D_LOADING ? "loading" : st == M7D_FAILED ? "failed" : "empty";
  j += "\",\"http\":" + String(m17DirHttpCode()) + ",\"items\":[";
  for (int i = 0; d && i < d->count; i++) {
    if (i) j += ',';
    j += "{\"name\":\"" + esc(d->entries[i].name) + "\",\"host\":\"" + esc(d->entries[i].host) + "\",\"port\":" +
         String(d->entries[i].port) + "}";
  }
  j += "]}";
  server.send(200, "application/json", j);
}

void registerM17Routes() {
  server.on("/api/m17-status", HTTP_GET, []() { server.send(200, "application/json", m17StatusJson()); });
  server.on("/api/m17-reflectors", HTTP_GET, sendReflectors);

  server.on("/api/m17-link", HTTP_POST, []() {
    String m = server.arg("module");
    m.trim();
    m.toUpperCase();
    char mod = m.length() == 1 ? m[0] : 0;
    String host = server.arg("host");
    host.trim();
    if (!m17RequestLink(server.arg("name").c_str(), mod, host.c_str(), (uint16_t)server.arg("port").toInt())) {
      server.send(400, "text/plain", "ERROR: reflector name (M17-XOR) and module A-Z");
      return;
    }
    server.send(200, "text/plain", "Linking...");
  });

  server.on("/api/m17-unlink", HTTP_POST, []() {
    m17RequestUnlink();
    server.send(200, "text/plain", "Unlinked");
  });

  server.on("/api/m17-parrot", HTTP_POST, []() {
    if (!m17RequestParrot()) { server.send(409, "text/plain", "Not linked"); return; }
    server.send(200, "text/plain", "Parrot test started");
  });

  // The player's talk button: Codec 2 3200 payloads encoded in the browser, a few per post (mmdvm_m17.h)
  server.on("/api/m17-talk", HTTP_POST, []() {
    if (mmdvmActiveMode != MMDVM_MODE_M17) { server.send(409, "application/json", "{\"ok\":false,\"why\":\"mode\"}"); return; }
    const String &d = server.arg("d");
    int n = d.length() / 32;
    if (d.length() % 32 || n > 25) { server.send(400, "application/json", "{\"ok\":false,\"why\":\"data\"}"); return; }
    static uint8_t buf[25 * 16];
    for (int i = 0; i < n * 16; i++) {
      char h[3] = {d[i * 2], d[i * 2 + 1], 0};
      char *e;
      buf[i] = (uint8_t)strtoul(h, &e, 16);
      if (*e) { server.send(400, "application/json", "{\"ok\":false,\"why\":\"data\"}"); return; }
    }
    int r = m17WebTalk((uint32_t)strtoul(server.arg("s").c_str(), nullptr, 10), buf, n, server.arg("e") == "1");
    static const char *WHY[] = {"", "not linked", "busy", "no callsign"};
    if (r != WT_OK) { server.send(409, "application/json", String("{\"ok\":false,\"why\":\"") + WHY[r] + "\"}"); return; }
    server.send(200, "application/json", "{\"ok\":true}");
  });

  server.on("/api/m17-settings", HTTP_POST, []() {
    char oldSuffix = m17Settings.suffix;
    if (server.hasArg("suffix")) {
      String s = server.arg("suffix");
      s.trim();
      s.toUpperCase();
      if (s.length() == 1 && isalnum((unsigned char)s[0])) m17Settings.suffix = s[0];
    }
    if (server.hasArg("txl")) m17Settings.txLevel = constrain(server.arg("txl").toInt(), 0, 255);
    if (server.hasArg("autolink")) m17Settings.autoLink = server.arg("autolink") == "true" || server.arg("autolink") == "1";
    m17SaveSettings();
    addLogMessage("[M17] Settings saved (web)");
    if (mmdvmActiveMode == MMDVM_MODE_M17) {
      mmdvmReapplyConfig();                        // TX level to the modem now
      if (oldSuffix != m17Settings.suffix && m17Settings.reflName[0])   // the suffix is part of the link
        m17RequestLink(m17Settings.reflName, m17Settings.reflModule, m17Settings.host, m17Settings.port);
    }
    server.send(200, "text/plain", "Saved");
  });
}
