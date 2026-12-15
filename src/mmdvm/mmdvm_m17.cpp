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
 * mmdvm_m17.cpp - M17 mode (see mmdvm_m17.h, MODES.md)
 *
 * Everything here runs in the multi-mode core task (ops hooks), except the request functions and the
 * getters, which other tasks call. The flow follows G4KLX MMDVMHost (M17Control, last version before
 * 9720c7a) and M17Gateway; the code is new.
 *
 * RF -> network: the modem gives the LSF (0x45) and stream frames (0x46), then EOT (0x49) or "lost"
 *   (0x48). A missed LSF is rebuilt from the LICH of six stream frames (late entry). Each frame goes out
 *   as one 54 byte "M17 " packet with a stream id of our own and the radio's frame number; the end is a
 *   packet with bit 15 of the frame number set and Codec 2 silence.
 * Network -> RF: the LSF from the packet's LSD, one stream frame per packet (the LICH counts 0..5 and
 *   the LSF is refreshed from the packets every six frames), EOT on the last frame or after 1.5 s
 *   without packets. The modem takes three commands, so the command is the first byte of each TX
 *   payload (ops.txCmd = 0): [0x45|0x46|0x49, 0x00, 48 bytes].
 *
 * Ported from fernandofatech's (Fernando) Community Edition fork
 * (github.com/fernandofatech/esp32-mmdvm-hotspot-ce, commits 082e0e7..c89eb91): all credit to him.
 */
#include "src/mmdvm/mmdvm_m17.h"
#include "src/system/net_resolve.h"   // netHostByName(): WiFi.hostByName is not task-safe (CE f78a48a)
#include "src/mmdvm/mmdvm_mode.h"

#include "src/mmdvm/mmdvm_dmr.h"
#include "src/mmdvm/m17_codec.h"
#include "src/system/system_logger.h"
#include "src/system/system_activity.h"
#include "src/system/system_m17dir.h"
#include "src/system/system_ysfdir.h"           // radioid.net name lookup by callsign (shared with YSF)
#include "src/system/system_eth.h"
#include <WiFi.h>
#include <WiFiUdp.h>
#include <Preferences.h>
#include <esp_random.h>
#include <time.h>
#include "src/system/voice_tap.h"   // voice frames for the web player

extern String userCallsign;

static const uint8_t CMD_M17_LSF = 0x45;
static const uint8_t CMD_M17_STREAM = 0x46;
static const uint8_t CMD_M17_LOST = 0x48;
static const uint8_t CMD_M17_EOT = 0x49;

M17Settings m17Settings = {"", 'C', "", M17_DEFAULT_PORT, 'H', 0, true};
M17Stats m17Stats;

static char upperLetter(char c, char def) {
  c = (char)toupper((unsigned char)c);
  return (c >= 'A' && c <= 'Z') ? c : def;
}

// ---------------------------------------------------------------------------------------------
// Settings
// ---------------------------------------------------------------------------------------------
static void m17LoadSettings() {
  Preferences p;
  if (!p.begin("m17", true)) return;               // never saved: defaults
  char n[8];
  if (m17NormaliseReflector(p.getString("refl", "").c_str(), n)) strlcpy(m17Settings.reflName, n, sizeof(n));
  m17Settings.reflModule = upperLetter(p.getUChar("rmod", 'C'), 'C');
  strlcpy(m17Settings.host, p.getString("host", "").c_str(), sizeof(m17Settings.host));
  m17Settings.port = p.getUShort("port", M17_DEFAULT_PORT);
  char s = (char)p.getUChar("sfx", 'H');
  m17Settings.suffix = isalnum((unsigned char)s) ? (char)toupper((unsigned char)s) : 'H';
  m17Settings.txLevel = p.getUChar("txl", 0);
  m17Settings.autoLink = p.getBool("autolink", true);
  p.end();
}

void m17SaveSettings() {
  Preferences p;
  if (!p.begin("m17", false)) return;
  p.putString("refl", m17Settings.reflName);
  p.putUChar("rmod", (uint8_t)m17Settings.reflModule);
  p.putString("host", m17Settings.host);
  p.putUShort("port", m17Settings.port);
  p.putUChar("sfx", (uint8_t)m17Settings.suffix);
  p.putUChar("txl", m17Settings.txLevel);
  p.putBool("autolink", m17Settings.autoLink);
  p.end();
}

// ---------------------------------------------------------------------------------------------
// Requests from other tasks
// ---------------------------------------------------------------------------------------------
static portMUX_TYPE reqMux = portMUX_INITIALIZER_UNLOCKED;
static volatile bool reqLink = false, reqUnlink = false, reqParrot = false;
static char reqName[8], reqHost[40];
static char reqModule = 0;
static uint16_t reqPort = 0;

