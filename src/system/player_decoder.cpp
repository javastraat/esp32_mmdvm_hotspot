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
 * player_decoder.cpp - the web player's Codec 2 decoder in LittleFS (see player_decoder.h)
 */

#include "src/system/player_decoder.h"
#include "src/system/system_dirgate.h"
#include "src/system/system_logger.h"
#include "src/system/system_webserver.h"   // extern WebServer server
#include <LittleFS.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <time.h>

static const char *PD_URL  = "https://raw.githubusercontent.com/javastraat/esp32_mmdvm_hotspot/main/tools/voice-wasm/dist/voice.js.gz";
static const char *PD_DIR  = "/player";
static const char *PD_FILE = "/player/voice.js.gz";
static const char *PD_TMP  = "/player/voice.tmp";
static const char *PD_VER  = "/player/voice.ver";        // "<version>\n<epoch>\n"
// The Codec 2-only decoder of the firmware before P25 came to the player: replaced by voice.js, removed
static const char *const PD_OLD[] = {"/player/codec2.js.gz", "/player/codec2.ver", "/player/codec2.tmp"};
static const size_t PD_SIZE_GUESS = 200 * 1024;         // when the server sends no length
static const size_t PD_MARGIN     = 64 * 1024;          // LittleFS keeps this much free after the download
static const size_t PD_MAX        = 1024 * 1024;        // never more than this (a wrong URL / page)

static volatile int state = 0;                          // 0 none, 1 downloading, 2 ready, 3 failed
static volatile int lastHttp = 0;
static volatile bool wantLoad = false;
static bool forceLoad = false;                          // Server Lists "Refresh": download even with a copy
static bool checked = false;                            // the version file was read since boot
static bool ready = false;
static uint32_t savedEpoch = 0;
static unsigned long checkedMs = 0;

static void checkCopy() {
  static bool oldGone = false;
  if (!oldGone) {
    oldGone = true;
    for (const char *o : PD_OLD)
      if (LittleFS.exists(o)) { LittleFS.remove(o); if (strstr(o, ".gz")) addLogMessage("[Player] Old Codec 2 decoder removed from LittleFS (now voice.js: M17 + P25)"); }
  }
  // A copy found stays found; "none" is looked at again after 5 s (a copy put there by the file manager
  // or a restore is noticed without a restart)
  if (checked && (ready || millis() - checkedMs < 5000)) return;
  checked = true;
  checkedMs = millis();
  ready = false;
  if (state == 2) state = 0;                            // was here: until found again, none
  if (!LittleFS.exists(PD_FILE) || !LittleFS.exists(PD_VER)) return;
  File v = LittleFS.open(PD_VER, "r");
  if (!v) return;
  String ver = v.readStringUntil('\n');
  savedEpoch = (uint32_t)strtoul(v.readStringUntil('\n').c_str(), nullptr, 10);
  v.close();
  ver.trim();
  ready = ver == PLAYER_DECODER_VERSION;
  if (ready) state = 2;                                 // else keep "downloading" / "failed"
  else if (state == 2) state = 0;                       // a copy of another version: none (yet)
}

bool playerDecoderReady() {
  if (ready && !LittleFS.exists(PD_FILE)) checked = false;   // deleted (file manager, format): look again
  checkCopy();
  return ready;
}

void playerDecoderRequest() {
  if (playerDecoderReady() || state == 1) return;
  if (!dirGateDue(DIRL_PLAYER)) return;                 // failed before: waits for its next try
  wantLoad = true;
}

void playerDecoderRefresh() {
  dirGateClearWait(DIRL_PLAYER);
  forceLoad = true;
  wantLoad = true;
}

int playerDecoderState() { checkCopy(); return state; }
uint32_t playerDecoderSavedEpoch() { checkCopy(); return ready ? savedEpoch : 0; }
int playerDecoderHttpCode() { return lastHttp; }

