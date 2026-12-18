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
 * mmdvm_dstar.cpp - D-Star mode (see mmdvm_dstar.h, MODES.md)
 * D-Star mode ported from fernandofatech's Community Edition fork
 * (github.com/fernandofatech/esp32-mmdvm-hotspot-ce), all credit to him.
 *
 * Everything here runs in the multi-mode core task (ops hooks), except the request functions and the
 * getters, which other tasks call.
 *
 * RF -> network: the modem gives a 41-byte header (CRC checked), then 12-byte voice frames and EOT (or
 *   "lost"). A UR command in the header ("       U", "XLX123BL" ...) is carried out when the radio
 *   unkeys and never forwarded. Otherwise the header is rewritten for the reflector (RPT1 / RPT2 the way
 *   ircDDBGateway does it, UR CQCQCQ) and every frame goes out: DExtra sends a header packet and then
 *   27-byte frames, DCS carries the header in every 100-byte packet.
 * Network -> RF: a header addressed to this hotspot (RPT1 = CALL G, RPT2 = CALL module), then the frames
 *   with the sync regenerated on frame 0 and silence in place of lost frames, then EOT. The modem
 *   commands differ per frame (0x10 header, 0x11 data, 0x13 EOT), so this mode queues the command as the
 *   first byte of each TX payload (ops.txCmd = 0, see MODES.md).
 * Local transmissions: a short reply after UR commands (header + text in the slow data) and the echo
 *   test ("       E": what you said is played back when you unkey).
 */
#include "src/mmdvm/mmdvm_dstar.h"
#include "src/system/net_resolve.h"   // netHostByName(): WiFi.hostByName is not task-safe (CE f78a48a)
#include "src/mmdvm/mmdvm_mode.h"
#include "src/mmdvm/mmdvm_dmr.h"
#include "src/mmdvm/dstar_codec.h"
#include "src/system/system_logger.h"
#include "src/system/system_activity.h"
#include "src/system/system_dstardir.h"
#include "src/system/system_ysfdir.h"           // radioid.net name lookup by callsign (shared with YSF)
#include "src/system/system_eth.h"
#include "src/system/voice_tap.h"
#include "src/services/service_mqtt.h"
#include <WiFi.h>
#include <WiFiUdp.h>
#include <Preferences.h>
#include <esp_heap_caps.h>
#include <esp_random.h>
#include <time.h>

extern String userCallsign;
extern String mqttDstarTaskTopic;

static const uint8_t CMD_DSTAR_HEADER = 0x10;
static const uint8_t CMD_DSTAR_DATA = 0x11;
static const uint8_t CMD_DSTAR_LOST = 0x12;
static const uint8_t CMD_DSTAR_EOT = 0x13;

DStarSettings dstarSettings = {'B', "INFO", "", 'C', "", 0, true, true};
char dstarFavorites[DSTAR_MAX_FAVORITES][8];
int dstarFavoriteCount = 0;
DStarStats dstarStats;
TaskHandle_t dstarTaskHandle = NULL;               // D-Star has no task of its own (kept for the modem flasher)

void initDstarTask() {}                            // the mode core runs D-Star (see MODES.md)

static char upperLetter(char c, char def) {
  c = (char)toupper((unsigned char)c);
  return (c >= 'A' && c <= 'Z') ? c : def;
}

// ---------------------------------------------------------------------------------------------
// Settings
// ---------------------------------------------------------------------------------------------
static void favsFromString(const String &s) {
  dstarFavoriteCount = 0;
  int start = 0;
  while (start < (int)s.length() && dstarFavoriteCount < DSTAR_MAX_FAVORITES) {
    int comma = s.indexOf(',', start);
    if (comma < 0) comma = s.length();
    String f = s.substring(start, comma);
    char n[7];
    if (f.length() == 7 && dstarNormaliseReflector(f.substring(0, 6).c_str(), n) && f[6] >= 'A' && f[6] <= 'Z' &&
        !dstarIsFavorite(n, f[6])) {
      memcpy(dstarFavorites[dstarFavoriteCount], n, 6);
      dstarFavorites[dstarFavoriteCount][6] = f[6];
      dstarFavorites[dstarFavoriteCount][7] = 0;
      dstarFavoriteCount++;
    }
    start = comma + 1;
  }
}

static String favsToString() {
  String s;
  for (int i = 0; i < dstarFavoriteCount; i++) { if (i) s += ','; s += dstarFavorites[i]; }
  return s;
}

void dstarLoadSettings() {
  Preferences p;
  if (!p.begin("dstar", true)) return;            // never saved: defaults
  dstarSettings.module = upperLetter(p.getUChar("module", 'B'), 'B');
  strlcpy(dstarSettings.suffix, p.getString("suffix", "INFO").c_str(), sizeof(dstarSettings.suffix));
  char n[7];
  String r = p.getString("refl", "");
  if (dstarNormaliseReflector(r.c_str(), n)) strlcpy(dstarSettings.reflName, n, sizeof(dstarSettings.reflName));
  else dstarSettings.reflName[0] = 0;
  dstarSettings.reflModule = upperLetter(p.getUChar("rmod", 'C'), 'C');
  strlcpy(dstarSettings.host, p.getString("host", "").c_str(), sizeof(dstarSettings.host));
  dstarSettings.txLevel = p.getUChar("txl", 0);
  dstarSettings.autoLink = p.getBool("autolink", true);
  dstarSettings.replies = p.getBool("replies", true);
  favsFromString(p.getString("favs", ""));
  p.end();
}

void dstarSaveSettings() {
  Preferences p;
  if (!p.begin("dstar", false)) return;
  p.putUChar("module", (uint8_t)dstarSettings.module);
  p.putString("suffix", dstarSettings.suffix);
  p.putString("refl", dstarSettings.reflName);
  p.putUChar("rmod", (uint8_t)dstarSettings.reflModule);
  p.putString("host", dstarSettings.host);
  p.putUChar("txl", dstarSettings.txLevel);
  p.putBool("autolink", dstarSettings.autoLink);
  p.putBool("replies", dstarSettings.replies);
  p.putString("favs", favsToString());
  p.end();
}

