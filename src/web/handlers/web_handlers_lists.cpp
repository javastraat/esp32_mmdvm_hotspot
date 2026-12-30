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
 * web_handlers_lists.cpp - Server Lists page (/system-lists): the state of every downloaded list
 * and a Refresh button per list / for all. Same login as every other page (the global auth
 * middleware in system_webserver.cpp).
 *
 *   GET  /api/lists-status          {"why":"", "items":[{id,name,count,epoch,state,http,fails,retry,...}]}
 *   POST /api/lists-refresh  id=N   one list (DirList number), id=all for every list
 *   POST /api/lists-pause    on=1   "Pause DMR during list downloads" on/off (NVS dir_pause)
 *
 * A refresh only asks: the download itself runs in the web server task when the gate allows it
 * (radio quiet, enough RAM, one at a time - system_dirgate.h).
 */
#include "src/web/handlers/web_handlers_lists.h"
#include "src/system/system_webserver.h"
#include "src/system/system_logger.h"
#include "src/system/system_dirgate.h"
#include "src/system/system_dmrhostdir.h"
#include "src/system/system_tgdir.h"
#include "src/system/system_xlxdir.h"
#include "src/system/system_ysfdir.h"
#include "src/system/system_fcsdir.h"
#include "src/system/system_m17dir.h"
#include "src/system/system_p25nxdndir.h"
#include "src/system/system_dstardir.h"
#include "src/system/player_decoder.h"
#include "src/system/system_bands.h"

struct ListState { int count; uint32_t epoch; const char *state; int http; };

static const char *stateName(int st) {   // every module: 0 empty, 1 loading, 2 ready, 3 failed
  return st == 1 ? "loading" : st == 2 ? "ready" : st == 3 ? "failed" : "empty";
}

static ListState listState(DirList l) {
  ListState s = {0, 0, "empty", 0};
  switch (l) {
    case DIRL_DMRHOST: {
      int n = 0;
      dmrServerList(n);
      s.count = n;
      s.epoch = dmrHostDirSavedEpoch();
      s.state = dmrHostDirRunning() ? "loading" : dmrHostDirLoaded() ? "ready" : "built-in";
      break;
    }
    case DIRL_TG: {
      const TgDirData *d = tgDirData();
      if (d) { s.count = d->count; s.epoch = d->savedEpoch; }
      s.state = stateName(tgDirState());
      s.http = tgDirError() == TGE_HTTP ? tgDirHttpCode() : 0;
      break;
    }
    case DIRL_XLX: {
      const XlxDirData *d = xlxDirData();
      if (d) { s.count = d->count; s.epoch = d->savedEpoch; }
      s.state = stateName(xlxDirState());
      s.http = xlxDirHttpCode();
      break;
    }
    case DIRL_YSF: {
      const YsfDirData *d = ysfDirData();
      if (d) { s.count = d->count; s.epoch = d->savedEpoch; }
      s.state = stateName(ysfDirState());
      s.http = ysfDirHttpCode();
      break;
    }
    case DIRL_FCS: {
      const FcsDirData *d = fcsDirData();
      if (d) { s.count = d->count; s.epoch = d->savedEpoch; }
      s.state = stateName(fcsDirState());
      break;
    }
    case DIRL_M17: {
      const M17DirData *d = m17DirData();
      if (d) { s.count = d->count; s.epoch = d->savedEpoch; }
      s.state = stateName(m17DirState());
      s.http = m17DirHttpCode();
      break;
    }
    case DIRL_P25:
    case DIRL_NXDN: {
      RefDirKind k = l == DIRL_P25 ? RFD_P25 : RFD_NXDN;
      const RefDirData *d = refDirData(k);
      if (d) { s.count = d->count; s.epoch = d->savedEpoch; }
      s.state = stateName(refDirState(k));
      s.http = refDirHttpCode(k);
      break;
    }
    case DIRL_DSTAR: {
      const DStarDirData *d = dstarDirData();
      if (d) { s.count = d->count; s.epoch = d->savedEpoch; }
      s.state = stateName(dstarDirState());
      s.http = dstarDirHttpCode();
      break;
    }
    case DIRL_PLAYER: {                          // the web player's voice decoders (Codec 2 + IMBE): one file
      s.count = playerDecoderReady() ? 1 : 0;
      s.epoch = playerDecoderSavedEpoch();
      s.state = stateName(playerDecoderState());
      s.http = playerDecoderHttpCode();
      break;
    }
    case DIRL_BANDS: {                           // band conditions: only while they are switched on
      BandData d;
      s.epoch = bandsFetched();
      s.state = bandsGet(d) ? "ready" : "loading";
      s.http = bandsHttpCode();
      break;
    }
    default:
      break;
  }
  return s;
}

