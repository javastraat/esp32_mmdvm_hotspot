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
 *   GET  /api/mode-bar?mode=dstar       the mode bar on every mode page: active mode + this mode's state
 *   GET  /api/ysf-status                reflector, link state, counters, last callers
 *   GET  /api/ysf-reflectors?q=&cc=&fav=1&off=0   the list (number, name, description), 300 per page
 *   POST /api/ysf-link     id=12345  or  host=&port=&name=   link and remember a reflector
 *   POST /api/ysf-unlink                unlink (YSFU) and forget the reflector
 *   POST /api/ysf-fav      id=12345     favourite on/off
 *   POST /api/ysf-settings suffix=&hang=&txl=&lodev=&autolink=
 *   GET  /api/fcs-rooms?q=&server=&fav=1   FCS servers and named rooms (first 150 matches)
 *   POST /api/fcs-link     room=00290 (or FCS00290, FCS002-90)   link and remember an FCS room
 *   POST /api/fcs-fav      room=290     favourite on/off
 * FCS: ported from fernandofatech's Community Edition fork, all credit to him.
 */
#include "src/web/handlers/web_handlers_modes.h"
#include "src/system/system_webserver.h"
#include "src/system/system_logger.h"
#include "src/system/system_ysfdir.h"
#include "src/system/system_fcsdir.h"
#include "src/mmdvm/mmdvm_mode.h"
#include "src/mmdvm/mmdvm_ysf.h"
#include "src/mmdvm/mmdvm_dmr.h"
#include "src/mmdvm/mmdvm_dstar.h"
#include "src/mmdvm/mmdvm_m17.h"
#include "src/mmdvm/mmdvm_p25.h"
#include "src/mmdvm/mmdvm_nxdn.h"
#include "src/mmdvm/mmdvm_ysf2dmr.h"
#include "src/mmdvm/mmdvm_nxdn2dmr.h"
#include "src/mmdvm/mmdvm_dmr2nxdn.h"
#include "src/mmdvm/mmdvm_nxdn2ysf.h"
#include "src/mmdvm/mmdvm_p252ysf.h"
#include "src/mmdvm/mmdvm_dmr2ysf.h"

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

// FCS rooms: the server list and the rooms that match (number or name), 150 at most. Unnamed rooms
// are not listed; any room can still be linked by number.
static void sendFcsRooms() {
  fcsDirRequest();
  FcsDirState st = fcsDirState();
  const FcsDirData *d = fcsDirData();
  String q = server.arg("q");
  q.trim();
  q.toLowerCase();
  long srv = server.hasArg("server") ? server.arg("server").toInt() : -1;
  bool favOnly = server.arg("fav") == "1";
  String j = "{\"state\":\"";
  j += st == FSD_READY ? "ready" : st == FSD_LOADING ? "loading" : st == FSD_FAILED ? "failed" : "empty";
  j += "\",\"total\":" + String(d ? d->count : 0) + ",\"servers\":[";
  int sc = d ? d->serverCount : FCS_KNOWN_SERVER_COUNT;
  for (int i = 0; i < sc; i++) {
    if (i) j += ',';
    j += "{\"s\":" + String(d ? d->servers[i] : FCS_KNOWN_SERVERS[i]) + ",\"n\":" + String(d ? d->serverRooms[i] : 0) + "}";
  }
  j += "],\"items\":[";
  int n = 0, matched = 0;
  auto add = [&](uint32_t room, const char *desc) {
    char name[10], id[9];
    fcsRoomName(room, name);
    fcsRoomId(room, id);
    if (srv >= 0 && fcsServerOf(room) != srv) return;
    if (favOnly && !fcsIsFavorite(room)) return;
    if (q.length()) {
      String hay = String(name) + " " + id + " " + desc;
      hay.toLowerCase();
      if (hay.indexOf(q) < 0) return;
    }
    matched++;
    if (n >= 150) return;
    if (n++) j += ',';
    j += "{\"room\":" + String(room) + ",\"name\":\"" + name + "\",\"desc\":\"" + esc(desc) +
         "\",\"fav\":" + (fcsIsFavorite(room) ? "true" : "false") + "}";
  };
  if (favOnly) {
    for (int i = 0; i < fcsFavoriteCount; i++) {
      const FcsRoom *r = fcsDirFind(fcsFavorites[i]);
      add(fcsFavorites[i], r ? r->name : "");
    }
  } else if (d) {
    for (int i = 0; i < d->count; i++) add(d->rooms[i].id, d->rooms[i].name);
  }
  j += "],\"matched\":" + String(matched) + "}";
  server.send(200, "application/json", j);
}