bool m17RequestLink(const char *name, char module, const char *host, uint16_t port) {
  char n[8];
  if (!m17NormaliseReflector(name, n)) return false;
  module = upperLetter(module, 0);
  if (!module) return false;
  portENTER_CRITICAL(&reqMux);
  memcpy(reqName, n, 8);
  strlcpy(reqHost, host ? host : "", sizeof(reqHost));
  reqPort = port ? port : M17_DEFAULT_PORT;
  reqModule = module;
  reqUnlink = false;
  reqLink = true;
  portEXIT_CRITICAL(&reqMux);
  return true;
}

void m17RequestUnlink() { reqLink = false; reqUnlink = true; }

// ---------------------------------------------------------------------------------------------
// Link state
// ---------------------------------------------------------------------------------------------
static WiFiUDP udp;
static volatile M17LinkState linkState = M7L_NONE;
static char reflHost[40];
static uint16_t reflPort = M17_DEFAULT_PORT;
static IPAddress reflIp;
static bool udpOpen = false;
static unsigned long lastReflRxMs = 0, linkStartMs = 0, lastTryMs = 0, lastConnectMs = 0, waitListMs = 0;
static char myName[10];                            // "PU2TQF  H" on the reflector
static char myCall[10];                            // "PU2TQF": source of the parrot test
static uint8_t myEnc[6];

M17LinkState m17LinkState() { return linkState; }
bool m17Linked() { return linkState == M7L_LINKED; }

String m17LinkedName() {
  if (!m17Settings.reflName[0]) return "";
  return String(m17Settings.reflName) + " " + m17Settings.reflModule;
}

bool m17RequestParrot() {
  if (!m17Linked()) return false;
  reqParrot = true;
  return true;
}

#ifndef TFT_N
#define TFT_N(s) s                                 // marks the texts for the screen translations
#endif
const char *m17LinkStateName(M17LinkState s) {     // the same texts as D-Star (already translated)
  switch (s) {
    case M7L_NONE:        return TFT_N("no reflector");
    case M7L_WAIT_NET:    return TFT_N("waiting for network");
    case M7L_WAIT_LIST:   return TFT_N("loading the list");
    case M7L_NOT_FOUND:   return TFT_N("not in the list");
    case M7L_NO_ANSWER:   return TFT_N("no answer");
    case M7L_LINKING:     return TFT_N("linking");
    case M7L_LINKED:      return TFT_N("linked");
    case M7L_LOST:        return TFT_N("reflector lost");
    case M7L_REFUSED:     return TFT_N("link refused");
    case M7L_NO_CALLSIGN: return TFT_N("no callsign set");
  }
  return "?";
}

static bool netUp() { return WiFi.status() == WL_CONNECTED || ethConnected; }

static bool buildMyName() {
  String c = userCallsign;
  c.trim();
  bool ok = m17ClientCallsign(c.c_str(), m17Settings.suffix, myName) && m17EncodeCallsign(myName, myEnc);
  strlcpy(myCall, ok ? myName : "", sizeof(myCall));
  char *sp = strchr(myCall, ' ');
  if (sp) *sp = 0;
  return ok;
}

static void sendPacket(const uint8_t *data, int len) {
  if (!udpOpen) return;
  udp.beginPacket(reflIp, reflPort);
  udp.write(data, len);
  if (udp.endPacket()) m17Stats.pktOut++;
}

static void sendConnect() {
  uint8_t p[M17_CONN_LEN];
  m17BuildConn(p, myEnc, m17Settings.reflModule);
  sendPacket(p, sizeof(p));
  lastConnectMs = millis();
}

static void closeUdp() {
  if (udpOpen) udp.stop();
  udpOpen = false;
}

static void dropLink(bool unlink) {
  if (unlink && (linkState == M7L_LINKED || linkState == M7L_LINKING)) {
    uint8_t p[M17_DISC_LEN];
    m17BuildDisc(p, myEnc);
    sendPacket(p, sizeof(p));
    sendPacket(p, sizeof(p));
    addLogMessage("[M17] Unlinked from " + m17LinkedName());
  }
  closeUdp();
  linkState = M7L_NONE;
}

static void startLink() {
  closeUdp();
  lastTryMs = 0;
  waitListMs = 0;
  if (!m17Settings.reflName[0]) linkState = M7L_NONE;
  else if (!buildMyName()) linkState = M7L_NO_CALLSIGN;
  else linkState = M7L_WAIT_NET;
}

