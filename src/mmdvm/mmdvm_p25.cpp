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
 * mmdvm_p25.cpp - P25 mode: radio <-> P25 reflector (see mmdvm_p25.h, MODES.md)
 * Ported from fernandofatech's Community Edition fork (9a98529), all credit to him.
 *
 * Everything here runs in the multi-mode core task (ops hooks), except the getters.
 *
 * RF -> network: the NID (NAC + DUID) of every frame is decoded; frames with another NAC are dropped
 *   and counted. LDU1 gives source and talkgroup (link control); each LDU goes out as nine records,
 *   the talkgroup set to the linked reflector (as P25Gateway does). TDU / signal lost = 0x80 record.
 * Network -> RF: records go through P25NetAssembler (header, LDU1, LDU2, terminator, missing voice
 *   repeated) and are queued for the modem; the core paces them.
 */
#include "src/mmdvm/mmdvm_p25.h"
#include "src/system/voice_tap.h"   // voice frames for the web player
#include "src/mmdvm/mmdvm_mode.h"
#include "src/mmdvm/mmdvm_dmr.h"
#include "src/mmdvm/p25_codec.h"
#include "src/system/system_logger.h"
#include "src/system/system_activity.h"
#include "src/system/system_p25nxdndir.h"

extern String mqttP25TaskTopic;

static const uint8_t CMD_P25_HDR = 0x30;
static const uint8_t CMD_P25_LDU = 0x31;
static const uint8_t CMD_P25_LOST = 0x32;

TaskHandle_t p25TaskHandle = NULL;
void initP25Task() {}

static int buildPoll(uint8_t *out, const char *call, uint16_t) { p25BuildPoll(out, call); return P25_POLL_LEN; }
static int buildUnlink(uint8_t *out, const char *call, uint16_t) { p25BuildUnlink(out, call); return P25_POLL_LEN; }
static bool isPollReply(const uint8_t *pkt, int len) { return len >= 1 && len <= P25_POLL_LEN && pkt[0] == 0xF0; }
static void onNetData(const uint8_t *pkt, int len);
static void onLinkLost();

static const TgLinkConfig P25_CFG = {"P25", "p25", P25_DEFAULT_NAC, 41000, buildPoll, buildUnlink, isPollReply,
                                     onNetData, onLinkLost};
TgReflLink p25Link(P25_CFG);

static uint16_t rxNac() { return p25Link.s.code & 0xFFF; }
static uint16_t txNac() { uint16_t n = rxNac(); return n == P25_NAC_ANY ? P25_DEFAULT_NAC : n; }

static P25RadioOut radioOut = nullptr;             // C4FM > P25: the bridge instead of the modem
void p25SetRadioOut(P25RadioOut out) { radioOut = out; }

// ---------------------------------------------------------------------------------------------
// Names and the call display
// ---------------------------------------------------------------------------------------------
static void splitUserInfo(const String &info, String *f) {   // "CALL|name|city|state|country"
  int start = 0;
  for (int i = 0; i < 5; i++) {
    int bar = info.indexOf('|', start);
    if (bar < 0) { f[i] = info.substring(start); for (int k = i + 1; k < 5; k++) f[k] = ""; return; }
    f[i] = info.substring(start, bar);
    start = bar + 1;
  }
}

String p25CallName(uint32_t id) {
  String info = getCachedDmrUserInfo(id);
  if (!info.length()) return "";
  String f[5];
  splitUserInfo(info, f);
  return f[0];
}

static void showCall(uint32_t src, uint32_t dst, bool fromNet, bool fresh) {
  if (fresh) setModeCallRoute(radioOut ? mmdvmActiveMode : MMDVM_MODE_P25, String("TG ") + String(dst), fromNet);
  String info = getCachedDmrUserInfo(src);
  if (info.length()) {
    String f[5];
    splitUserInfo(info, f);
    setDmrTxUserInfo(f[0], String(src), f[1], f[2], f[3], f[4]);
  } else {
    setDmrTxUserInfo("", String(src), "");
    if (fresh) dmrQueueUserLookup(src);         // the lookup task fills the call in when it knows it
  }
}

