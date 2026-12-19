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
 * mmdvm_nxdn.cpp - NXDN mode: radio <-> NXDN reflector (see mmdvm_nxdn.h, MODES.md)
 * Ported from fernandofatech's Community Edition fork (9a98529), all credit to him.
 *
 * Everything here runs in the multi-mode core task (ops hooks), except the getters.
 *
 * RF -> network: frames are descrambled and handed to NxdnRfCall, which checks LICH and the RAN and
 *   gives the 33 network bytes (header, voice, trailer; a call heard late gets a made-up header).
 *   They go out as NXDND packets to the linked talkgroup, group call, as NXDNGateway does.
 * Network -> RF: NXDND packets for the linked talkgroup go through NxdnNetCall and are queued for the
 *   modem (scrambled frames); the core paces them.
 */
#include "src/mmdvm/mmdvm_nxdn.h"
#include "src/mmdvm/mmdvm_mode.h"
#include "src/mmdvm/mmdvm_dmr.h"
#include "src/mmdvm/nxdn_codec.h"
#include "src/system/system_logger.h"
#include "src/system/voice_tap.h"            // web player (/player)
#include "src/system/system_activity.h"
#include "src/system/system_p25nxdndir.h"

extern String mqttNxdnTaskTopic;

static const uint8_t CMD_NXDN_DATA = 0x40;
static const uint8_t CMD_NXDN_LOST = 0x41;

TaskHandle_t nxdnTaskHandle = NULL;
void initNxdnTask() {}

static int buildPoll(uint8_t *out, const char *call, uint16_t tg) { nxdnBuildPoll(out, call, tg); return NXDN_POLL_LEN; }
static int buildUnlink(uint8_t *out, const char *call, uint16_t tg) { nxdnBuildUnlink(out, call, tg); return NXDN_POLL_LEN; }
static bool isPollReply(const uint8_t *pkt, int len) { return nxdnIsPoll(pkt, len); }
static void onNetData(const uint8_t *pkt, int len);
static void onLinkLost();

static const TgLinkConfig NXDN_CFG = {"NXDN", "nxdn", 1, 41400, buildPoll, buildUnlink, isPollReply, onNetData,
                                      onLinkLost};
TgReflLink nxdnLink(NXDN_CFG);

static uint8_t ran() { return (uint8_t)(nxdnLink.s.code & 0x3F); }

// DMR > NXDN: the bridge is the radio (set while that cross mode runs; nullptr = the modem)
static NxdnRadioOut radioOut = nullptr;
void nxdnSetRadioOut(NxdnRadioOut out) { radioOut = out; }

// ---------------------------------------------------------------------------------------------
// Names and the call display
// ---------------------------------------------------------------------------------------------
String nxdnCallName(uint32_t id) {
  String call, name, city, country;
  if (nxdnNameLookup((uint16_t)id, call, name, city, country)) return call;
  return "";
}

static void showCall(uint16_t src, uint16_t dst, bool fromNet, bool fresh) {
  if (fresh) {
    setModeCallRoute(radioOut ? mmdvmActiveMode : MMDVM_MODE_NXDN, String("TG ") + String(dst), fromNet);   // a bridge: its mode
    nxdnNameRequest(src);                         // radioid.net, from the web server task
  }
  String call, name, city, country;
  if (nxdnNameLookup(src, call, name, city, country)) setDmrTxUserInfo(call, String(src), name, city, "", country);
  else setDmrTxUserInfo("", String(src), "");
}

// ---------------------------------------------------------------------------------------------
// RF side
// ---------------------------------------------------------------------------------------------
static NxdnRfCall rfCall;
static bool rfActive = false;
static uint16_t rfSrc = 0, rfDst = 0;
static uint32_t rfFrames = 0;
static unsigned long rfLastMs = 0, rfStartMs = 0, lastBadRanLogMs = 0;

// Network side
static NxdnNetCall netCall;
static bool netActive = false;
static uint16_t netSrc = 0, netDst = 0;
static uint32_t netFrames = 0;
static unsigned long netLastMs = 0, netStartMs = 0;

bool nxdnRfActive() { return rfActive; }
bool nxdnNetActive() { return netActive; }