// ---------------------------------------------------------------------------------------------
// Calls (display, last callers)
// ---------------------------------------------------------------------------------------------
static const int CALLER_SLOTS = 8;
static M17Caller callers[CALLER_SLOTS];
static int callerHead = 0, callerCount = 0;
static portMUX_TYPE callerMux = portMUX_INITIALIZER_UNLOCKED;

static void callerAdd(const char *call, const char *dst, bool rf) {
  portENTER_CRITICAL(&callerMux);
  M17Caller &c = callers[callerHead];
  strlcpy(c.call, call, sizeof(c.call));
  strlcpy(c.dst, dst, sizeof(c.dst));
  c.rf = rf;
  c.epoch = (uint32_t)time(nullptr);
  c.secs = 0;
  callerHead = (callerHead + 1) % CALLER_SLOTS;
  if (callerCount < CALLER_SLOTS) callerCount++;
  portEXIT_CRITICAL(&callerMux);
}

static void callerEnd(unsigned long ms) {
  portENTER_CRITICAL(&callerMux);
  if (callerCount) callers[(callerHead - 1 + CALLER_SLOTS) % CALLER_SLOTS].secs = (uint16_t)min<unsigned long>(ms / 1000, 65535);
  portEXIT_CRITICAL(&callerMux);
}

int m17LastCallers(M17Caller *out, int max) {
  portENTER_CRITICAL(&callerMux);
  int n = min(max, callerCount);
  for (int i = 0; i < n; i++) out[i] = callers[(callerHead - 1 - i + 2 * CALLER_SLOTS) % CALLER_SLOTS];
  portEXIT_CRITICAL(&callerMux);
  return n;
}

// Show the call on the TFT / web / OLED (refreshes the display timeout; the name comes when known)
static void showCall(const char *src, const String &dest, bool fromNet, bool fresh) {
  if (fresh) setModeCallRoute(MMDVM_MODE_M17, dest, fromNet);
  String name, city, country;
  ysfNameLookup(src, name, city, country);
  setDmrTxUserInfo(src, src, name, city, "", country);
}

static String destForDisplay() { return m17Linked() ? m17LinkedName() : String("not linked"); }

static void enqueueFrame(uint8_t cmd, const uint8_t frame[M17_FRAME_LEN]) {
  uint8_t p[2 + M17_FRAME_LEN];
  p[0] = cmd;
  p[1] = 0x00;                                     // the modem skips this byte (the "tag" of MMDVMHost)
  memcpy(p + 2, frame, M17_FRAME_LEN);
  mmdvmTxEnqueue(p, sizeof(p));
}

static void enqueueEot() {
  uint8_t f[M17_FRAME_LEN];
  m17EotFrame(f);
  enqueueFrame(CMD_M17_EOT, f);
}

// ---------------------------------------------------------------------------------------------
// RF side
// ---------------------------------------------------------------------------------------------
enum RfCmd : uint8_t { RFC_NONE, RFC_LINK, RFC_UNLINK };
static bool rfActive = false;
bool m17RfActive() { return rfActive; }          // read-only, for the POCSAG wait (like ysfRfActive)
static uint8_t rfLsd[M17_LSD_LEN];                // as sent to the reflector
static char rfSrc[11], rfDst[11];
static uint16_t rfStream = 0, rfLastFn = 0;
static uint32_t rfFrames = 0, rfErrors = 0;
static unsigned long rfLastMs = 0, rfStartMs = 0;
static bool rfForward = false;
static RfCmd rfCmd = RFC_NONE;
static char rfCmdName[8];
static char rfCmdModule = 0;
static M17LichCollector lich;
static bool lichCollecting = false;

// Network side
static bool netActive = false;
static uint16_t netStream = 0;
static uint8_t netLsf[M17_LSF_LEN];
static uint8_t netLich = 0;
static char netSrc[11];
static unsigned long netLastMs = 0, netStartMs = 0;
static uint32_t netFrames = 0;

// Parrot test (from the console / web): silence to #PARROT, the reflector plays it back
static int parrotLeft = 0;
static uint16_t parrotStream = 0, parrotFn = 0;
static unsigned long parrotNextMs = 0, parrotSentMs = 0;
static uint8_t parrotLsd[M17_LSD_LEN];
static bool parrotWaiting = false;
static bool netIsParrot = false;                   // the stream on the air is the parrot's answer

static void netEnd(const char *why, bool sendEot);

static RfTot rfTot;                                // TX time limit (rf_tot.h)

static void sendRfToNet(uint16_t fn, const uint8_t payload[M17_PAYLOAD_LEN]) {
  if (!rfForward || linkState != M7L_LINKED || !rfTotPass(rfTot, "M17")) return;
  uint8_t p[M17_NET_LEN];
  m17BuildStream(p, rfStream, rfLsd, fn, payload);
  sendPacket(p, sizeof(p));
  dmrLastNetTxMs = millis();
}