static void refresh(DirList l) {
  switch (l) {
    case DIRL_DMRHOST: dmrHostDirRefresh(); break;
    case DIRL_TG:      tgDirRefresh(); break;
    case DIRL_XLX:     xlxDirRefresh(); break;
    case DIRL_YSF:     ysfDirRefresh(); break;
    case DIRL_FCS:     fcsDirRefresh(); break;
    case DIRL_M17:     m17DirRefresh(); break;
    case DIRL_P25:     refDirRefresh(RFD_P25); break;
    case DIRL_NXDN:    refDirRefresh(RFD_NXDN); break;
    case DIRL_DSTAR:   dstarDirRefresh(); break;
    case DIRL_PLAYER:  playerDecoderRefresh(); break;
    case DIRL_BANDS:   bandsRefresh(); break;
    default: break;
  }
}

static void sendStatus() {
  String j = "{\"why\":\"" + dirGateWhyClosed() + "\",\"pause\":" + (dirGatePauseDmr() ? "true" : "false") +
             ",\"paused\":" + (dirGateDmrPaused() ? "true" : "false") + ",\"items\":[";
  for (int i = 0; i < DIRL_COUNT; i++) {
    DirList l = (DirList)i;
    if (l == DIRL_BANDS && !bandsOn()) continue;   // the last one
    ListState s = listState(l);
    DirGateInfo g = dirGateInfo(l);
    if (i) j += ',';
    j += "{\"id\":" + String(i) + ",\"name\":\"" + dirListName(l) + "\",\"count\":" + String(s.count) +
         ",\"epoch\":" + String(s.epoch) + ",\"state\":\"" + s.state + "\",\"http\":" + String(s.http) +
         ",\"fails\":" + String(g.fails) + ",\"retry\":" + String(g.retryInMs / 1000) +
         ",\"waiting\":" + (g.waiting ? "true" : "false") + ",\"running\":" + (g.running ? "true" : "false") +
         ",\"tried\":" + (g.tried ? "true" : "false") + ",\"ok\":" + (g.lastOk ? "true" : "false") +
         ",\"last\":" + String(g.lastEpoch) + "}";
  }
  j += "]}";
  server.send(200, "application/json", j);
}

static void handleRefresh() {
  String id = server.arg("id");
  if (id == "all") {
    for (int i = 0; i < DIRL_COUNT; i++) refresh((DirList)i);
    addLogMessage("[Lists] Refresh of all lists asked from the web page");
    server.send(200, "text/plain", "All lists will be downloaded, one at a time, while the radio is quiet");
    return;
  }
  int n = id.toInt();
  if (id.isEmpty() || n < 0 || n >= DIRL_COUNT) { server.send(400, "text/plain", "ERROR: unknown list"); return; }
  if (n == DIRL_BANDS) {
    bool ok = bandsRefresh();
    server.send(ok ? 200 : 400, "text/plain", ok ? "Band conditions will be downloaded while the radio is quiet" : "Band conditions: at most once an hour, as the source asks");
    return;
  }
  refresh((DirList)n);
  addLogMessage(String("[Lists] Refresh of ") + dirListName((DirList)n) + " asked from the web page");
  server.send(200, "text/plain", String(dirListName((DirList)n)) + " will be downloaded while the radio is quiet");
}

static void handlePause() {
  bool on = server.arg("on") == "1" || server.arg("on") == "true";
  dirGateSetPauseDmr(on);
  addLogMessage(String("[Lists] Pause DMR during list downloads: ") + (on ? "on" : "off"));
  server.send(200, "text/plain", on ? "DMR pauses (logs out) while a list downloads" : "DMR stays connected during list downloads");
}

void registerListsRoutes() {
  server.on("/api/lists-status", HTTP_GET, sendStatus);
  server.on("/api/lists-refresh", HTTP_POST, handleRefresh);
  server.on("/api/lists-pause", HTTP_POST, handlePause);
}