bool dstarIsFavorite(const char *name, char module) {
  for (int i = 0; i < dstarFavoriteCount; i++)
    if (!strncmp(dstarFavorites[i], name, 6) && dstarFavorites[i][6] == module) return true;
  return false;
}

bool dstarToggleFavorite(const char *name, char module) {
  char n[7];
  if (!dstarNormaliseReflector(name, n)) return false;
  module = upperLetter(module, 0);
  if (!module) return false;
  for (int i = 0; i < dstarFavoriteCount; i++)
    if (!strncmp(dstarFavorites[i], n, 6) && dstarFavorites[i][6] == module) {
      for (int j = i; j < dstarFavoriteCount - 1; j++) memcpy(dstarFavorites[j], dstarFavorites[j + 1], 8);
      dstarFavoriteCount--;
      dstarSaveSettings();
      return false;
    }
  if (dstarFavoriteCount >= DSTAR_MAX_FAVORITES) return false;
  memcpy(dstarFavorites[dstarFavoriteCount], n, 6);
  dstarFavorites[dstarFavoriteCount][6] = module;
  dstarFavorites[dstarFavoriteCount][7] = 0;
  dstarFavoriteCount++;
  dstarSaveSettings();
  return true;
}

// ---------------------------------------------------------------------------------------------
// Requests from other tasks
// ---------------------------------------------------------------------------------------------
static portMUX_TYPE reqMux = portMUX_INITIALIZER_UNLOCKED;
static volatile bool reqLink = false, reqUnlink = false;
static char reqName[7];
static char reqModule = 0;
static char reqHost[40];

bool dstarRequestLink(const char *name, char module, const char *host) {
  char n[7];
  if (!dstarNormaliseReflector(name, n)) return false;
  module = upperLetter(module, 0);
  if (!module) return false;
  portENTER_CRITICAL(&reqMux);
  memcpy(reqName, n, 7);
  reqModule = module;
  strlcpy(reqHost, host ? host : "", sizeof(reqHost));
  reqUnlink = false;
  reqLink = true;
  portEXIT_CRITICAL(&reqMux);
  return true;
}

void dstarRequestUnlink() { reqLink = false; reqUnlink = true; }

// ---------------------------------------------------------------------------------------------
// Link state
// ---------------------------------------------------------------------------------------------
static WiFiUDP udp;
static volatile DStarLinkState linkState = DSL_NONE;
static DStarProto proto = DSP_NONE;
static char protoRefl[7];                          // the name in the packets ("DCS123" for XLX123)
static char reflHost[40];
static IPAddress reflIp;
static bool udpOpen = false;
static unsigned long lastPollMs = 0, lastReflRxMs = 0, linkStartMs = 0, lastTryMs = 0, lastConnectMs = 0,
                     waitListMs = 0;
static char myCall[8];                             // own callsign, upper case, max 7

DStarLinkState dstarLinkState() { return linkState; }
bool dstarLinked() { return linkState == DSL_LINKED; }

String dstarLinkedName() {
  if (!dstarSettings.reflName[0]) return "";
  return String(dstarSettings.reflName) + " " + dstarSettings.reflModule;
}

#ifndef TFT_N
#define TFT_N(s) s                                 // marks the texts for the screen translations
#endif
const char *dstarLinkStateName(DStarLinkState s) {
  switch (s) {
    case DSL_NONE:        return TFT_N("no reflector");
    case DSL_WAIT_NET:    return TFT_N("waiting for network");
    case DSL_WAIT_LIST:   return TFT_N("loading the list");
    case DSL_NOT_FOUND:   return TFT_N("not in the list");
    case DSL_DNS_FAIL:    return TFT_N("no answer");
    case DSL_LINKING:     return TFT_N("linking");
    case DSL_LINKED:      return TFT_N("linked");
    case DSL_LOST:        return TFT_N("reflector lost");
    case DSL_REFUSED:     return TFT_N("link refused");
    case DSL_UNSUPPORTED: return TFT_N("REF not supported");
    case DSL_NO_CALLSIGN: return TFT_N("no callsign set");
  }
  return "?";
}

static bool netUp() { return WiFi.status() == WL_CONNECTED || ethConnected; }

static void buildMyCall() {
  String c = userCallsign;
  c.trim();
  c.toUpperCase();
  int sp = c.indexOf(' ');
  if (sp > 0) c = c.substring(0, sp);
  strlcpy(myCall, c.substring(0, 7).c_str(), sizeof(myCall));
}

static void sendPacket(const uint8_t *data, int len) {
  if (!udpOpen) return;
  udp.beginPacket(reflIp, dstarProtoPort(proto));
  udp.write(data, len);
  if (udp.endPacket()) dstarStats.pktOut++;
}

static const char *DCS_HTML =
    "<table border=\"0\" width=\"95%\"><tr><td width=\"4%\"><img border=\"0\" src=hotspot.jpg></td>"
    "<td width=\"96%\"><font size=\"2\"><b>HOTSPOT</b> ESP32 MMDVM Hotspot CE</font></td></tr></table>";

// The two bigger packet buffers live in PSRAM (allocated on first use, kept): about 1.1 KB less
// internal RAM than the static arrays of the CE version. Only the D-Star task touches them.
static uint8_t *psBuf(size_t n) {
  void *b = heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  return (uint8_t *)(b ? b : malloc(n));           // boards without PSRAM
}

static void sendConnect() {
  if (proto == DSP_DEXTRA) {
    uint8_t p[DEXTRA_CONNECT_LEN];
    dextraBuildConnect(p, myCall, dstarSettings.module, dstarSettings.reflModule);
    sendPacket(p, sizeof(p));
  } else {
    static uint8_t *p = nullptr;                   // 519 bytes: not on the task stack
    if (!p) p = psBuf(DCS_CONNECT_LEN);
    if (!p) return;
    dcsBuildConnect(p, myCall, dstarSettings.module, protoRefl, dstarSettings.reflModule, DCS_HTML);
    sendPacket(p, DCS_CONNECT_LEN);
  }
  lastConnectMs = millis();
}

static void sendPoll() {
  if (proto == DSP_DEXTRA) {
    uint8_t p[DEXTRA_POLL_LEN];
    dextraBuildPoll(p, myCall, dstarSettings.module);
    sendPacket(p, sizeof(p));
  } else {
    uint8_t p[DCS_POLL_LEN];
    dcsBuildPoll(p, myCall, dstarSettings.module, protoRefl, dstarSettings.reflModule);
    sendPacket(p, sizeof(p));
  }
  dstarStats.pollsOut++;
  lastPollMs = millis();
}