static void rfStart(const uint8_t lsf[M17_LSF_LEN], bool late) {
  m17DecodeCallsign(lsf + 6, rfSrc);
  m17DecodeCallsign(lsf, rfDst);
  if (!rfSrc[0]) strcpy(rfSrc, "?");
  rfActive = true;
  rfFrames = rfErrors = 0;
  rfLastFn = 0;
  rfStartMs = rfLastMs = millis();
  rfTotStart(rfTot, rfStartMs);
  rfStream = (uint16_t)(esp_random() | 1);
  lichCollecting = false;
  m17Stats.rfCalls++;
  if (late) m17Stats.lateEntry++;
  dmrRfRxActive = true;
  memcpy(rfLsd, lsf, M17_LSD_LEN);
  rfCmd = RFC_NONE;
  // DST commands, as M17Gateway takes them: "M17-XOR C" links another reflector / module, "UNLINK"
  String dst = rfDst;
  String shown = destForDisplay();
  if (dst == "UNLINK") {
    rfCmd = RFC_UNLINK;
  } else if (dst.length() == 9 && dst.startsWith("M17-") && dst[7] == ' ' && dst[8] >= 'A' && dst[8] <= 'Z' &&
             !(dst.substring(0, 7) == m17Settings.reflName && dst[8] == m17Settings.reflModule)) {
    rfCmd = RFC_LINK;
    strlcpy(rfCmdName, dst.substring(0, 7).c_str(), sizeof(rfCmdName));
    rfCmdModule = dst[8];
  } else if (dst == "ECHO" || dst.indexOf("PARROT") >= 0) {
    m17EncodeCallsign("#PARROT", rfLsd);           // the reflector's parrot plays it back
    shown = "#PARROT";
  } else if (m17Settings.reflName[0]) {
    m17EncodeCallsign(m17LinkedName().c_str(), rfLsd);   // the reflector module, as M17Gateway does
  }
  rfForward = rfCmd == RFC_NONE && linkState == M7L_LINKED && m17TypeIsStream(m17LsfType(lsf));
  if (rfCmd != RFC_NONE) {
    m17Stats.commands++;
    shown = dst;
  }
  ysfNameRequest(rfSrc);
  callerAdd(rfSrc, rfDst, true);
  showCall(rfSrc, shown, false, true);
  addLogMessage(String("[M17] RF") + (late ? " (late entry)" : "") + ": " + rfSrc + " → " + rfDst +
                (rfCmd != RFC_NONE ? String(" (command)") : rfForward ? String(" via ") + m17LinkedName()
                                                                      : String(" (not linked) - not sent")));
}

static void rfEnd(const char *why) {
  if (!rfActive) return;
  rfActive = false;
  dmrRfRxActive = false;
  if (rfForward) {
    uint8_t silence[M17_PAYLOAD_LEN];
    memcpy(silence, M17_SILENCE_3200, 8);
    memcpy(silence + 8, M17_SILENCE_3200, 8);
    sendRfToNet((uint16_t)(((rfLastFn + 1) & 0x7FFF) | M17_FN_LAST), silence);
  }
  unsigned long dur = millis() - rfStartMs;
  callerEnd(dur);
  addLogMessage(String("[M17] RF ended: ") + rfSrc + " (" + String(rfFrames) + " frames, " + String(dur / 100 / 10.0f, 1) +
                " s, BER " + String(rfFrames ? rfErrors * 100.0f / (rfFrames * 272.0f) : 0.0f, 1) + "%, " + why + ")");
  if (rfCmd == RFC_UNLINK) {
    dropLink(true);
    m17Settings.reflName[0] = 0;
    m17SaveSettings();
  } else if (rfCmd == RFC_LINK) {
    addLogMessage(String("[M17] Linking to ") + rfCmdName + " " + rfCmdModule + " (DST from the radio)");
    m17RequestLink(rfCmdName, rfCmdModule);
  }
  rfCmd = RFC_NONE;
}

static void takeChannelFromNet() {
  if (netActive || parrotLeft) {                   // the radio takes over
    netEnd("the radio took over", false);
    parrotLeft = 0;
    mmdvmTxClear();
  }
}