bool playerDecoderServe() {
  if (!playerDecoderReady()) return false;
  File f = LittleFS.open(PD_FILE, "r");
  if (!f) { checked = false; return false; }
  // (streamFile adds "Content-Encoding: gzip" itself for a .gz file: not again here, two would mean gzipped twice)
  server.sendHeader("Cache-Control", "public, max-age=31536000, immutable");   // the page asks ?v=<version>
  server.streamFile(f, "application/javascript");
  f.close();
  return true;
}

// PD_TMP is complete and checked: make it the copy
static bool install(size_t bytes, const char *how) {
  LittleFS.remove(PD_FILE);
  if (!LittleFS.rename(PD_TMP, PD_FILE)) { LittleFS.remove(PD_TMP); return false; }
  time_t now = time(nullptr);
  savedEpoch = now > 1700000000 ? (uint32_t)now : 0;
  File v = LittleFS.open(PD_VER, "w");
  if (v) { v.print(PLAYER_DECODER_VERSION "\n" + String(savedEpoch) + "\n"); v.close(); }
  addLogMessage("[Player] Decoder " PLAYER_DECODER_VERSION " saved in LittleFS (" + String(bytes / 1024) + " KB, " + how + ")");
  if (!forceLoad) { wantLoad = false; dirGateCancel(DIRL_PLAYER); }   // a queued GitHub download is not needed now
  checked = false;
  checkCopy();
  return true;
}

// Free LittleFS space for a new copy (the old copy counts as free: it is replaced)
static size_t freeForCopy() {
  size_t freeBytes = LittleFS.totalBytes() - LittleFS.usedBytes();
  if (LittleFS.exists(PD_FILE)) { File o = LittleFS.open(PD_FILE, "r"); if (o) { freeBytes += o.size(); o.close(); } }
  return freeBytes;
}

static bool download() {
  WiFiClientSecure client;
  client.setInsecure();                                 // public, read-only file of this project
  HTTPClient http;
  http.begin(client, PD_URL);
  http.setUserAgent("esp32-mmdvm-hotspot");
  http.setTimeout(10000);
  int code = http.GET();
  lastHttp = code;
  if (code != 200) {
    http.end();
    addLogMessage("[Player] Decoder download failed (HTTP " + String(code) + "), the player uses GitHub");
    return false;
  }
  int total = http.getSize();
  size_t need = (total > 0 ? (size_t)total : PD_SIZE_GUESS) + PD_MARGIN;
  size_t freeBytes = freeForCopy();
  if (total > (int)PD_MAX || freeBytes < need) {
    http.end();
    addLogMessage("[Player] Not enough space in LittleFS for the decoder (" + String(freeBytes / 1024) + " KB free, " +
                  String(need / 1024) + " KB needed), the player uses GitHub");
    return false;
  }
  if (!LittleFS.exists(PD_DIR)) LittleFS.mkdir(PD_DIR);
  File f = LittleFS.open(PD_TMP, "w");
  if (!f) { http.end(); addLogMessage("[Player] Cannot write the decoder to LittleFS"); return false; }
  WiFiClient *s = http.getStreamPtr();
  uint8_t buf[1024];
  size_t got = 0;
  bool ok = true;
  unsigned long last = millis();
  while ((http.connected() || s->available()) && (total < 0 || got < (size_t)total) && millis() - last < 10000) {
    int n = s->available();
    if (n <= 0) { vTaskDelay(2 / portTICK_PERIOD_MS); continue; }
    n = s->readBytes(buf, n > (int)sizeof(buf) ? sizeof(buf) : n);
    if (n <= 0) continue;
    if (got == 0 && (n < 2 || buf[0] != 0x1f || buf[1] != 0x8b)) { ok = false; break; }   // not gzip
    if (f.write(buf, n) != (size_t)n) { ok = false; break; }
    got += n;
    if (got > PD_MAX) { ok = false; break; }
    last = millis();
  }
  f.close();
  http.end();
  if (!ok || got == 0 || (total > 0 && got != (size_t)total)) {
    LittleFS.remove(PD_TMP);
    addLogMessage("[Player] Decoder download incomplete (" + String(got) + " bytes), the player uses GitHub");
    return false;
  }
  return install(got, "downloaded from GitHub");
}

