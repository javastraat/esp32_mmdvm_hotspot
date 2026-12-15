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

static const char *PD_URL  = "https://raw.githubusercontent.com/javastraat/esp32_mmdvm_hotspot/main/tools/codec2-wasm/dist/codec2.js.gz";
static const char *PD_DIR  = "/player";
static const char *PD_FILE = "/player/codec2.js.gz";
static const char *PD_TMP  = "/player/codec2.tmp";
static const char *PD_VER  = "/player/codec2.ver";       // "<version>\n<epoch>\n"
static const size_t PD_SIZE_GUESS = 200 * 1024;         // when the server sends no length
static const size_t PD_MARGIN     = 64 * 1024;          // LittleFS keeps this much free after the download
static const size_t PD_MAX        = 1024 * 1024;        // never more than this (a wrong URL / page)

static volatile int state = 0;                          // 0 none, 1 downloading, 2 ready, 3 failed
static volatile int lastHttp = 0;
static volatile bool wantLoad = false;
static bool checked = false;                            // the version file was read since boot
static bool ready = false;
static uint32_t savedEpoch = 0;
static unsigned long checkedMs = 0;

static void checkCopy() {
  // A copy found stays found; "none" is looked at again after 5 s (a copy put there by the file manager
  // or a restore is noticed without a restart)
  if (checked && (ready || millis() - checkedMs < 5000)) return;
  checked = true;
  checkedMs = millis();
  ready = false;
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

bool playerDecoderReady() { checkCopy(); return ready; }

void playerDecoderRequest() {
  if (playerDecoderReady() || state == 1) return;
  if (!dirGateDue(DIRL_PLAYER)) return;                 // failed before: waits for its next try
  wantLoad = true;
}

void playerDecoderRefresh() {
  dirGateClearWait(DIRL_PLAYER);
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
  size_t freeBytes = LittleFS.totalBytes() - LittleFS.usedBytes();
  if (LittleFS.exists(PD_FILE)) { File o = LittleFS.open(PD_FILE, "r"); if (o) { freeBytes += o.size(); o.close(); } }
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
  LittleFS.remove(PD_FILE);
  if (!LittleFS.rename(PD_TMP, PD_FILE)) { LittleFS.remove(PD_TMP); return false; }
  time_t now = time(nullptr);
  savedEpoch = now > 1700000000 ? (uint32_t)now : 0;
  File v = LittleFS.open(PD_VER, "w");
  if (v) { v.print(PLAYER_DECODER_VERSION "\n" + String(savedEpoch) + "\n"); v.close(); }
  addLogMessage("[Player] Decoder " PLAYER_DECODER_VERSION " saved in LittleFS (" + String(got / 1024) + " KB)");
  return true;
}

void processPlayerDecoder() {
  if (!wantLoad) return;
  wantLoad = false;
  if (!dirGateOpen(DIRL_PLAYER)) { wantLoad = true; return; }   // radio busy / low RAM: ask again later
  state = 1;
  bool ok = download();
  dirGateDone(DIRL_PLAYER, ok);
  checked = false;
  checkCopy();
  if (!ready) state = 3;
}