// ---------------------------------------------------------------------------------------------
// RF side
// ---------------------------------------------------------------------------------------------
static bool rfActive = false;
static P25Lc rfLc;
static P25Es rfEs;
static uint32_t rfLdus = 0;
static unsigned long rfLastMs = 0, rfStartMs = 0, lastFullNidMs = 0, lastBadNacLogMs = 0;

// Network side
static P25NetAssembler netAsm;
static bool netActive = false;
static uint32_t netSrc = 0, netDst = 0, netLdus = 0;
static unsigned long netLastMs = 0, netStartMs = 0;

bool p25RfActive() { return rfActive; }
bool p25NetActive() { return netActive; }

static void netEnd(const char *why);

static RfTot rfTot;

static void sendEnd() {
  if (!p25Link.canSend() || !rfTotPass(rfTot, "P25")) return;
  uint8_t rec[17];
  p25NetBuildEnd(rec);
  p25Link.send(rec, sizeof(rec));
  p25Link.send(rec, sizeof(rec));               // twice, like P25Gateway, in case one is lost
}

static void rfStart() {
  rfActive = true;
  rfLdus = 0;
  rfStartMs = millis();
  rfTotStart(rfTot, rfStartMs);
  p25Link.stats.rfCalls++;
  if (!radioOut) dmrRfRxActive = true;             // C4FM > P25: the YSF side owns that flag
  p25Link.callerAdd(rfLc.src, rfLc.dst, true);
  uint32_t tg = p25Link.s.reflId;
  if (!radioOut) showCall(rfLc.src, tg ? tg : rfLc.dst, false, true);   // C4FM > P25: the bridge shows its caller
  addLogMessage(String("[P25] RF→Net: ") + String(rfLc.src) + " → TG " + String(rfLc.dst) +
                (p25Link.canSend() ? String(" via TG ") + String(tg) : String(" - not sent, no reflector linked")));
  p25Link.publish(String("{\"event\":\"rf2net\",\"src\":") + String(rfLc.src) + ",\"dst\":" + String(rfLc.dst) +
                  ",\"tg\":" + String(tg) + "}");
}

static void rfEnd(const char *why) {
  if (!rfActive) return;
  rfActive = false;
  if (!radioOut) dmrRfRxActive = false;
  unsigned long dur = millis() - rfStartMs;
  p25Link.callerEnd(dur);
  addLogMessage(String("[P25] RF→Net ended: ") + String(rfLc.src) + " (" + String(rfLdus) + " LDUs, " +
                String(dur / 100 / 10.0f, 1) + " s, " + why + ")");
  p25Link.publish(String("{\"event\":\"ended\",\"src\":") + String(rfLc.src) + "}");
}

// A call from the radio to another talkgroup links that reflector (P25Gateway behaviour)
static void followRf(const P25Lc &lc) {
  if (!p25Link.s.followRf || lc.lcf != P25_LCF_GROUP || lc.dst == p25Link.s.reflId || !lc.dst) return;
  if (lc.dst == 9999) {
    if (p25Link.s.reflId) { addLogMessage("[P25] TG 9999 from the radio: unlinking"); p25Link.requestUnlink(); }
    return;
  }
  const TgReflector *r = refDirFind(RFD_P25, lc.dst);
  if (!r) return;
  addLogMessage(String("[P25] TG ") + String(lc.dst) + " from the radio: linking that reflector");
  p25Link.requestLink(r->id, r->host, r->port);
}