static uint16_t sendDst() { return nxdnLink.s.reflId ? (uint16_t)nxdnLink.s.reflId : rfDst; }

static RfTot rfTot;

static void sendNet(const uint8_t *net33) {
  if (!nxdnLink.canSend() || !rfTotPass(rfTot, "NXDN")) return;
  uint8_t pkt[NXDN_PACKET_LEN];
  nxdnBuildData(pkt, rfSrc, sendDst(), true, net33);
  nxdnLink.send(pkt, sizeof(pkt));
  nxdnLink.stats.dataOut++;
  dmrLastNetTxMs = millis();
}

// A call from the radio to another known talkgroup links that reflector (NXDNGateway behaviour)
static void followRf(uint16_t dst, bool group) {
  if (!nxdnLink.s.followRf || !group || !dst || dst == nxdnLink.s.reflId) return;
  if (dst == 9999) {
    if (nxdnLink.s.reflId) { addLogMessage("[NXDN] TG 9999 from the radio: unlinking"); nxdnLink.requestUnlink(); }
    return;
  }
  const TgReflector *r = refDirFind(RFD_NXDN, dst);
  if (!r) return;
  addLogMessage(String("[NXDN] TG ") + String(dst) + " from the radio: linking that reflector");
  nxdnLink.requestLink(r->id, r->host, r->port);
}

static void rfStartAs(uint16_t src, uint16_t dst, bool group) {
  rfActive = true;
  rfFrames = 0;
  rfStartMs = millis();
  rfTotStart(rfTot, rfStartMs);
  rfSrc = src;
  rfDst = dst;
  nxdnLink.stats.rfCalls++;
  if (!radioOut) dmrRfRxActive = true;             // DMR > NXDN: the DMR task owns that flag
  followRf(rfDst, group);
  uint32_t tg = nxdnLink.s.reflId;
  nxdnLink.callerAdd(rfSrc, rfDst, true);
  if (!radioOut) showCall(rfSrc, tg ? tg : rfDst, false, true);   // DMR > NXDN: the DMR task shows its caller
  addLogMessage(String("[NXDN] RF→Net: ") + String(rfSrc) + " → " + (group ? "TG " : "") + String(rfDst) +
                (nxdnLink.canSend() ? String(" via TG ") + String(tg) : String(" - not sent, no reflector linked")));
  nxdnLink.publish(String("{\"event\":\"rf2net\",\"src\":") + String(rfSrc) + ",\"dst\":" + String(rfDst) +
                   ",\"tg\":" + String(tg) + "}");
}

static void rfStart() { rfStartAs(rfCall.src(), rfCall.dst(), rfCall.group()); }

static void rfEnd(const char *why) {
  if (!rfActive) return;
  rfActive = false;
  if (!radioOut) dmrRfRxActive = false;
  rfCall.reset();
  unsigned long dur = millis() - rfStartMs;
  nxdnLink.callerEnd(dur);
  nxdnLink.stats.fecErrors = rfCall.ambeErrors;
  addLogMessage(String("[NXDN] RF→Net ended: ") + String(rfSrc) + " (" + String(rfFrames) + " frames, " +
                String(dur / 100 / 10.0f, 1) + " s, " + why + ")");
  nxdnLink.publish(String("{\"event\":\"ended\",\"src\":") + String(rfSrc) + "}");
}

// The radio stopped without a trailer: tell the reflector the call is over (TX_REL header form)
static void sendTrailer() {
  if (!nxdnLink.canSend()) return;
  uint8_t net[NXDN_NET_DATA];
  rfCall.trailerNet(net, ran(), rfDst);
  sendNet(net);
}