static void onRfLsf(const uint8_t *data, uint8_t len) {
  if (len < M17_FRAME_LEN) return;
  m17Stats.lsfRf++;
  uint8_t lsf[M17_LSF_LEN];
  int errs = m17DecodeLsfFrame(data, lsf);
  if (errs < 0) {                                  // the stream frames' LICH will bring it
    m17Stats.lsfBad++;
    lich.reset();
    lichCollecting = true;
    return;
  }
  if (!m17TypeIsStream(m17LsfType(lsf))) return;   // packet mode (SMS ...): not carried
  if (rfActive) rfEnd("new LSF");
  takeChannelFromNet();
  rfStart(lsf, false);
  rfErrors = errs;
}

static void onRfStream(const uint8_t *data, uint8_t len) {
  if (len < M17_FRAME_LEN) return;
  M17StreamFrame f;
  m17DecodeStreamFrame(data, f);
  if (!rfActive) {
    if (!f.lichOk) return;
    if (!lichCollecting) { lich.reset(); lichCollecting = true; }
    if (!lich.add(f.lich) || !m17TypeIsStream(m17LsfType(lich.lsf))) return;
    takeChannelFromNet();
    rfStart(lich.lsf, true);
  }
  rfLastMs = millis();
  dmrRfRxActive = true;
  m17Stats.framesRf++;
  m17Stats.bitErrors += f.errors;
  rfErrors += f.errors;
  rfLastFn = f.fn & 0x7FFF;
  sendRfToNet(rfLastFn, f.payload);                // the end bit goes on the closing packet only
  voiceTapM17(rfLsd, f.payload);                   // web player (/player)
  rfFrames++;
  if (rfFrames % 25 == 0) showCall(rfSrc, destForDisplay(), false, false);
}

// ---------------------------------------------------------------------------------------------
// Network side
// ---------------------------------------------------------------------------------------------
static void netEnd(const char *why, bool sendEot) {
  if (!netActive) return;
  netActive = false;
  if (sendEot) enqueueEot();
  unsigned long dur = millis() - netStartMs;
  callerEnd(dur);
  addLogMessage(String("[M17] Net→RF ended: ") + netSrc + " (" + String(netFrames) + " frames, " + why + ")");
  if (netIsParrot)
    addLogMessage(String("[M17] Parrot test: ") + m17Stats.parrotSent + " frames sent, " + m17Stats.parrotBack + " came back");
  netIsParrot = false;
}

static void netStart(const M17NetStream &s) {
  memcpy(netLsf, s.lsd, M17_LSD_LEN);              // the LSD as the reflector sent it
  m17LsfAddCrc(netLsf);
  char dst[11];
  m17DecodeCallsign(s.lsd + 6, netSrc);
  m17DecodeCallsign(s.lsd, dst);
  if (!netSrc[0]) strcpy(netSrc, "?");
  netActive = true;
  netStream = s.streamId;
  netLich = 0;
  netFrames = 0;
  netStartMs = netLastMs = millis();
  m17Stats.netCalls++;
  netIsParrot = parrotWaiting && millis() - parrotSentMs < 20000;
  parrotWaiting = false;
  uint8_t f[M17_FRAME_LEN];
  m17EncodeLsfFrame(netLsf, f);
  enqueueFrame(CMD_M17_LSF, f);
  ysfNameRequest(netSrc);
  callerAdd(netSrc, dst, false);
  showCall(netSrc, destForDisplay(), true, true);
  addLogMessage(String("[M17] Net→RF: ") + netSrc + " → " + dst + " via " + m17LinkedName());
}

static void netFrame(const M17NetStream &s) {
  unsigned long now = millis();
  netLastMs = now;
  dmrLastNetRxMs = now;
  if (netLich == 0) {                              // the META field may change between superframes
    memcpy(netLsf, s.lsd, M17_LSD_LEN);
    m17LsfAddCrc(netLsf);
  }
  uint8_t f[M17_FRAME_LEN];
  m17EncodeStreamFrame(netLsf, netLich, s.fn, s.payload, f);
  enqueueFrame(CMD_M17_STREAM, f);
  voiceTapM17(netLsf, s.payload);                  // web player (/player)
  netLich = (uint8_t)((netLich + 1) % 6);
  netFrames++;
  m17Stats.framesNet++;
  if (netIsParrot) m17Stats.parrotBack++;
  if (netFrames % 25 == 0) showCall(netSrc, destForDisplay(), true, false);
  if (s.fn & M17_FN_LAST) netEnd("end of transmission", true);
}