static void sendLdu(const uint8_t *frame, bool ldu2) {
  if (!p25Link.canSend() || !rfTotPass(rfTot, "P25")) return;
  P25Lc lc = rfLc;
  if (p25Link.s.reflId) { lc.lcf = P25_LCF_GROUP; lc.dst = p25Link.s.reflId; }   // to the linked talkgroup
  uint8_t lsd1, lsd2;
  p25LsdDecode(frame, lsd1, lsd2);
  uint8_t rec[22];
  for (int i = 0; i < 9; i++) {
    int n = p25NetBuildRecord(rec, i, ldu2, frame, lc, rfEs, lsd1, lsd2);
    p25Link.send(rec, n);
  }
  p25Link.stats.dataOut++;
  dmrLastNetTxMs = millis();
}

static void onRfFrame(uint8_t cmd, const uint8_t *data, uint8_t len) {
  if (len < 1 + P25_TERM_BYTES) return;
  uint8_t frame[P25_LDU_BYTES];
  memset(frame, 0, sizeof(frame));
  int flen = min<int>(len - 1, P25_LDU_BYTES);     // data[0] = control byte from the modem
  memcpy(frame, data + 1, flen);
  unsigned long now = millis();
  uint16_t nac;
  uint8_t duid;
  bool full = !rfActive && now - lastFullNidMs > 1000;
  if (full) lastFullNidMs = now;
  int errs = p25NidDecode(frame, rxNac(), nac, duid, full);
  if (errs < 0) return;
  if (rxNac() != P25_NAC_ANY && nac != rxNac()) {
    p25Link.stats.badCode++;
    if (now - lastBadNacLogMs > 10000) {
      lastBadNacLogMs = now;
      char b[80];
      snprintf(b, sizeof(b), "[P25] Ignored a frame with NAC %03X (this hotspot uses %03X)", nac, rxNac());
      addLogMessage(b);
    }
    return;
  }
  rfLastMs = now;
  if (!radioOut) dmrRfRxActive = true;
  switch (duid) {
    case P25_DUID_HDU:
      if (flen >= P25_HDR_BYTES) {
        P25Es es;
        uint8_t mf;
        uint16_t tg;
        if (p25HdrDecode(frame, es, mf, tg) && !rfActive) { rfLc.dst = tg; rfLc.mfId = mf; }
      }
      break;
    case P25_DUID_LDU1: {
      if (flen < P25_LDU_BYTES) break;
      P25Lc lc;
      if (p25Ldu1Decode(frame, lc)) rfLc = lc;
      else if (!rfActive) break;                    // no source yet: wait for a clean LDU1
      else p25Link.stats.fecErrors++;
      if (!rfActive) {
        rfEs = P25Es();
        followRf(rfLc);
        rfStart();
      }
      sendLdu(frame, false);
      if (!radioOut) voiceTapP25Ldu(frame, false, rfEs.algId);   // web player (/player); C4FM > P25: the bridge taps
      rfLdus++;
      if (rfLdus % 3 == 0 && !radioOut) showCall(rfLc.src, p25Link.s.reflId ? p25Link.s.reflId : rfLc.dst, false, false);
      break;
    }
    case P25_DUID_LDU2: {
      if (!rfActive || flen < P25_LDU_BYTES) break;
      P25Es es;
      if (p25Ldu2Decode(frame, es)) rfEs = es;
      sendLdu(frame, true);
      if (!radioOut) voiceTapP25Ldu(frame, true, rfEs.algId);
      rfLdus++;
      break;
    }
    case P25_DUID_TDU:
    case P25_DUID_TDULC:
      if (rfActive) { sendEnd(); rfEnd("terminator"); }
      break;
    default:
      break;                                        // TSDU / PDU: not handled
  }
  (void)cmd;
}

// ---------------------------------------------------------------------------------------------
// Network side
// ---------------------------------------------------------------------------------------------
static void netEnd(const char *why) {
  if (!netActive) return;
  netActive = false;
  if (radioOut) radioOut(nullptr, 0, 0);           // C4FM > P25: the YSF call ends
  unsigned long dur = millis() - netStartMs;
  p25Link.callerEnd(dur);
  addLogMessage(String("[P25] Net→RF ended: ") + String(netSrc) + " (" + String(netLdus) + " LDUs, " + why + ")");
  p25Link.publish(String("{\"event\":\"ended\",\"src\":") + String(netSrc) + "}");
}