static void onRfFrame(const uint8_t *data, uint8_t len) {
  if (len < 1 + NXDN_FRAME_BYTES) return;
  uint8_t frame[NXDN_FRAME_BYTES];
  memcpy(frame, data + 1, NXDN_FRAME_BYTES);         // data[0] = control byte from the modem
  nxdnScramble(frame);
  uint8_t net[NXDN_NET_DATA], net2[NXDN_NET_DATA];
  unsigned long now = millis();
  NxdnRfCall::Result r = rfCall.process(frame, ran(), net, net2);
  if (r == NxdnRfCall::HEADER || r == NxdnRfCall::VOICE || r == NxdnRfCall::TRAILER) voiceTapNxdn(net);   // web player
  else if (r == NxdnRfCall::LATE_HEADER) { voiceTapNxdn(net); voiceTapNxdn(net2); }
  switch (r) {
    case NxdnRfCall::NONE:
      return;
    case NxdnRfCall::WRONG_RAN:
      nxdnLink.stats.badCode++;
      if (now - lastBadRanLogMs > 10000) {
        lastBadRanLogMs = now;
        addLogMessage(String("[NXDN] Ignored a frame with another RAN (this hotspot uses ") + String(ran()) + ")");
      }
      return;
    case NxdnRfCall::HEADER:
      rfLastMs = now;
      if (!rfActive) rfStart();
      sendNet(net);
      break;
    case NxdnRfCall::LATE_HEADER:
      rfLastMs = now;
      if (!rfActive) rfStart();
      sendNet(net);
      sendNet(net2);
      rfFrames++;
      break;
    case NxdnRfCall::VOICE:
      rfLastMs = now;
      if (!rfActive) return;
      sendNet(net);
      rfFrames++;
      if (rfFrames % 8 == 0) showCall(rfSrc, nxdnLink.s.reflId ? nxdnLink.s.reflId : rfDst, false, false);
      break;
    case NxdnRfCall::TRAILER:
      if (rfActive) { sendNet(net); rfEnd("trailer"); }
      break;
  }
}

// ---------------------------------------------------------------------------------------------
// Network side
// ---------------------------------------------------------------------------------------------
static void netEnd(const char *why) {
  if (!netActive) return;
  netActive = false;
  netCall.reset();
  if (radioOut) radioOut(nullptr, 0);              // DMR > NXDN: the DMR call ends
  unsigned long dur = millis() - netStartMs;
  nxdnLink.callerEnd(dur);
  addLogMessage(String("[NXDN] Net→RF ended: ") + String(netSrc) + " (" + String(netFrames) + " frames, " + why + ")");
  nxdnLink.publish(String("{\"event\":\"ended\",\"src\":") + String(netSrc) + "}");
}

static void onLinkLost() { netEnd("reflector lost"); }

static void queueFrame(const uint8_t *frame) {
  uint8_t out[1 + NXDN_FRAME_BYTES];
  out[0] = 0x00;
  memcpy(out + 1, frame, NXDN_FRAME_BYTES);
  mmdvmTxEnqueue(out, sizeof(out));
}

static void onNetData(const uint8_t *pkt, int len) {
  NxdnPacket p;
  if (!nxdnParseData(pkt, len, p)) return;
  if (!p.group || (nxdnLink.s.reflId && p.dst != nxdnLink.s.reflId)) return;   // NXDNGateway rule
  nxdnLink.stats.dataIn++;
  unsigned long now = millis();
  dmrLastNetRxMs = now;
  if (rfActive) { nxdnLink.stats.rfDropsNet++; return; }
  if (!radioOut) voiceTapNxdn(p.data);              // web player (/player); DMR > NXDN: the DMR task taps it
  uint8_t frame[NXDN_FRAME_BYTES], hdr[NXDN_FRAME_BYTES];
  bool hdrMade = false, end = false;
  if (!netCall.process(p.data, ran(), frame, hdr, hdrMade, end)) return;
  netLastMs = now;
  if (!netActive) {
    netActive = true;
    netSrc = netCall.src() ? netCall.src() : p.src;
    netDst = p.dst;
    netStartMs = now;
    netFrames = 0;
    nxdnLink.stats.netCalls++;
    nxdnLink.callerAdd(netSrc, netDst, false);
    showCall(netSrc, netDst, true, true);
    addLogMessage(String("[NXDN] Net→RF: ") + String(netSrc) + " on TG " + String(netDst));
    nxdnLink.publish(String("{\"event\":\"net2rf\",\"src\":") + String(netSrc) + ",\"tg\":" + String(netDst) + "}");
  }
  if (radioOut) radioOut(p.data, netSrc);          // DMR > NXDN: to the DMR radio
  else {
    if (hdrMade) queueFrame(hdr);
    queueFrame(frame);
  }
  netFrames++;
  if (netFrames % 8 == 0) showCall(netSrc, netDst, true, false);
  if (end) netEnd("end of transmission");
}