static void onNetPacket(const uint8_t *buf, int len, unsigned long now) {
  M17NetStream s;
  if (m17ParseStream(buf, len, s)) {
    if (!s.crcOk) m17Stats.crcErrors++;           // counted, still played (old clients send no CRC)
    if (linkState == M7L_LINKING) linkState = M7L_LINKED;
    if (rfActive || parrotLeft) return;            // the radio (or our own test) has the channel
    if (netActive && s.streamId != netStream) {
      if (now - netLastMs < 1000) return;          // another stream while one is going on: ignore
      netEnd("new stream", true);
    }
    if (!netActive) {
      if (s.fn & M17_FN_LAST) return;              // tail of a stream we did not hear
      if (!m17TypeIsStream(m17LsfType(s.lsd))) return;
      netStart(s);
    }
    netFrame(s);
    return;
  }
  switch (m17PacketType(buf, len)) {
    case M17K_ACKN:
      if (linkState == M7L_LINKING) {
        linkState = M7L_LINKED;
        addLogMessage("[M17] Linked to " + m17LinkedName() + " (" + reflHost + ":" + reflPort + ") as " + myName);
      }
      break;
    case M17K_NACK:
      if (linkState == M7L_LINKING || linkState == M7L_LINKED) {
        addLogMessage("[M17] " + m17LinkedName() + " refused the link (" + myName + ": callsign not accepted or no such module)");
        closeUdp();
        linkState = M7L_REFUSED;
      }
      break;
    case M17K_PING:
      m17Stats.pings++;
      if (linkState == M7L_LINKED) {
        uint8_t p[M17_PONG_LEN];
        m17BuildPong(p, myEnc);
        sendPacket(p, sizeof(p));
      }
      break;
    case M17K_DISC:
      if (linkState == M7L_LINKED) {
        addLogMessage("[M17] " + m17LinkedName() + " closed the link - relinking in 30 s");
        netEnd("reflector closed the link", true);
        closeUdp();
        linkState = M7L_NO_ANSWER;               // retried after 30 s
        lastTryMs = now;
      }
      break;
    default:
      break;
  }
}

// ---------------------------------------------------------------------------------------------
// Parrot test
// ---------------------------------------------------------------------------------------------
static const int PARROT_FRAMES = 75;               // 3 s

static void parrotStart() {
  if (!m17Linked() || rfActive || netActive || parrotLeft) {
    addLogMessage("[M17] Parrot test: not now (not linked or a call is on)");
    return;
  }
  uint8_t dst[6], src[6];
  m17EncodeCallsign("#PARROT", dst);
  if (!m17EncodeCallsign(myCall, src)) return;
  uint8_t lsf[M17_LSF_LEN];
  m17LsfBuild(lsf, dst, src, M17_TYPE_VOICE, nullptr);
  memcpy(parrotLsd, lsf, M17_LSD_LEN);
  parrotStream = (uint16_t)(esp_random() | 1);
  parrotFn = 0;
  parrotLeft = PARROT_FRAMES;
  parrotNextMs = millis();
  m17Stats.parrotSent = m17Stats.parrotBack = 0;
  addLogMessage(String("[M17] Parrot test: 3 s of silence from ") + myCall + " to #PARROT on " + m17LinkedName());
}

static void parrotLoop(unsigned long now) {
  if (!parrotLeft || (long)(now - parrotNextMs) < 0) return;
  uint8_t pay[M17_PAYLOAD_LEN], p[M17_NET_LEN];
  memcpy(pay, M17_SILENCE_3200, 8);
  memcpy(pay + 8, M17_SILENCE_3200, 8);
  parrotLeft--;
  uint16_t fn = parrotFn++;
  if (!parrotLeft) fn |= M17_FN_LAST;
  m17BuildStream(p, parrotStream, parrotLsd, fn, pay);
  sendPacket(p, sizeof(p));
  m17Stats.parrotSent++;
  parrotNextMs += M17_FRAME_MS;
  if (!parrotLeft) {
    parrotWaiting = true;
    parrotSentMs = now;
  }
}

// ---------------------------------------------------------------------------------------------
// Core hooks
// ---------------------------------------------------------------------------------------------
static bool m17Implemented() { return true; }

static void m17Configure(MmdvmConfigInput &in) { in.m17Level = m17Settings.txLevel; }

static void m17Start() {
  rfActive = netActive = false;
  parrotLeft = 0;
  lichCollecting = false;
  m17DirRequest();                                 // the reflector list for the knob and the web page
  if (m17Settings.autoLink) startLink();
  else { buildMyName(); linkState = M7L_NONE; }
  addLogMessage(String("[M17] Active as ") + myName + ". Reflector: " +
                (m17Settings.reflName[0] ? m17LinkedName() : String("none")));
}

static void m17Stop() {
  rfEnd("mode change");
  netEnd("mode change", false);
  parrotLeft = 0;
  dropLink(true);
}