void processPlayerDecoder() {
  if (!wantLoad) return;
  wantLoad = false;
  if (playerDecoderReady() && !forceLoad) { dirGateCancel(DIRL_PLAYER); return; }   // a player handed its copy over
  if (!dirGateOpen(DIRL_PLAYER)) { wantLoad = true; return; }   // radio busy / low RAM: ask again later
  forceLoad = false;
  state = 1;
  bool ok = download();
  dirGateDone(DIRL_PLAYER, ok);
  checked = false;
  checkCopy();
  if (!ready) state = 3;
}

// ---- The player hands over its copy ---------------------------------------------------------------
// The player loaded the decoder from GitHub (the hotspot had none): it sends that file, gzipped by the
// browser, as a form upload to /api/player/decoder?v=<version>. A plain upload over the LAN needs no TLS
// and little RAM, so it is fine during a call (the GitHub download above waits for a quiet radio, which a
// busy talkgroup may not give for hours). Checked like the download: this firmware's version, gzip,
// at most 1 MB, LittleFS keeps 64 KB free. Login needed, like every /api/ route.
// &replace=1: the player found this hotspot's copy incomplete (a stale GitHub cache handed over an older file under
// this version): the new one replaces it.
static File upFile;
static size_t upBytes = 0;
static size_t upFree = 0;                               // free space at the start (the copy being written uses it)
static bool upOk = false;
static String upError;

void playerDecoderUpload() {
  HTTPUpload &up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    upBytes = 0;
    upOk = true;
    upError = "";
    if (server.arg("v") != PLAYER_DECODER_VERSION) { upOk = false; upError = "other decoder version"; return; }
    if (playerDecoderReady() && server.arg("replace") != "1") { upOk = false; upError = "already here"; return; }
    upFree = freeForCopy();
    if (upFree < PD_SIZE_GUESS + PD_MARGIN) { upOk = false; upError = "not enough space in LittleFS"; return; }
    if (!LittleFS.exists(PD_DIR)) LittleFS.mkdir(PD_DIR);
    upFile = LittleFS.open(PD_TMP, "w");
    if (!upFile) { upOk = false; upError = "cannot write LittleFS"; }
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (!upOk) return;
    if (upBytes == 0 && (up.currentSize < 2 || up.buf[0] != 0x1f || up.buf[1] != 0x8b)) { upOk = false; upError = "not gzip"; }
    else if (upBytes + up.currentSize > PD_MAX || upBytes + up.currentSize + PD_MARGIN > upFree) { upOk = false; upError = "too big"; }
    else if (upFile.write(up.buf, up.currentSize) != up.currentSize) { upOk = false; upError = "write error"; }
    else upBytes += up.currentSize;
  } else if (up.status == UPLOAD_FILE_END || up.status == UPLOAD_FILE_ABORTED) {
    if (upFile) upFile.close();
    if (up.status == UPLOAD_FILE_ABORTED) { upOk = false; upError = "upload aborted"; }
    if (!upOk || upBytes == 0) LittleFS.remove(PD_TMP);
  }
}

// GET /api/player/decoder-status: the player asks at every Play whether to hand over its copy
// ({"ready":false,"room":true} = please send it). Not here: the GitHub download is queued as a backup.
void playerDecoderStatus() {
  bool ready = playerDecoderReady();
  bool room = ready || freeForCopy() >= PD_SIZE_GUESS + PD_MARGIN;
  if (!ready) playerDecoderRequest();
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", String("{\"ready\":") + (ready ? "true" : "false") + ",\"room\":" +
              (room ? "true" : "false") + ",\"v\":\"" PLAYER_DECODER_VERSION "\"}");
}

void playerDecoderUploadDone() {
  if (upOk && upBytes > 0 && install(upBytes, "from the player")) {
    server.send(200, "text/plain", "OK");
    return;
  }
  if (upError != "already here")
    addLogMessage("[Player] Decoder from the player not kept: " + (upError.length() ? upError : String("empty")));
  server.send(upError == "already here" ? 200 : 400, "text/plain", upError.length() ? upError : String("empty"));
}