static void sendUnlink() {
  for (int i = 0; i < 3; i++) {
    if (proto == DSP_DEXTRA) {
      uint8_t p[DEXTRA_CONNECT_LEN];
      dextraBuildConnect(p, myCall, dstarSettings.module, ' ');
      sendPacket(p, sizeof(p));
    } else {
      uint8_t p[DCS_UNLINK_LEN];
      dcsBuildUnlink(p, myCall, dstarSettings.module, protoRefl);
      sendPacket(p, sizeof(p));
    }
  }
}

static void closeUdp() {
  if (udpOpen) udp.stop();
  udpOpen = false;
}

static void dropLink(bool unlink) {
  if (unlink && (linkState == DSL_LINKED || linkState == DSL_LINKING)) {
    sendUnlink();
    addLogMessage("[D-Star] Unlinked from " + dstarLinkedName());
    publishMqtt(mqttDstarTaskTopic.c_str(), "{\"event\":\"unlinked\",\"reflector\":\"" + dstarLinkedName() + "\"}");
  }
  closeUdp();
  linkState = DSL_NONE;
}

static void startLink() {
  buildMyCall();
  closeUdp();
  proto = dstarReflectorProto(dstarSettings.reflName);
  memcpy(protoRefl, dstarSettings.reflName, 7);
  if (!strncmp(protoRefl, "XLX", 3)) memcpy(protoRefl, "DCS", 3);   // XLX over DCS, as ircDDBGateway does
  lastTryMs = 0;
  waitListMs = 0;
  if (!dstarSettings.reflName[0]) linkState = DSL_NONE;
  else if (!myCall[0] || !strcmp(myCall, "N0CALL")) linkState = DSL_NO_CALLSIGN;
  else if (proto == DSP_DPLUS) {
    linkState = DSL_UNSUPPORTED;
    addLogMessage(String("[D-Star] ") + dstarSettings.reflName +
                  " is a REF (DPlus) reflector: it needs a registered gateway and is not supported. Most REF "
                  "reflectors are reachable through XLX / DCS.");
  } else if (proto == DSP_NONE) linkState = DSL_NONE;
  else linkState = DSL_WAIT_NET;
}

// ---------------------------------------------------------------------------------------------
// Calls (display, last callers)
// ---------------------------------------------------------------------------------------------
static const int CALLER_SLOTS = 8;
static DStarCaller callers[CALLER_SLOTS];
static int callerHead = 0, callerCount = 0;
static portMUX_TYPE callerMux = portMUX_INITIALIZER_UNLOCKED;
static char shownText[DSTAR_TEXT_LEN + 1] = "";   // slow data text of the call on the air (TFT / web)

static void callerAdd(const char *call, const char *suffix, bool rf) {
  portENTER_CRITICAL(&callerMux);
  DStarCaller &c = callers[callerHead];
  strlcpy(c.call, call, sizeof(c.call));
  strlcpy(c.suffix, suffix, sizeof(c.suffix));
  c.text[0] = 0;
  c.rf = rf;
  c.epoch = (uint32_t)time(nullptr);
  c.secs = 0;
  callerHead = (callerHead + 1) % CALLER_SLOTS;
  if (callerCount < CALLER_SLOTS) callerCount++;
  shownText[0] = 0;
  portEXIT_CRITICAL(&callerMux);
}

static void callerEnd(unsigned long ms) {
  portENTER_CRITICAL(&callerMux);
  if (callerCount) {
    DStarCaller &c = callers[(callerHead - 1 + CALLER_SLOTS) % CALLER_SLOTS];
    c.secs = (uint16_t)min<unsigned long>(ms / 1000, 65535);
    strlcpy(c.text, shownText, sizeof(c.text));
  }
  portEXIT_CRITICAL(&callerMux);
}

static void setShownText(const char *t) {
  char tmp[DSTAR_TEXT_LEN + 1];
  strlcpy(tmp, t, sizeof(tmp));
  int n = strlen(tmp);
  while (n && tmp[n - 1] == ' ') tmp[--n] = 0;
  portENTER_CRITICAL(&callerMux);
  memcpy(shownText, tmp, sizeof(tmp));
  portEXIT_CRITICAL(&callerMux);
}

String dstarCallText() {
  char t[DSTAR_TEXT_LEN + 1];
  portENTER_CRITICAL(&callerMux);
  memcpy(t, shownText, sizeof(t));
  portEXIT_CRITICAL(&callerMux);
  return String(t);
}

int dstarLastCallers(DStarCaller *out, int max) {
  portENTER_CRITICAL(&callerMux);
  int n = min(max, callerCount);
  for (int i = 0; i < n; i++) out[i] = callers[(callerHead - 1 - i + 2 * CALLER_SLOTS) % CALLER_SLOTS];
  portEXIT_CRITICAL(&callerMux);
  return n;
}

// Show the call on the TFT / web / OLED (refreshes the display timeout; the name comes when known)
static void showCall(const char *my, const String &dest, bool fromNet, bool fresh) {
  if (fresh) setModeCallRoute(MMDVM_MODE_DSTAR, dest, fromNet);
  String name, city, country;
  ysfNameLookup(my, name, city, country);
  setDmrTxUserInfo(my, my, name, city, "", country);
}

static String destForDisplay() {
  return dstarLinked() ? dstarLinkedName() : String("not linked");
}

// ---------------------------------------------------------------------------------------------
// Local transmissions: replies to UR commands and the echo test
// ---------------------------------------------------------------------------------------------
static const int ECHO_MAX_FRAMES = 3000;           // 60 s
static const int REPLY_FRAMES = 42;                // two superframes: the radio sees the text twice
static uint8_t *echoBuf = nullptr;                 // PSRAM, made at the first echo
static int echoFrames = 0;
enum PlayKind : uint8_t { PLAY_NONE, PLAY_REPLY, PLAY_ECHO };
static PlayKind playKind = PLAY_NONE;
static uint8_t playHeader[DSTAR_HEADER_LEN];
static char playText[DSTAR_TEXT_LEN + 1];
static int playIndex = -1, playCount = 0;          // -1 = header not sent yet
static unsigned long playAtMs = 0;