// One frame from the assembler to the modem, or to the bridge in C4FM > P25
static void queueFrame(const uint8_t *frame, int fl) {
  if (radioOut) { radioOut(frame, fl, netAsm.lc.src); return; }
  uint8_t out[1 + P25_LDU_BYTES];
  out[0] = 0x00;
  memcpy(out + 1, frame, fl);
  mmdvmTxEnqueue(out, (uint8_t)(1 + fl));
}

static void netTerminate() {                       // the terminator for the radio when the reflector stops
  uint8_t end[17];
  p25NetBuildEnd(end);
  int n = netAsm.add(end, sizeof(end), txNac());
  for (int i = 0; i < n; i++) queueFrame(netAsm.frame(i), netAsm.frameLen(i));
}

static void onLinkLost() {
  if (netAsm.active()) netTerminate();
  netAsm.reset();
  netEnd("reflector lost");
}

static void onNetData(const uint8_t *pkt, int len) {
  int want = p25NetRecordLen(pkt[0]);
  if (!want || len < want) return;
  p25Link.stats.dataIn++;
  unsigned long now = millis();
  dmrLastNetRxMs = now;
  if (rfActive) { p25Link.stats.rfDropsNet++; return; }   // the radio talks: the modem cannot send anyway
  uint8_t rec[22];
  memcpy(rec, pkt, want);
  if (rec[0] == 0x64) rec[1] = P25_LCF_GROUP;          // the radio sees the linked talkgroup (P25Gateway)
  if (rec[0] == 0x65 && p25Link.s.reflId) {
    rec[1] = (uint8_t)(p25Link.s.reflId >> 16);
    rec[2] = (uint8_t)(p25Link.s.reflId >> 8);
    rec[3] = (uint8_t)p25Link.s.reflId;
  }
  if (!radioOut) voiceTapP25Record(rec, want);          // web player (/player); C4FM > P25: the bridge taps
  uint32_t lostBefore = netAsm.lostImbe;
  int n = netAsm.add(rec, want, txNac());
  p25Link.stats.lost += netAsm.lostImbe - lostBefore;
  netLastMs = now;
  bool ended = false;
  for (int i = 0; i < n; i++) {
    int fl = netAsm.frameLen(i);
    queueFrame(netAsm.frame(i), fl);
    if (fl == P25_LDU_BYTES) netLdus++;
    if (fl == P25_TERM_BYTES) ended = true;
  }
  if (!netActive && netAsm.active()) {
    netActive = true;
    netSrc = netAsm.lc.src;
    netDst = netAsm.lc.dst;
    netStartMs = now;
    netLdus = n >= 2 ? n - 1 : 0;
    p25Link.stats.netCalls++;
    p25Link.callerAdd(netSrc, netDst, false);
    showCall(netSrc, netDst, true, true);
    addLogMessage(String("[P25] Net→RF: ") + String(netSrc) + " on TG " + String(netDst));
    p25Link.publish(String("{\"event\":\"net2rf\",\"src\":") + String(netSrc) + ",\"tg\":" + String(netDst) + "}");
  } else if (netActive && n && netLdus % 3 == 0) {
    showCall(netSrc, netDst, true, false);
  }
  if (ended) netEnd("end of transmission");
}

// ---------------------------------------------------------------------------------------------
// Core hooks
// ---------------------------------------------------------------------------------------------
static bool p25Implemented() { return true; }

static void p25Configure(MmdvmConfigInput &in) {
  in.p25Level = p25Link.s.txLevel;
  in.p25Hang = p25Link.s.hang;
}