static void handleRequests() {
  if (reqUnlink) {
    reqUnlink = false;
    dropLink(true);
    m17Settings.reflName[0] = 0;
    m17SaveSettings();
  }
  if (reqLink) {
    portENTER_CRITICAL(&reqMux);
    reqLink = false;
    char name[8], host[40];
    memcpy(name, reqName, 8);
    memcpy(host, reqHost, sizeof(host));
    char mod = reqModule;
    uint16_t port = reqPort;
    portEXIT_CRITICAL(&reqMux);
    dropLink(true);
    memcpy(m17Settings.reflName, name, 8);
    m17Settings.reflModule = mod;
    strlcpy(m17Settings.host, host, sizeof(m17Settings.host));
    m17Settings.port = port;
    m17SaveSettings();
    addLogMessage(String("[M17] Linking to ") + name + " " + mod + (host[0] ? String(" (") + host + ":" + port + ")" : String("")));
    startLink();
  }
  if (reqParrot) {
    reqParrot = false;
    parrotStart();
  }
}

static void linkLoop(unsigned long now) {
  switch (linkState) {
    case M7L_WAIT_NET:
    case M7L_WAIT_LIST:
    case M7L_NO_ANSWER: {
      if (!netUp()) { linkState = M7L_WAIT_NET; break; }
      if (lastTryMs && now - lastTryMs < (linkState == M7L_WAIT_LIST ? 2000UL : 30000UL)) break;
      lastTryMs = now;
      if (m17Settings.host[0]) {                  // typed by hand
        strlcpy(reflHost, m17Settings.host, sizeof(reflHost));
        reflPort = m17Settings.port ? m17Settings.port : M17_DEFAULT_PORT;
      } else {
        const M17Reflector *r = m17DirFind(m17Settings.reflName);
        if (!r) {
          M17DirState st = m17DirState();
          if (st == M7D_READY) { linkState = M7L_NOT_FOUND; addLogMessage(String("[M17] ") + m17Settings.reflName + " is not in the reflector list"); break; }
          m17DirRequest();
          if (!waitListMs) waitListMs = now;
          if (st == M7D_FAILED && now - waitListMs > 60000) { linkState = M7L_NO_ANSWER; waitListMs = 0; break; }
          linkState = M7L_WAIT_LIST;
          break;
        }
        strlcpy(reflHost, r->host, sizeof(reflHost));
        reflPort = r->port;
      }
      waitListMs = 0;
      if (!reflIp.fromString(reflHost) && !netHostByName(reflHost, reflIp)) {
        if (linkState != M7L_NO_ANSWER) addLogMessage(String("[M17] Cannot resolve ") + reflHost);
        linkState = M7L_NO_ANSWER;
        break;
      }
      closeUdp();
      udpOpen = udp.begin(17010) == 1;             // M17Gateway's local port
      if (!udpOpen) udpOpen = udp.begin(0) == 1;
      if (!udpOpen) { linkState = M7L_NO_ANSWER; break; }
      linkState = M7L_LINKING;
      linkStartMs = lastReflRxMs = now;
      addLogMessage(String("[M17] Connecting to ") + m17LinkedName() + " (" + reflHost + ":" + reflPort + ") as " + myName);
      sendConnect();
      break;
    }
    case M7L_LINKING:
      if (now - lastConnectMs >= 1000) sendConnect();
      if (now - linkStartMs > 15000) {
        addLogMessage(String("[M17] No answer from ") + m17LinkedName() + ", retrying in 30 s");
        closeUdp();
        linkState = M7L_NO_ANSWER;
        lastTryMs = now;
      }
      break;
    case M7L_LINKED:
      if (now - lastReflRxMs > 30000) {            // the reflector pings every 3 s
        addLogMessage("[M17] " + m17LinkedName() + " silent for 30 s - reconnecting");
        m17Stats.reconnects++;
        netEnd("reflector lost", true);
        closeUdp();
        linkState = M7L_LOST;
      }
      break;
    case M7L_LOST:
      linkState = M7L_WAIT_NET;
      lastTryMs = 0;
      break;
    default:
      break;                                       // NONE, NOT_FOUND, REFUSED, NO_CALLSIGN: wait for the user
  }
}

static void m17Loop(unsigned long now) {
  handleRequests();
  // RF: no frame for 500 ms = the radio stopped without an EOT
  if (rfActive && now - rfLastMs > 500) rfEnd("no EOT");
  if (!rfActive && dmrRfRxActive && now - rfLastMs > 500) dmrRfRxActive = false;
  // Network watchdog: 1.5 s without a packet ends the call
  if (netActive && now - netLastMs > 1500) netEnd("timeout", true);
  linkLoop(now);
  parrotLoop(now);
  if (!udpOpen) return;
  for (int guard = 0; guard < 16; guard++) {
    int size = udp.parsePacket();
    if (size <= 0) break;
    static uint8_t buf[128];
    int len = udp.read(buf, sizeof(buf));
    if (udp.remoteIP() != reflIp) continue;        // only the reflector we linked
    m17Stats.pktIn++;
    lastReflRxMs = now;
    onNetPacket(buf, len, now);
  }
}