static void startPlayback(PlayKind kind, const char *urTo, const char *my, const char *suffix, const char *text,
                          int frames, unsigned long delayMs) {
  char rpt1[9], rpt2[9];
  dstarRepeaterCall(myCall, 'G', rpt1);
  dstarRepeaterCall(myCall, dstarSettings.module, rpt2);
  dstarHeaderBuild(playHeader, rpt2, rpt1, urTo, my, suffix);
  strlcpy(playText, text ? text : "", sizeof(playText));
  playKind = kind;
  playIndex = -1;
  playCount = frames;
  playAtMs = millis() + delayMs;
}

static void queueReply(const char *urTo, const char *text) {
  if (!dstarSettings.replies) return;
  char me[9];
  dstarRepeaterCall(myCall, dstarSettings.module, me);
  startPlayback(PLAY_REPLY, urTo, me, dstarSettings.suffix, text, REPLY_FRAMES, 1000);
  addLogMessage(String("[D-Star] Reply on the radio: ") + text);
}

static void enqueueCmd(uint8_t cmd, const uint8_t *data, int len) {
  uint8_t p[1 + DSTAR_HEADER_LEN];
  p[0] = cmd;
  if (len) memcpy(p + 1, data, len);
  mmdvmTxEnqueue(p, (uint8_t)(1 + len));
}

static void playbackLoop(unsigned long now, bool busy) {
  if (playKind == PLAY_NONE) return;
  if (busy) { if (playIndex < 0) playAtMs = now + 1000; else { enqueueCmd(CMD_DSTAR_EOT, nullptr, 0); playKind = PLAY_NONE; } return; }
  if ((long)(now - playAtMs) < 0) return;
  if (playIndex < 0) {
    enqueueCmd(CMD_DSTAR_HEADER, playHeader, DSTAR_HEADER_LEN);
    playIndex = 0;
  }
  while (playIndex < playCount && mmdvmTxQueued() < 30) {
    uint8_t f[DSTAR_FRAME_LEN];
    uint8_t seq = playIndex % 21;
    if (playKind == PLAY_ECHO && echoBuf) {
      memcpy(f, echoBuf + playIndex * DSTAR_FRAME_LEN, DSTAR_FRAME_LEN);
      if (seq == 0) memcpy(f + DSTAR_AMBE_LEN, DSTAR_SYNC, 3);
      else if (dstarIsSyncFrame(f)) memcpy(f + DSTAR_AMBE_LEN, DSTAR_NULL_SLOW, 3);
    } else {
      memcpy(f, DSTAR_NULL_AMBE, DSTAR_AMBE_LEN);
      dstarSlowTextEncode(playText, seq, f + DSTAR_AMBE_LEN);
    }
    enqueueCmd(CMD_DSTAR_DATA, f, DSTAR_FRAME_LEN);
    playIndex++;
  }
  if (playIndex >= playCount) {
    enqueueCmd(CMD_DSTAR_EOT, nullptr, 0);
    playKind = PLAY_NONE;
  }
}

// ---------------------------------------------------------------------------------------------
// RF side
// ---------------------------------------------------------------------------------------------
static bool rfActive = false;
static uint8_t rfHeader[DSTAR_HEADER_LEN];        // as sent to the reflector
static DStarHeaderInfo rfInfo;
static DStarUrParsed rfCmd;
static uint16_t rfStream = 0;
static uint8_t rfSeq = 0;
static uint32_t rfFrames = 0, rfCounter = 0;
static unsigned long rfLastMs = 0, rfStartMs = 0;
static DStarSlowText rfText;
static bool rfForward = false;                     // frames go to the reflector
static bool rfEcho = false;

// Network side
static bool netActive = false;
static uint16_t netStream = 0;
static uint8_t netExpect = 0;
static int netLastSeq = -1;
static char netMy[9], netSuffix[5];
static unsigned long netLastMs = 0, netStartMs = 0;
static uint32_t netFrames = 0;
static DStarSlowText netText;

static void netEnd(const char *why, bool sendEot);

bool dstarRfActive() { return rfActive; }
bool dstarNetActive() { return netActive; }

static RfTot rfTot;

static void sendRfFrameToNet(const uint8_t *frame, bool last) {
  if (!rfForward || linkState != DSL_LINKED || !rfTotPass(rfTot, "D-Star")) return;
  if (proto == DSP_DEXTRA) {
    uint8_t p[DEXTRA_FRAME_LEN];
    dextraBuildFrame(p, rfStream, rfSeq, frame, last);
    sendPacket(p, sizeof(p));
  } else {
    uint8_t p[DCS_VOICE_LEN];
    dcsBuildVoice(p, rfHeader, rfStream, rfSeq, frame, rfCounter++, rfText.mask ? rfText.text : nullptr, last);
    sendPacket(p, sizeof(p));
  }
  dmrLastNetTxMs = millis();
}

static String urLabel(const DStarUrParsed &c) {
  switch (c.cmd) {
    case DSU_UNLINK: return "UNLINK";
    case DSU_INFO:   return "INFO";
    case DSU_ECHO:   return "ECHO";
    case DSU_LINK:   return String("LINK ") + c.reflector + " " + c.module;
    default:         return "";
  }
}