static void p25Start() {
  rfActive = netActive = false;
  netAsm.reset();
  p25Link.mqttTopic = &mqttP25TaskTopic;
  refDirRequest(RFD_P25);                            // the reflector list for the knob and the web page
  p25Link.start();
  char b[96];
  snprintf(b, sizeof(b), "[P25] Active. NAC %03X, reflector: %s", rxNac(),
           p25Link.s.reflId ? (String("TG ") + String(p25Link.s.reflId)).c_str() : "none");
  addLogMessage(b);
}

static void p25Stop() {
  if (rfActive) sendEnd();
  rfEnd("mode change");
  netEnd("mode change");
  netAsm.reset();
  p25Link.stop();
}

static void p25Loop(unsigned long now) {
  // The timeouts come before p25Link.loop(): the records it reads set netLastMs to a later millis() than now,
  // and now - netLastMs would then wrap around to a huge number and end the call after every record.
  // RF timeout: no frame for 1 s (an LDU lasts 180 ms) = the radio stopped without a terminator
  // C4FM > P25: the bridge times out the YSF radio itself
  if (rfActive && !radioOut && now - rfLastMs > 1000) { sendEnd(); rfEnd("no terminator"); }
  if (!rfActive && !radioOut && dmrRfRxActive && now - rfLastMs > 1000) dmrRfRxActive = false;
  // Network watchdog: 3 s without a record ends the call on the radio (far reflectors deliver in bursts)
  if (netAsm.active() && now - netLastMs > 3000) {
    netTerminate();
    netEnd("timeout");
  }
  p25Link.loop(now);
}

static void p25OnModemFrame(uint8_t cmd, const uint8_t *data, uint8_t len) {
  if (cmd == CMD_P25_HDR || cmd == CMD_P25_LDU) onRfFrame(cmd, data, len);
  else if (cmd == CMD_P25_LOST && rfActive) { sendEnd(); rfEnd("signal lost"); }
}

static void p25StatusHook(String &out) { out += ",\"p25\":" + p25StatusJson(); }

static const MmdvmModeOps P25_OPS = {
  MMDVM_MODE_P25,
  CMD_P25_LDU,    // txCmd: MMDVM_HS takes header, LDU and terminator on the same queue
  10,             // status byte with the P25 space (LDUs)
  1,              // minSpace
  2,              // prebuffer
  P25_LDU_MS,
  p25Implemented,
  p25Configure,
  p25Start,
  p25Stop,
  p25Loop,
  p25OnModemFrame,
  p25StatusHook,
};

void p25RegisterMode() {
  p25Link.load();
  p25Link.mqttTopic = &mqttP25TaskTopic;
  mmdvmRegisterMode(&P25_OPS);
}

// ---------------------------------------------------------------------------------------------
// C4FM > P25: the reflector side of this mode with the bridge as its radio
// ---------------------------------------------------------------------------------------------
void p25NetStart() { p25Start(); }
void p25NetStop() { p25Stop(); }
void p25NetLoop(unsigned long now) { p25Loop(now); }
void p25RadioFrame(const uint8_t *frame, int len) {   // as the modem gives it: a control byte first
  uint8_t buf[1 + P25_LDU_BYTES];
  if (len > P25_LDU_BYTES) len = P25_LDU_BYTES;
  buf[0] = 0x00;
  memcpy(buf + 1, frame, len);
  onRfFrame(CMD_P25_LDU, buf, (uint8_t)(1 + len));
}
void p25RadioEnd(const char *why) {
  if (!rfActive) return;
  sendEnd();
  rfEnd(why);
}
uint32_t p25LinkedTg() { return p25Link.s.reflId; }
uint16_t p25TxNac() { return txNac(); }

String p25StatusJson() {
  char nac[8];
  snprintf(nac, sizeof(nac), "%03X", rxNac());
  String j = "{";
  p25Link.statusFields(j, p25CallName);
  j += String(",\"nac\":\"") + nac + "\",\"rf\":" + (rfActive ? "true" : "false") + ",\"net\":" +
       (netActive ? "true" : "false") + "}";
  return j;
}