// ---------------------------------------------------------------------------------------------
// Core hooks
// ---------------------------------------------------------------------------------------------
static bool nxdnImplemented() { return true; }

static void nxdnConfigure(MmdvmConfigInput &in) {
  in.nxdnLevel = nxdnLink.s.txLevel;
  in.nxdnHang = nxdnLink.s.hang;
}

static void nxdnStart() {
  rfActive = netActive = false;
  rfCall.reset();
  netCall.reset();
  nxdnLink.mqttTopic = &mqttNxdnTaskTopic;
  refDirRequest(RFD_NXDN);
  nxdnLink.start();
  addLogMessage(String("[NXDN] Active. RAN ") + String(ran()) + ", reflector: " +
                (nxdnLink.s.reflId ? String("TG ") + String(nxdnLink.s.reflId) : String("none")));
}

static void nxdnStop() {
  if (rfActive) sendTrailer();
  rfEnd("mode change");
  netEnd("mode change");
  nxdnLink.stop();
}

static void nxdnLoop(unsigned long now) {
  // The timeouts come before nxdnLink.loop(): the packets it reads set netLastMs to a later millis() than now,
  // and now - netLastMs would then wrap around to a huge number and end the call after every packet.
  // RF timeout: no frame for 500 ms (a frame lasts 80 ms) = the radio stopped without a trailer
  if (rfActive && !radioOut && now - rfLastMs > 500) { sendTrailer(); rfEnd("no trailer"); }   // DMR > NXDN: the bridge times out
  // Network watchdog: 3 s without a packet ends the call (reflectors far away deliver in bursts; the
  // normal end is the TX_REL frame, this only catches a lost one)
  if (netActive && now - netLastMs > 3000) netEnd("timeout");
  nxdnLink.loop(now);
}

static void nxdnOnModemFrame(uint8_t cmd, const uint8_t *data, uint8_t len) {
  if (cmd == CMD_NXDN_DATA) onRfFrame(data, len);
  else if (cmd == CMD_NXDN_LOST && rfActive) { sendTrailer(); rfEnd("signal lost"); }
}

static void nxdnStatusHook(String &out) { out += ",\"nxdn\":" + nxdnStatusJson(); }

static const MmdvmModeOps NXDN_OPS = {
  MMDVM_MODE_NXDN,
  CMD_NXDN_DATA,
  11,             // status byte with the NXDN space (frames)
  2,              // minSpace
  3,              // prebuffer
  NXDN_FRAME_MS,
  nxdnImplemented,
  nxdnConfigure,
  nxdnStart,
  nxdnStop,
  nxdnLoop,
  nxdnOnModemFrame,
  nxdnStatusHook,
};

void nxdnRegisterMode() {
  nxdnLink.load();
  nxdnLink.mqttTopic = &mqttNxdnTaskTopic;
  mmdvmRegisterMode(&NXDN_OPS);
}

// ---------------------------------------------------------------------------------------------
// DMR > NXDN: the reflector side of this mode with the bridge as its radio
// ---------------------------------------------------------------------------------------------
void nxdnNetStart() { nxdnStart(); }
void nxdnNetStop() { nxdnStop(); }
void nxdnNetLoop(unsigned long now) { nxdnLoop(now); }
void nxdnRadioStart(uint16_t src, uint16_t dst) { if (!rfActive) rfStartAs(src, dst, true); }
void nxdnRadioRecord(const uint8_t *net33) {
  if (!rfActive) return;
  rfLastMs = millis();
  sendNet(net33);
  rfFrames++;
}
void nxdnRadioEnd(const char *why) { rfEnd(why); }
uint16_t nxdnLinkedTg() { return (uint16_t)nxdnLink.s.reflId; }

String nxdnStatusJson() {
  String j = "{";
  nxdnLink.statusFields(j, nxdnCallName);
  j += ",\"ran\":" + String(ran()) + ",\"rf\":" + (rfActive ? "true" : "false") + ",\"net\":" +
       (netActive ? "true" : "false") + "}";
  return j;
}