static void rfStart(const uint8_t *hdr) {
  dstarHeaderInfo(hdr, rfInfo);
  rfCmd = dstarParseUr((const char *)hdr + DSH_UR);
  rfActive = true;
  rfFrames = 0;
  rfCounter = 0;
  rfSeq = 0;
  rfStartMs = rfLastMs = millis();
  rfTotStart(rfTot, rfStartMs);
  rfText.reset();
  rfEcho = rfCmd.cmd == DSU_ECHO;
  echoFrames = 0;
  rfStream = (uint16_t)(esp_random() | 1);
  dstarStats.rfCalls++;
  dmrRfRxActive = true;
  const char *my = rfInfo.my[0] ? rfInfo.my : myCall;
  ysfNameRequest(my);
  callerAdd(my, rfInfo.suffix, true);
  String cmd = urLabel(rfCmd);
  showCall(my, cmd.length() ? String("UR ") + cmd : destForDisplay(), false, true);
  if (rfCmd.cmd != DSU_NONE) {
    dstarStats.commands++;
    rfForward = false;
    addLogMessage(String("[D-Star] RF command from ") + my + ": UR \"" + rfInfo.ur + "\" (" + cmd + ")");
    return;
  }
  // Header for the reflector: CQCQCQ, flags 0, the repeater fields ircDDBGateway uses for outgoing links
  char rpt1[9], rpt2[9];
  if (proto == DSP_DEXTRA) {
    dstarRepeaterCall(protoRefl, 'G', rpt1);
    dstarRepeaterCall(protoRefl, dstarSettings.reflModule, rpt2);
  } else {
    dstarRepeaterCall(myCall, dstarSettings.module, rpt1);
    dstarRepeaterCall(protoRefl, dstarSettings.reflModule, rpt2);
  }
  dstarHeaderBuild(rfHeader, rpt2, rpt1, "CQCQCQ", rfInfo.my, rfInfo.suffix);
  rfForward = linkState == DSL_LINKED;
  if (rfForward && proto == DSP_DEXTRA) {
    uint8_t p[DEXTRA_HEADER_LEN];
    dextraBuildHeader(p, rfStream, rfHeader);
    sendPacket(p, sizeof(p));
    sendPacket(p, sizeof(p));                      // twice: a lost header loses the whole call on DExtra
  }
  addLogMessage(String("[D-Star] RF→Net: ") + my + (rfInfo.suffix[0] ? String("/") + rfInfo.suffix : String("")) +
                " → " + (rfForward ? dstarLinkedName() : String("(not linked) - not sent")) +
                " (RPT1 \"" + rfInfo.rpt1 + "\" RPT2 \"" + rfInfo.rpt2 + "\")");
  publishMqtt(mqttDstarTaskTopic.c_str(), String("{\"event\":\"rf2net\",\"src\":\"") + my + "\",\"reflector\":\"" +
                                            dstarLinkedName() + "\"}");
}

static void runCommand(const DStarUrParsed &c, const char *my) {
  char text[DSTAR_TEXT_LEN + 1];
  switch (c.cmd) {
    case DSU_UNLINK:
      if (dstarSettings.reflName[0]) {
        snprintf(text, sizeof(text), "Unlinked %s %c", dstarSettings.reflName, dstarSettings.reflModule);
        dropLink(true);
        dstarSettings.reflName[0] = 0;
        dstarSaveSettings();
      } else {
        strlcpy(text, "Not linked", sizeof(text));
      }
      queueReply(my, text);
      break;
    case DSU_LINK: {
      DStarProto p = dstarReflectorProto(c.reflector);
      if (p == DSP_DPLUS) {
        snprintf(text, sizeof(text), "%s not supported", c.reflector);
        addLogMessage(String("[D-Star] ") + c.reflector + ": REF (DPlus) needs a registered gateway; try XLX / DCS");
        queueReply(my, text);
        break;
      }
      dropLink(true);
      memcpy(dstarSettings.reflName, c.reflector, 7);
      dstarSettings.reflModule = c.module;
      dstarSaveSettings();
      addLogMessage(String("[D-Star] Linking to ") + c.reflector + " " + c.module + " (UR command)");
      startLink();
      snprintf(text, sizeof(text), "Linking %s %c", c.reflector, c.module);
      queueReply(my, text);
      break;
    }
    case DSU_INFO:
      if (dstarLinked()) snprintf(text, sizeof(text), "Linked %s %c", dstarSettings.reflName, dstarSettings.reflModule);
      else if (dstarSettings.reflName[0]) snprintf(text, sizeof(text), "%s %c %s", dstarSettings.reflName,
                                                   dstarSettings.reflModule, dstarLinkStateName(linkState));
      else strlcpy(text, "Not linked", sizeof(text));
      queueReply(my, text);
      break;
    case DSU_ECHO:
      if (echoFrames > 10 && echoBuf) {
        startPlayback(PLAY_ECHO, my, my, rfInfo.suffix, "", echoFrames, 1000);
        addLogMessage(String("[D-Star] Echo: playing back ") + String(echoFrames * DSTAR_FRAME_MS / 100 / 10.0f, 1) + " s");
      }
      break;
    default:
      break;
  }
}

static void rfEnd(const char *why) {
  if (!rfActive) return;
  rfActive = false;
  dmrRfRxActive = false;
  if (rfForward) {
    rfSeq = (rfSeq + 1) % 21;
    sendRfFrameToNet(DSTAR_END_FRAME, true);
  }
  unsigned long dur = millis() - rfStartMs;
  callerEnd(dur);
  addLogMessage(String("[D-Star] RF ended: ") + rfInfo.my + " (" + String(rfFrames) + " frames, " +
                String(dur / 100 / 10.0f, 1) + " s, " + why + ")" + (rfText.mask ? String(" text \"") + rfText.text + "\"" : String("")));
  if (rfCmd.cmd != DSU_NONE) runCommand(rfCmd, rfInfo.my[0] ? rfInfo.my : myCall);
}

static void onRfHeader(const uint8_t *data, uint8_t len) {
  if (len < DSTAR_HEADER_LEN) return;
  dstarStats.headersRf++;
  if (!dstarHeaderCrcOk(data)) {
    dstarStats.crcErrors++;
    static unsigned long lastLog = 0;
    if (millis() - lastLog > 10000) { lastLog = millis(); addLogMessage("[D-Star] RF header with a bad CRC ignored"); }
    return;
  }
  if (rfActive) rfEnd("new header");
  if (netActive || playKind != PLAY_NONE) {        // the radio takes over
    netEnd("the radio took over", false);
    playKind = PLAY_NONE;
    mmdvmTxClear();
  }
  rfStart(data);
}