void registerModeRoutes() {
  server.on("/api/mode-core", HTTP_GET, []() { server.send(200, "application/json", mmdvmModeStatusJson()); });

  // The mode bar (web/include/mode_bar.h): is this page's mode the active one, and what is it doing.
  // level: "ok" (green), "warn" (orange: linking / not linked), "bad" (red: refused / failed)
  server.on("/api/mode-bar", HTTP_GET, []() {
    uint8_t mode = mmdvmModeFromName(server.arg("mode").c_str());
    bool on = mode != MMDVM_MODE_NONE && mmdvmActiveMode == mode;
    String state, level = "warn";
    if (on) {
      switch (mode) {
        case MMDVM_MODE_DMR: {
          extern bool dmrServerEspNow;
          String net = dmrXlxActive() ? dmrXlxLabel() : dmrServerInUse() + (dmrOnBackup() ? " (backup server)" : "");
          if (dmrServerEspNow)           { state = "via UniversalMesh"; level = "ok"; }
          else if (dmrLoggedIn)          { state = "connected to " + net; level = "ok"; }
          else if (dmrAuthRefused())     { state = "WRONG PASSWORD (" + net + ")"; level = "bad"; }
          else                           { state = "connecting to " + net + "..."; }
          break;
        }
        case MMDVM_MODE_YSF:
          if (!ysfSettings.reflName[0]) state = "no reflector linked";
          else { state = String(ysfLinked() ? "linked to " : String(ysfLinkStateName(ysfLinkState())) + ": ") + ysfSettings.reflName; if (ysfLinked()) level = "ok"; }
          break;
        case MMDVM_MODE_DSTAR:
          if (!dstarSettings.reflName[0]) state = "no reflector linked";
          else { state = String(dstarLinked() ? "linked to " : String(dstarLinkStateName(dstarLinkState())) + ": ") + dstarLinkedName(); if (dstarLinked()) level = "ok"; }
          break;
        case MMDVM_MODE_M17:
          if (!m17Settings.reflName[0]) state = "no reflector linked";
          else { state = String(m17Linked() ? "linked to " : String(m17LinkStateName(m17LinkState())) + ": ") + m17LinkedName(); if (m17Linked()) level = "ok"; }
          break;
        case MMDVM_MODE_P25:
        case MMDVM_MODE_NXDN: {
          TgReflLink &l = mode == MMDVM_MODE_P25 ? p25Link : nxdnLink;
          if (!l.s.reflId) state = "no talkgroup linked";
          else { state = String(l.linked() ? "linked to TG " : String(tgLinkStateName(l.state())) + ": TG ") + String(l.s.reflId); if (l.linked()) level = "ok"; }
          break;
        }
        case MMDVM_MODE_YSF2DMR: {
          extern bool dmrServerEspNow;
          if (dmrServerEspNow)           { state = "needs a direct DMR network login"; level = "bad"; }
          else if (!ysf2dmrTg)           state = "no talkgroup chosen";
          else if (dmrLoggedIn)          { state = "TG " + String(ysf2dmrTg) + " on the DMR network"; level = "ok"; }
          else                           state = "TG " + String(ysf2dmrTg) + ", connecting to the DMR network...";
          break;
        }
        case MMDVM_MODE_NXDN2DMR: {
          extern bool dmrServerEspNow;
          String radio = ", radio on NXDN TG " + String(nxdn2dmrRadioTg());
          if (dmrServerEspNow)           { state = "needs a direct DMR network login"; level = "bad"; }
          else if (!nxdn2dmrTg)          state = "no talkgroup chosen";
          else if (dmrLoggedIn)          { state = "DMR TG " + String(nxdn2dmrTg) + " on the DMR network" + radio; level = "ok"; }
          else                           state = "DMR TG " + String(nxdn2dmrTg) + ", connecting to the DMR network...";
          break;
        }
        case MMDVM_MODE_DMR2NXDN:
          if (!nxdnLink.s.reflId) state = "no reflector chosen";
          else { state = String(nxdnLink.linked() ? "linked to NXDN TG " : String(tgLinkStateName(nxdnLink.state())) + ": NXDN TG ") +
                         String(nxdnLink.s.reflId) + ", radio on TG " + String(dmr2nxdnRadioTg); if (nxdnLink.linked()) level = "ok"; }
          break;
        case MMDVM_MODE_YSF2NXDN:
          if (!nxdnLink.s.reflId) state = "no reflector chosen";
          else { state = String(nxdnLink.linked() ? "linked to NXDN TG " : String(tgLinkStateName(nxdnLink.state())) + ": NXDN TG ") +
                         String(nxdnLink.s.reflId) + ", radio in DN"; if (nxdnLink.linked()) level = "ok"; }
          break;
        case MMDVM_MODE_YSF2P25:
          if (!p25Link.s.reflId) state = "no reflector chosen";
          else { state = String(p25Link.linked() ? "linked to P25 TG " : String(tgLinkStateName(p25Link.state())) + ": P25 TG ") +
                         String(p25Link.s.reflId) + ", radio in VW"; if (p25Link.linked()) level = "ok"; }
          break;
        case MMDVM_MODE_P252YSF:
          if (!ysfSettings.reflName[0]) state = "no reflector chosen";
          else { state = String(ysfLinked() ? "linked to " : String(ysfLinkStateName(ysfLinkState())) + ": ") + ysfSettings.reflName +
                         ", radio on P25 TG " + String(p252ysfRadioTg()); if (ysfLinked()) level = "ok"; }
          break;
        case MMDVM_MODE_NXDN2YSF:
          if (!ysfSettings.reflName[0]) state = "no reflector chosen";
          else { state = String(ysfLinked() ? "linked to " : String(ysfLinkStateName(ysfLinkState())) + ": ") + ysfSettings.reflName +
                         ", radio on NXDN TG " + String(nxdn2ysfRadioTg()); if (ysfLinked()) level = "ok"; }
          break;
        case MMDVM_MODE_DMR2YSF:
          if (!ysfSettings.reflName[0]) state = "no reflector chosen";
          else { state = String(ysfLinked() ? "linked to " : String(ysfLinkStateName(ysfLinkState())) + ": ") + ysfSettings.reflName +
                         ", radio on TG " + String(dmr2ysfRadioTg); if (ysfLinked()) level = "ok"; }
          break;
        default:
          state = "running"; level = "ok";
          break;
      }
    }
    String j = String("{\"active\":\"") + mmdvmActiveModeKey() + "\",\"active_name\":\"" + mmdvmModeName(mmdvmActiveMode) +
               "\",\"switching\":" + (mmdvmModeSwitching() ? "true" : "false") + ",\"on\":" + (on ? "true" : "false") +
               ",\"state\":\"";
    for (unsigned i = 0; i < state.length(); i++) {   // names come from lists and settings: escape for JSON
      char c = state[i];
      if (c == '"' || c == '\\') j += '\\';
      if ((uint8_t)c >= 0x20) j += c;
    }
    j += "\",\"level\":\"" + level + "\"}";
    server.send(200, "application/json", j);
  });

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

  server.on("/api/fcs-rooms", HTTP_GET, sendFcsRooms);

  server.on("/api/fcs-link", HTTP_POST, []() {
    uint32_t room;
    if (!fcsParseRoom(server.arg("room").c_str(), room)) {
      server.send(400, "text/plain", "ERROR: room number (e.g. 00450 or FCS004-50)");
      return;
    }
    char name[10];
    fcsRoomName(room, name);
    ysfRequestFcs(room);
    server.send(200, "text/plain", String("Linking to ") + name);
  });

  server.on("/api/fcs-fav", HTTP_POST, []() {
    uint32_t room;
    long v = server.arg("room").toInt();
    if (v >= (long)FCS_ROOM_MIN && v <= (long)FCS_ROOM_MAX) room = (uint32_t)v;
    else if (!fcsParseRoom(server.arg("room").c_str(), room)) { server.send(400, "text/plain", "ERROR: room"); return; }
    bool on = fcsToggleFavorite(room);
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