static void m17OnModemFrame(uint8_t cmd, const uint8_t *data, uint8_t len) {
  if (cmd == CMD_M17_LSF) onRfLsf(data, len);
  else if (cmd == CMD_M17_STREAM) onRfStream(data, len);
  else if (cmd == CMD_M17_EOT) { rfEnd("EOT"); lichCollecting = false; }
  else if (cmd == CMD_M17_LOST) { rfEnd("signal lost"); lichCollecting = false; }
}

static void m17StatusHook(String &out) { out += ",\"m17\":" + m17StatusJson(); }

static const MmdvmModeOps M17_OPS = {
  MMDVM_MODE_M17,
  0,              // txCmd 0: the command (LSF / stream / EOT) is the first byte of each queued frame
  13,             // status byte with the M17 space (MMDVM_HS: after POCSAG's 12)
  2,              // minSpace
  5,              // prebuffer (200 ms against network jitter)
  M17_FRAME_MS,
  m17Implemented,
  m17Configure,
  m17Start,
  m17Stop,
  m17Loop,
  m17OnModemFrame,
  m17StatusHook,
};

void m17RegisterMode() {
  m17LoadSettings();
  mmdvmRegisterMode(&M17_OPS);
}

static String jsonEsc(const char *s) {
  String o;
  for (; *s; s++) {
    if (*s == '"' || *s == '\\') { o += '\\'; o += *s; }
    else if ((uint8_t)*s >= 0x20) o += *s;
  }
  return o;
}

String m17StatusJson() {
  char rmod[2] = {m17Settings.reflModule, 0}, sfx[2] = {m17Settings.suffix, 0};
  String j = "{\"reflector\":\"" + jsonEsc(m17Settings.reflName) + "\",\"reflector_module\":\"" + rmod +
             "\",\"host\":\"" + jsonEsc(m17Settings.host[0] ? m17Settings.host : reflHost) + "\",\"port\":" +
             String(m17Settings.host[0] ? m17Settings.port : reflPort) + ",\"manual\":" + (m17Settings.host[0] ? "true" : "false") +
             ",\"state\":\"" + m17LinkStateName(linkState) + "\",\"linked\":" + (m17Linked() ? "true" : "false") +
             ",\"name\":\"" + jsonEsc(myName) + "\",\"suffix\":\"" + sfx + "\",\"rf\":" + (rfActive ? "true" : "false") +
             ",\"net\":" + (netActive ? "true" : "false") + ",\"parrot\":" + (parrotLeft || parrotWaiting ? "true" : "false") +
             ",\"pkt_in\":" + String(m17Stats.pktIn) + ",\"pkt_out\":" + String(m17Stats.pktOut) +
             ",\"pings\":" + String(m17Stats.pings) + ",\"lsf_rf\":" + String(m17Stats.lsfRf) +
             ",\"lsf_bad\":" + String(m17Stats.lsfBad) + ",\"late_entry\":" + String(m17Stats.lateEntry) +
             ",\"frames_rf\":" + String(m17Stats.framesRf) + ",\"frames_net\":" + String(m17Stats.framesNet) +
             ",\"bit_errors\":" + String(m17Stats.bitErrors) + ",\"crc_errors\":" + String(m17Stats.crcErrors) +
             ",\"reconnects\":" + String(m17Stats.reconnects) + ",\"rf_calls\":" + String(m17Stats.rfCalls) +
             ",\"net_calls\":" + String(m17Stats.netCalls) + ",\"commands\":" + String(m17Stats.commands) +
             ",\"parrot_sent\":" + String(m17Stats.parrotSent) + ",\"parrot_back\":" + String(m17Stats.parrotBack) +
             ",\"callers\":[";
  M17Caller c[CALLER_SLOTS];
  int n = m17LastCallers(c, CALLER_SLOTS);
  for (int i = 0; i < n; i++) {
    if (i) j += ',';
    j += "{\"call\":\"" + jsonEsc(c[i].call) + "\",\"dst\":\"" + jsonEsc(c[i].dst) + "\",\"rf\":" +
         (c[i].rf ? "true" : "false") + ",\"epoch\":" + String(c[i].epoch) + ",\"secs\":" + String(c[i].secs) + "}";
  }
  j += "]}";
  return j;
}