static void onRfData(const uint8_t *data, uint8_t len) {
  if (len < DSTAR_FRAME_LEN) return;
  if (!rfActive) {
    dstarStats.noHeader++;                         // late entry: no header, nothing to address the frames to
    return;
  }
  rfLastMs = millis();
  dmrRfRxActive = true;
  dstarStats.framesRf++;
  if (rfFrames) rfSeq = (rfSeq + 1) % 21;
  if (dstarIsSyncFrame(data)) rfSeq = 0;           // the sync frame starts every superframe
  if (rfText.add(rfSeq, data + DSTAR_AMBE_LEN)) {
    setShownText(rfText.text);
    addLogMessage(String("[D-Star] Text from ") + rfInfo.my + ": \"" + rfText.text + "\"");
  }
  if (rfEcho && echoFrames < ECHO_MAX_FRAMES) {
    if (!echoBuf) echoBuf = (uint8_t *)heap_caps_malloc(ECHO_MAX_FRAMES * DSTAR_FRAME_LEN, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (echoBuf) memcpy(echoBuf + echoFrames++ * DSTAR_FRAME_LEN, data, DSTAR_FRAME_LEN);
  }
  sendRfFrameToNet(data, false);
  voiceTapDstar(data);                             // web player (/player)
  rfFrames++;
  if (rfFrames % 25 == 0) {
    String cmd = urLabel(rfCmd);
    showCall(rfInfo.my, cmd.length() ? String("UR ") + cmd : destForDisplay(), false, false);
  }
}

// ---------------------------------------------------------------------------------------------
// Network side
// ---------------------------------------------------------------------------------------------
static void netEnd(const char *why, bool sendEot) {
  if (!netActive) return;
  netActive = false;
  if (sendEot) enqueueCmd(CMD_DSTAR_EOT, nullptr, 0);
  unsigned long dur = millis() - netStartMs;
  callerEnd(dur);
  addLogMessage(String("[D-Star] Net→RF ended: ") + netMy + " (" + String(netFrames) + " frames, " + why + ")");
  publishMqtt(mqttDstarTaskTopic.c_str(), String("{\"event\":\"ended\",\"src\":\"") + netMy + "\"}");
}

// hdr = 41 bytes (DExtra) or 39 bytes (DCS)
static void netStart(const uint8_t *hdr, uint16_t stream) {
  uint8_t h[DSTAR_HEADER_LEN];
  memcpy(h, hdr, 39);
  DStarHeaderInfo in;
  dstarHeaderAddCrc(h);
  dstarHeaderInfo(h, in);
  char rpt1[9], rpt2[9];
  dstarRepeaterCall(myCall, 'G', rpt1);
  dstarRepeaterCall(myCall, dstarSettings.module, rpt2);
  dstarHeaderBuild(h, rpt2, rpt1, "CQCQCQ", in.my, in.suffix);   // addressed to this hotspot, as a gateway does
  netActive = true;
  netStream = stream;
  netExpect = 0;
  netLastSeq = -1;
  netFrames = 0;
  netStartMs = netLastMs = millis();
  netText.reset();
  strlcpy(netMy, in.my[0] ? in.my : "?", sizeof(netMy));
  strlcpy(netSuffix, in.suffix, sizeof(netSuffix));
  dstarStats.netCalls++;
  enqueueCmd(CMD_DSTAR_HEADER, h, DSTAR_HEADER_LEN);
  ysfNameRequest(netMy);
  callerAdd(netMy, netSuffix, false);
  showCall(netMy, destForDisplay(), true, true);
  addLogMessage(String("[D-Star] Net→RF: ") + netMy + (netSuffix[0] ? String("/") + netSuffix : String("")) +
                " via " + dstarLinkedName() + " (UR \"" + in.ur + "\" RPT1 \"" + in.rpt1 + "\" RPT2 \"" + in.rpt2 + "\")");
  publishMqtt(mqttDstarTaskTopic.c_str(), String("{\"event\":\"net2rf\",\"src\":\"") + netMy + "\",\"reflector\":\"" +
                                            dstarLinkedName() + "\"}");
}

static void netFrame(const DStarNetFrame &f) {
  unsigned long now = millis();
  netLastMs = now;
  dmrLastNetRxMs = now;
  if (f.last) { netEnd("end of transmission", true); return; }
  if ((int)f.seq == netLastSeq) { dstarStats.duplicates++; return; }
  int missing = (f.seq - netExpect + 21) % 21;
  if (netFrames && missing > 0 && missing < 10) {  // lost frames: silence keeps the 21-frame rhythm
    for (int i = 0; i < missing; i++) {
      uint8_t s[DSTAR_FRAME_LEN];
      dstarNullFrame(s, (netExpect + i) % 21);
      enqueueCmd(CMD_DSTAR_DATA, s, DSTAR_FRAME_LEN);
      dstarStats.framesFilled++;
    }
  }
  uint8_t fr[DSTAR_FRAME_LEN];
  memcpy(fr, f.frame, DSTAR_FRAME_LEN);
  if (f.seq == 0) memcpy(fr + DSTAR_AMBE_LEN, DSTAR_SYNC, 3);   // regenerate the sync, as MMDVMHost does
  enqueueCmd(CMD_DSTAR_DATA, fr, DSTAR_FRAME_LEN);
  voiceTapDstar(fr);                               // web player (/player)
  if (netText.add(f.seq, f.frame + DSTAR_AMBE_LEN)) setShownText(netText.text);
  netLastSeq = f.seq;
  netExpect = (f.seq + 1) % 21;
  netFrames++;
  dstarStats.framesNet++;
  if (netFrames % 25 == 0) showCall(netMy, destForDisplay(), true, false);
}

static void onNetPacket(const uint8_t *buf, int len, unsigned long now) {
  DStarNetFrame f;
  bool voice = proto == DSP_DEXTRA ? dextraParse(buf, len, f) : dcsParseVoice(buf, len, f);
  if (!voice) {
    DStarPktType t = proto == DSP_DEXTRA ? dextraPacketType(buf, len) : dcsPacketType(buf, len);
    switch (t) {
      case DPK_ACK:
        if (linkState == DSL_LINKING) {
          linkState = DSL_LINKED;
          lastPollMs = 0;
          addLogMessage("[D-Star] Linked to " + dstarLinkedName() + " (" + dstarProtoName(proto) + ", " + reflHost +
                        ") as " + myCall + " " + dstarSettings.module);
          publishMqtt(mqttDstarTaskTopic.c_str(), "{\"event\":\"linked\",\"reflector\":\"" + dstarLinkedName() + "\"}");
        }
        break;
      case DPK_NAK:
        if (linkState == DSL_LINKING || linkState == DSL_LINKED) {
          addLogMessage("[D-Star] " + dstarLinkedName() + " refused the link (callsign " + myCall + " module " +
                        dstarSettings.module + ")");
          closeUdp();
          linkState = DSL_REFUSED;
        }
        break;
      case DPK_POLL:
        dstarStats.pollsIn++;
        if (proto == DSP_DCS && linkState == DSL_LINKED) sendPoll();   // DCS: answer the reflector's poll
        break;
      case DPK_DISCONNECT:
        if (linkState == DSL_LINKED) {
          addLogMessage("[D-Star] " + dstarLinkedName() + " closed the link - relinking");
          closeUdp();
          linkState = DSL_LOST;
        }
        break;
      default:
        break;
    }
    return;
  }
  if (linkState == DSL_LINKING) linkState = DSL_LINKED;   // traffic means the link is up
  if (rfActive || playKind != PLAY_NONE) return;          // the radio (or a reply) has the channel
  if (netActive && f.streamId != netStream) {
    if (now - netLastMs < 1000) return;                   // another stream while one is going on: ignore
    netEnd("new stream", true);
  }
  if (!netActive) {
    if (!f.header) { dstarStats.noHeader++; return; }     // DExtra voice without a header we saw
    if (f.last) return;                                   // tail of a call we did not hear
    netStart(f.header, f.streamId);
    if (!f.frame) return;                                 // DExtra header packet
  } else if (!f.frame) {
    return;                                               // repeated DExtra header
  }
  netFrame(f);
}

// ---------------------------------------------------------------------------------------------
// Core hooks
// ---------------------------------------------------------------------------------------------
static bool dstarImplemented() { return true; }

static void dstarConfigure(MmdvmConfigInput &in) { in.dstarLevel = dstarSettings.txLevel; }

static void dstarStart() {
  rfActive = netActive = false;
  playKind = PLAY_NONE;
  shownText[0] = 0;
  buildMyCall();
  dstarDirRequest();                               // the reflector list for the knob and the web page
  if (dstarSettings.autoLink) startLink();
  else linkState = DSL_NONE;
  addLogMessage(String("[D-Star] Active as ") + myCall + " " + dstarSettings.module + ". Reflector: " +
                (dstarSettings.reflName[0] ? dstarLinkedName() : String("none")));
}

static void dstarStop() {
  rfEnd("mode change");
  netEnd("mode change", false);
  playKind = PLAY_NONE;
  dropLink(true);
}

static void handleRequests() {
  if (reqUnlink) {
    reqUnlink = false;
    dropLink(true);
    dstarSettings.reflName[0] = 0;
    dstarSettings.host[0] = 0;
    dstarSaveSettings();
  }
  if (reqLink) {
    portENTER_CRITICAL(&reqMux);
    reqLink = false;
    char name[7];
    memcpy(name, reqName, 7);
    char mod = reqModule;
    strlcpy(dstarSettings.host, reqHost, sizeof(dstarSettings.host));
    portEXIT_CRITICAL(&reqMux);
    dropLink(true);
    memcpy(dstarSettings.reflName, name, 7);
    dstarSettings.reflModule = mod;
    dstarSaveSettings();
    addLogMessage(String("[D-Star] Linking to ") + name + " " + mod + (dstarSettings.host[0] ? String(" at ") + dstarSettings.host : String("")));
    startLink();
  }
}

static void linkLoop(unsigned long now) {
  switch (linkState) {
    case DSL_WAIT_NET:
    case DSL_WAIT_LIST:
    case DSL_DNS_FAIL: {
      if (!netUp()) { linkState = DSL_WAIT_NET; break; }
      if (lastTryMs && now - lastTryMs < (linkState == DSL_WAIT_LIST ? 2000UL : 30000UL)) break;
      lastTryMs = now;
      DStarReflector own;                          // own host saved with the reflector: no list needed
      const DStarReflector *r = nullptr;
      if (dstarSettings.host[0]) {
        memcpy(own.name, dstarSettings.reflName, 7);
        own.name[7] = 0;
        strlcpy(own.host, dstarSettings.host, sizeof(own.host));
        own.proto = proto;
        r = &own;
      } else r = dstarDirFind(dstarSettings.reflName);
      if (!r) {
        DStarDirState st = dstarDirState();
        if (st == DSD_READY) { linkState = DSL_NOT_FOUND; addLogMessage(String("[D-Star] ") + dstarSettings.reflName + " is not in the reflector list"); break; }
        dstarDirRequest();
        if (!waitListMs) waitListMs = now;
        if (st == DSD_FAILED && now - waitListMs > 60000) { linkState = DSL_DNS_FAIL; waitListMs = 0; break; }
        linkState = DSL_WAIT_LIST;
        break;
      }
      waitListMs = 0;
      strlcpy(reflHost, r->host, sizeof(reflHost));
      if (r->proto == DSP_DEXTRA && proto == DSP_DCS) {      // XLX only listed as XRF: use DExtra
        proto = DSP_DEXTRA;
        memcpy(protoRefl, r->name, 7);
      }
      if (!reflIp.fromString(reflHost) && !netHostByName(reflHost, reflIp)) {
        if (linkState != DSL_DNS_FAIL) addLogMessage(String("[D-Star] Cannot resolve ") + reflHost);
        linkState = DSL_DNS_FAIL;
        break;
      }
      closeUdp();
      udpOpen = udp.begin(dstarProtoPort(proto)) == 1;   // the reflector answers to the standard port
      if (!udpOpen) udpOpen = udp.begin(0) == 1;
      if (!udpOpen) { linkState = DSL_DNS_FAIL; break; }
      linkState = DSL_LINKING;
      linkStartMs = lastReflRxMs = now;
      addLogMessage(String("[D-Star] Connecting to ") + dstarSettings.reflName + " " + dstarSettings.reflModule +
                    " (" + dstarProtoName(proto) + " " + reflHost + ":" + dstarProtoPort(proto) + ")");
      sendConnect();
      break;
    }
    case DSL_LINKING:
      if (now - lastConnectMs >= 1000) sendConnect();
      if (now - linkStartMs > 15000) {
        addLogMessage(String("[D-Star] No answer from ") + dstarLinkedName() + ", retrying in 30 s");
        closeUdp();
        linkState = DSL_DNS_FAIL;
        lastTryMs = now;
      }
      break;
    case DSL_LINKED:
      if (now - lastPollMs >= 5000) sendPoll();
      if (now - lastReflRxMs > 60000) {
        addLogMessage("[D-Star] " + dstarLinkedName() + " silent for 60 s - reconnecting");
        publishMqtt(mqttDstarTaskTopic.c_str(), "{\"event\":\"connection_lost\"}");
        dstarStats.reconnects++;
        netEnd("reflector lost", true);
        closeUdp();
        linkState = DSL_LOST;
      }
      break;
    case DSL_LOST:
      linkState = DSL_WAIT_NET;
      lastTryMs = 0;
      break;
    default:
      break;                                       // NONE, NOT_FOUND, REFUSED, UNSUPPORTED, NO_CALLSIGN: wait for the user
  }
}

static void dstarLoop(unsigned long now) {
  handleRequests();

  // RF timeouts: no frame for 500 ms = the radio stopped without an EOT
  if (rfActive && now - rfLastMs > 500) rfEnd("no EOT");
  if (!rfActive && dmrRfRxActive && now - rfLastMs > 500) dmrRfRxActive = false;
  // Network watchdog: 1.5 s without a frame ends the call
  if (netActive && now - netLastMs > 1500) netEnd("timeout", true);

  linkLoop(now);
  playbackLoop(now, rfActive || netActive);

  if (!udpOpen) return;
  static const size_t RX_LEN = 600;
  static uint8_t *buf = nullptr;
  if (!buf) buf = psBuf(RX_LEN);
  if (!buf) return;
  for (int guard = 0; guard < 16; guard++) {
    int size = udp.parsePacket();
    if (size <= 0) break;
    int len = udp.read(buf, RX_LEN);
    if (udp.remoteIP() != reflIp) continue;        // only the reflector we linked
    dstarStats.pktIn++;
    lastReflRxMs = now;
    onNetPacket(buf, len, now);
  }
}

static void dstarOnModemFrame(uint8_t cmd, const uint8_t *data, uint8_t len) {
  if (cmd == CMD_DSTAR_HEADER) onRfHeader(data, len);
  else if (cmd == CMD_DSTAR_DATA) onRfData(data, len);
  else if (cmd == CMD_DSTAR_EOT) rfEnd("EOT");
  else if (cmd == CMD_DSTAR_LOST) rfEnd("signal lost");
}

static void dstarStatusHook(String &out) { out += ",\"dstar\":" + dstarStatusJson(); }

static const MmdvmModeOps DSTAR_OPS = {
  MMDVM_MODE_DSTAR,
  0,              // txCmd 0: the command (header / data / EOT) is the first byte of each queued frame
  6,              // status byte with the D-Star space
  4,              // minSpace: a header takes 4 places in the modem buffer
  5,              // prebuffer (100 ms against network jitter)
  DSTAR_FRAME_MS,
  dstarImplemented,
  dstarConfigure,
  dstarStart,
  dstarStop,
  dstarLoop,
  dstarOnModemFrame,
  dstarStatusHook,
};

void dstarRegisterMode() {
  dstarLoadSettings();
  mmdvmRegisterMode(&DSTAR_OPS);
}

static String jsonEsc(const char *s) {
  String o;
  for (; *s; s++) {
    if (*s == '"' || *s == '\\') { o += '\\'; o += *s; }
    else if ((uint8_t)*s >= 0x20) o += *s;
  }
  return o;
}

String dstarStatusJson() {
  char mod[2] = {dstarSettings.module, 0}, rmod[2] = {dstarSettings.reflModule, 0};
  DStarProto p = dstarReflectorProto(dstarSettings.reflName);
  String j = "{\"reflector\":\"" + jsonEsc(dstarSettings.reflName) + "\",\"reflector_module\":\"" + rmod +
             "\",\"protocol\":\"" + (dstarSettings.reflName[0] ? dstarProtoName(linkState == DSL_LINKED ? proto : p) : "") +
             "\",\"host\":\"" + jsonEsc(reflHost) + "\",\"own_host\":\"" + jsonEsc(dstarSettings.host) + "\",\"state\":\"" + dstarLinkStateName(linkState) +
             "\",\"linked\":" + (dstarLinked() ? "true" : "false") + ",\"callsign\":\"" + jsonEsc(myCall) +
             "\",\"module\":\"" + mod + "\",\"rf\":" + (rfActive ? "true" : "false") +
             ",\"net\":" + (netActive ? "true" : "false") + ",\"text\":\"" + jsonEsc(dstarCallText().c_str()) +
             "\",\"pkt_in\":" + String(dstarStats.pktIn) + ",\"pkt_out\":" + String(dstarStats.pktOut) +
             ",\"polls_in\":" + String(dstarStats.pollsIn) + ",\"polls_out\":" + String(dstarStats.pollsOut) +
             ",\"frames_rf\":" + String(dstarStats.framesRf) + ",\"frames_net\":" + String(dstarStats.framesNet) +
             ",\"frames_filled\":" + String(dstarStats.framesFilled) + ",\"duplicates\":" + String(dstarStats.duplicates) +
             ",\"crc_errors\":" + String(dstarStats.crcErrors) + ",\"no_header\":" + String(dstarStats.noHeader) +
             ",\"reconnects\":" + String(dstarStats.reconnects) + ",\"rf_calls\":" + String(dstarStats.rfCalls) +
             ",\"net_calls\":" + String(dstarStats.netCalls) + ",\"commands\":" + String(dstarStats.commands) +
             ",\"callers\":[";
  DStarCaller c[CALLER_SLOTS];
  int n = dstarLastCallers(c, CALLER_SLOTS);
  for (int i = 0; i < n; i++) {
    if (i) j += ',';
    j += "{\"call\":\"" + jsonEsc(c[i].call) + "\",\"suffix\":\"" + jsonEsc(c[i].suffix) + "\",\"text\":\"" +
         jsonEsc(c[i].text) + "\",\"rf\":" + (c[i].rf ? "true" : "false") + ",\"epoch\":" + String(c[i].epoch) +
         ",\"secs\":" + String(c[i].secs) + "}";
  }
  j += "]}";
  return j;
}
