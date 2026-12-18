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
 * mmdvm_nxdn2dmr.cpp - Cross mode NXDN > DMR (see mmdvm_nxdn2dmr.h, MODES.md)
 *
 * Built as a copy of fernandofatech's C4FM > DMR (mmdvm_ysf2dmr.cpp, from his CE fork): the same two
 * queues to the DMR task, the same 60 ms burst pacing, the same talkgroup link after each DMR login.
 * Only the radio side is NXDN: NxdnRfCall / NxdnNetCall of the NXDN mode (also from his fork) and the
 * Nxdn2DmrUp / Dmr2NxdnDown streams (nxdn2dmr_codec, on top of his ysf2dmr_codec).
 *
 * Tasks: the hooks run in the mode core task. The DMR task owns the UDP socket of the DMR login:
 *   netIn:  DMR task -> here (group calls to the talkgroup, with the caller's callsign when known)
 *   netOut: here -> DMR task (one packet per 60 ms, paced here, like a radio)
 */
#include "src/mmdvm/mmdvm_nxdn2dmr.h"
#include "src/mmdvm/mmdvm_mode.h"
#include "src/mmdvm/mmdvm_dmr.h"
#include "src/mmdvm/mmdvm_nxdn.h"
#include "src/mmdvm/nxdn_codec.h"
#include "src/mmdvm/nxdn2dmr_codec.h"
#include "src/mmdvm/dmr_lc.h"
#include "src/mmdvm/dmr_encode.h"
#include "src/mmdvm/rf_tot.h"
#include "src/system/system_logger.h"
#include "src/system/system_activity.h"
#include "src/system/system_p25nxdndir.h"
#include "src/system/voice_tap.h"
#include <Preferences.h>
#include <esp_heap_caps.h>
#include <new>

extern String userCallsign;
extern uint32_t userDmrId;
extern uint8_t dmrColorCode;
extern bool dmrServerEspNow;

static const uint8_t CMD_NXDN_DATA = 0x40;
static const uint8_t CMD_NXDN_LOST = 0x41;
static const uint8_t SLOT = 2;                     // simplex hotspots use TS2
static const unsigned long BURST_MS = 60;
static const uint16_t NXDN_DEFAULT_ID = 65519;     // DMR callers that do not fit in 16 bits (DMR2NXDN DefaultID)

volatile uint32_t nxdn2dmrTg = 0;
static volatile uint16_t radioTg = 0;              // the radio's last group talkgroup (0 = not heard yet)
Nxdn2DmrStats nxdn2dmrStats;
static char notice[64] = "";

static uint8_t ran() { return (uint8_t)(nxdnLink.s.code & 0x3F); }

// ---------------------------------------------------------------------------------------------
// Settings (NVS "xmode")
// ---------------------------------------------------------------------------------------------
static void loadSettings() {
  Preferences p;
  if (!p.begin("xmode", true)) return;
  uint32_t tg = p.getULong("n_tg", 0);
  radioTg = p.getUShort("n_rtg", 0);
  p.end();
  nxdn2dmrTg = ysf2dmrValidTg(tg) ? tg : 0;
}

static volatile bool linkWanted = false;           // link the TG on the network (core task does it)

bool nxdn2dmrSetTg(uint32_t tg, const char *from) {
  if (!ysf2dmrValidTg(tg)) return false;
  bool changed = tg != nxdn2dmrTg;
  nxdn2dmrTg = tg;
  Preferences p;
  if (p.begin("xmode", false)) {
    p.putULong("n_tg", tg);
    p.end();
  }
  addLogMessage("[NXDN>DMR] Talkgroup " + String(tg) + (changed ? "" : " (again)") + " (" + (from ? from : "?") + ")");
  linkWanted = true;
  return true;
}

// Until the radio has called a group: the DMR talkgroup when it fits, else 1
uint16_t nxdn2dmrRadioTg() {
  if (radioTg) return radioTg;
  uint32_t tg = nxdn2dmrTg;
  return tg && tg <= NXDN_DEFAULT_ID ? (uint16_t)tg : 1;
}

static void saveRadioTg(uint16_t tg) {
  if (!tg || tg == radioTg) return;
  radioTg = tg;
  Preferences p;
  if (p.begin("xmode", false)) {
    p.putUShort("n_rtg", tg);
    p.end();
  }
}

// ---------------------------------------------------------------------------------------------
// Queues between this mode (core task) and the DMR task
// ---------------------------------------------------------------------------------------------
struct NetIn { uint8_t pkt[55]; char call[11]; };
static QueueHandle_t netInQ = nullptr, netOutQ = nullptr;
static const int Q_LEN = 24;

static bool active() { return mmdvmActiveMode == MMDVM_MODE_NXDN2DMR; }

bool nxdn2dmrFromNetwork(const uint8_t *pkt, const char *callsign) {
  if (!active() || !netInQ) return false;
  NetIn in;
  memcpy(in.pkt, pkt, 55);
  strlcpy(in.call, callsign ? callsign : "", sizeof(in.call));
  if (xQueueSend(netInQ, &in, 0) != pdTRUE) { nxdn2dmrStats.queueDrops++; return false; }
  return true;
}

bool nxdn2dmrToNetwork(uint8_t pkt[55]) {
  return netOutQ && xQueueReceive(netOutQ, pkt, 0) == pdTRUE;
}

// ---------------------------------------------------------------------------------------------
// RF -> network (the pacing is fernandofatech's, from mmdvm_ysf2dmr.cpp)
// ---------------------------------------------------------------------------------------------
struct OutBurst { uint8_t flags; uint8_t burst[33]; uint32_t stream, dst; };
static const int OUT_CAP = 40;                     // 2.4 s of bursts

// The buffers of this mode live in PSRAM and are only made when the mode starts the first time: with the
// mode off it takes no internal RAM (Wi-Fi with the mesh needs it).
struct Bufs {
  OutBurst outRing[OUT_CAP];
  NxdnRfCall rfCall;
  NxdnNetCall netCall;
  Nxdn2DmrUp up;
  Dmr2NxdnDown down;
  StaticQueue_t inCtl, outCtl;
  uint8_t inStore[Q_LEN * sizeof(NetIn)];
  uint8_t outStore[Q_LEN * 55];
};
static Bufs *B = nullptr;

static bool makeBufs() {
  if (B) return true;
  void *m = heap_caps_calloc(1, sizeof(Bufs), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!m) m = heap_caps_calloc(1, sizeof(Bufs), MALLOC_CAP_8BIT);
  if (!m) return false;
  B = new (m) Bufs();
  netInQ = xQueueCreateStatic(Q_LEN, sizeof(NetIn), B->inStore, &B->inCtl);
  netOutQ = xQueueCreateStatic(Q_LEN, 55, B->outStore, &B->outCtl);
  return true;
}
static int outHead = 0, outCount = 0;
static bool outStarted = false;
static unsigned long outLastMs = 0;
static uint32_t outStream = 0, outDst = 0;        // the call being built
static uint32_t outSentStream = 0;                 // the call being paced out
static uint8_t outSeq = 0;

static volatile bool rfActive = false;
static bool rfSending = false;                     // this call goes to the network
static uint16_t rfSrc = 0;
static unsigned long rfLastMs = 0, rfStartMs = 0, lastBadRanLogMs = 0;
static uint32_t rfRecords = 0;

bool nxdn2dmrRfBusy() { return rfActive; }

static void outPush(uint8_t flags, const uint8_t *burst) {
  if (outCount == OUT_CAP) { nxdn2dmrStats.queueDrops++; return; }
  OutBurst &o = B->outRing[(outHead + outCount) % OUT_CAP];
  o.flags = flags;
  memcpy(o.burst, burst, 33);
  o.stream = outStream;
  o.dst = outDst;
  outCount++;
}

static void outPushLc(uint8_t dataType) {
  uint8_t lc[12], burst[33];
  dmrBuildFullLc(dataType, userDmrId, outDst, true, lc);
  dmrBuildDataBurst(dataType, dmrColorCode, lc, burst);
  outPush(0x20 | dataType, burst);
}

static void outPace(unsigned long now) {
  if (!outCount) { outStarted = false; return; }
  if (!outStarted) {
    if (outCount < 5 && rfActive) return;          // 3 headers + 2 voice bursts
    outStarted = true;
    outLastMs = now - BURST_MS;
  }
  if (now - outLastMs < BURST_MS) return;
  outLastMs = (now - outLastMs > 2 * BURST_MS) ? now : outLastMs + BURST_MS;
  const OutBurst &o = B->outRing[outHead];
  if (o.stream != outSentStream) { outSentStream = o.stream; outSeq = 0; }
  uint8_t p[55];
  memcpy(p, "DMRD", 4);
  p[4] = outSeq++;
  p[5] = userDmrId >> 16; p[6] = userDmrId >> 8; p[7] = userDmrId;
  p[8] = o.dst >> 16; p[9] = o.dst >> 8; p[10] = o.dst;
  memset(p + 11, 0, 4);                            // repeater ID: filled in by the DMR task
  p[15] = (SLOT == 2 ? 0x80 : 0x00) | o.flags;     // group call (bit 6 = 0)
  p[16] = o.stream >> 24; p[17] = o.stream >> 16; p[18] = o.stream >> 8; p[19] = o.stream;
  memcpy(p + 20, o.burst, 33);
  p[53] = 0; p[54] = 0;
  if (netOutQ && xQueueSend(netOutQ, p, 0) != pdTRUE) nxdn2dmrStats.queueDrops++;
  outHead = (outHead + 1) % OUT_CAP;
  outCount--;
}

static RfTot rfTot;

static void setNotice(const char *n) { strlcpy(notice, n, sizeof(notice)); }

static void showRfCall(bool fresh) {
  if (fresh) {
    setModeCallRoute(MMDVM_MODE_NXDN2DMR, nxdn2dmrTg ? "TG " + String(nxdn2dmrTg) : String("-"), false);
    nxdnNameRequest(rfSrc);                         // radioid.net, from the web server task
  }
  String call, name, city, country;
  if (nxdnNameLookup(rfSrc, call, name, city, country)) setDmrTxUserInfo(call, String(rfSrc), name, city, "", country);
  else setDmrTxUserInfo(userCallsign, String(rfSrc), "");
}

static void rfStart(const char *how) {
  rfSrc = B->rfCall.src();
  if (B->rfCall.group()) saveRadioTg(B->rfCall.dst());
  rfActive = true;
  rfRecords = 0;
  rfStartMs = millis();
  rfTotStart(rfTot, rfStartMs);
  dmrRfRxActive = true;
  nxdn2dmrStats.rfCalls++;
  showRfCall(true);
  uint32_t tg = nxdn2dmrTg;
  const char *why = nullptr;
  if (!ysf2dmrValidTg(tg)) why = "no talkgroup chosen";
  else if (dmrServerEspNow) why = "ESP-NOW relay mode has no DMR network login";
  else if (!dmrLoggedIn || dmrState != DMR_STATE::CONNECTED) why = "DMR network not connected";
  rfSending = why == nullptr;
  if (rfSending) {
    setNotice("");
    outDst = tg;
    outStream = esp_random();
    B->up.start(userDmrId, tg, dmrColorCode);
    for (int i = 0; i < 3; i++) outPushLc(DMR_DT_VOICE_LC_HEADER);
  } else {
    setNotice(why);
  }
  addLogMessage(String("[NXDN>DMR] RF→Net: NXDN ID ") + String(rfSrc) + " (TG " + String(B->rfCall.dst()) + ") → DMR TG " +
                String(tg) + " as DMR ID " + String(userDmrId) + " (" + how + ")" +
                (why ? String(" - not sent: ") + why : String("")));
}

static void rfEnd(const char *why) {
  if (!rfActive) return;
  rfActive = false;
  dmrRfRxActive = false;
  B->rfCall.reset();
  if (rfSending) {
    uint8_t burst[33], flags;
    while (B->up.nextBurst(burst, flags, true)) { outPush(flags, burst); nxdn2dmrStats.rfBursts++; }
    outPushLc(DMR_DT_TERMINATOR_WITH_LC);
    rfSending = false;
  }
  addLogMessage(String("[NXDN>DMR] RF→Net ended: ") + String(rfSrc) + " (" + String(rfRecords) + " frames, " +
                String((millis() - rfStartMs) / 100 / 10.0f, 1) + " s, " + why + ")");
}

static void rfVoice(const uint8_t *net) {
  voiceTapNxdn(net);                               // web player (/player)
  if (!B->up.putNet(net)) return;                     // both halves FACCH1: nothing to send
  rfRecords++;
  nxdn2dmrStats.rfRecords++;
  if (rfSending && !rfTotPass(rfTot, "NXDN>DMR")) {   // over the time limit: close the DMR call now
    outPushLc(DMR_DT_TERMINATOR_WITH_LC);
    rfSending = false;
  }
  if (rfSending) {
    uint8_t burst[33], flags;
    while (B->up.nextBurst(burst, flags, false)) { outPush(flags, burst); nxdn2dmrStats.rfBursts++; }
  } else {
    B->up.fifo.clear();
  }
  if (rfRecords % 8 == 0) showRfCall(false);
}

static void onRfFrame(const uint8_t *data, uint8_t len) {
  if (len < 1 + NXDN_FRAME_BYTES) return;
  uint8_t frame[NXDN_FRAME_BYTES];
  memcpy(frame, data + 1, NXDN_FRAME_BYTES);         // data[0] = control byte from the modem
  nxdnScramble(frame);
  uint8_t net[NXDN_NET_DATA], net2[NXDN_NET_DATA];
  unsigned long now = millis();
  switch (B->rfCall.process(frame, ran(), net, net2)) {
    case NxdnRfCall::NONE:
      return;
    case NxdnRfCall::WRONG_RAN:
      nxdn2dmrStats.badRan++;
      if (now - lastBadRanLogMs > 10000) {
        lastBadRanLogMs = now;
        addLogMessage(String("[NXDN>DMR] Ignored a frame with another RAN (this hotspot uses ") + String(ran()) + ")");
        setNotice("The radio uses another RAN than the NXDN page");
      }
      return;
    case NxdnRfCall::HEADER:
      rfLastMs = now;
      voiceTapNxdn(net);
      if (!rfActive) rfStart("header");
      break;
    case NxdnRfCall::LATE_HEADER:
      rfLastMs = now;
      voiceTapNxdn(net);
      if (!rfActive) rfStart("late entry");
      rfVoice(net2);
      break;
    case NxdnRfCall::VOICE:
      rfLastMs = now;
      if (rfActive) rfVoice(net);
      break;
    case NxdnRfCall::TRAILER:
      if (rfActive) rfEnd("trailer");
      break;
  }
}

// ---------------------------------------------------------------------------------------------
// Network -> RF
// ---------------------------------------------------------------------------------------------
static bool netActive = false;
static uint32_t netStream = 0, netSrcId = 0;
static uint16_t netNxdnSrc = 0, netNxdnDst = 0;
static char netCallsign[11];
static unsigned long netLastMs = 0, netStartMs = 0;
static uint32_t netRecords = 0;

static void queueFrame(const uint8_t *frame) {
  uint8_t out[1 + NXDN_FRAME_BYTES];
  out[0] = 0x00;
  memcpy(out + 1, frame, NXDN_FRAME_BYTES);
  mmdvmTxEnqueue(out, sizeof(out));
}

// One network record through NxdnNetCall to the modem (the same path as the NXDN mode)
static void toRadio(const uint8_t *net) {
  uint8_t frame[NXDN_FRAME_BYTES], hdr[NXDN_FRAME_BYTES];
  bool hdrMade = false, end = false;
  if (!B->netCall.process(net, ran(), frame, hdr, hdrMade, end)) return;
  if (hdrMade) queueFrame(hdr);
  queueFrame(frame);
}

static void netSendRecords(bool flush) {
  uint8_t net[NXDN_NET_DATA];
  while (B->down.nextRecord(net, flush)) {
    toRadio(net);
    netRecords++;
    nxdn2dmrStats.netRecords++;
  }
}

static void netStart(uint32_t src, uint32_t stream, const char *call, const char *how) {
  netActive = true;
  netStream = stream;
  netSrcId = src;
  netNxdnSrc = src >= 1 && src <= NXDN_DEFAULT_ID ? (uint16_t)src : NXDN_DEFAULT_ID;
  netNxdnDst = nxdn2dmrRadioTg();
  strlcpy(netCallsign, call && call[0] ? call : String(src).c_str(), sizeof(netCallsign));
  netStartMs = millis();
  netRecords = 0;
  B->netCall.reset();
  B->down.startCall(netNxdnSrc, netNxdnDst, ran());
  nxdn2dmrStats.netCalls++;
  uint8_t net[NXDN_NET_DATA];
  nxdn2dmrControl(net, NXDN_MSG_VCALL, netNxdnSrc, netNxdnDst, ran());
  toRadio(net);
  addLogMessage(String("[NXDN>DMR] Net→RF: ") + netCallsign + " (" + String(src) + ") on DMR TG " + String(nxdn2dmrTg) +
                " → NXDN TG " + String(netNxdnDst) + " as ID " + String(netNxdnSrc) + " (" + how + ")");
}

static void netEnd(const char *why) {
  if (!netActive) return;
  netActive = false;
  if (rfActive) {                                   // the radio took over: nothing more to send
    mmdvmTxClear();
  } else {
    netSendRecords(true);
    uint8_t net[NXDN_NET_DATA];
    nxdn2dmrControl(net, NXDN_MSG_TX_REL, netNxdnSrc, netNxdnDst, ran());
    toRadio(net);
  }
  B->netCall.reset();
  addLogMessage(String("[NXDN>DMR] Net→RF ended: ") + netCallsign + " (" + String(netRecords) + " frames, " + why + ")");
}

static void onNetPacket(const NetIn &in) {
  const uint8_t *p = in.pkt;
  uint32_t src = ((uint32_t)p[5] << 16) | ((uint32_t)p[6] << 8) | p[7];
  uint32_t dst = ((uint32_t)p[8] << 16) | ((uint32_t)p[9] << 8) | p[10];
  bool group = (p[15] & 0x40) == 0;
  uint8_t type = (p[15] >> 4) & 0x03;              // 0 voice B-F, 1 voice sync (A), 2 data sync
  uint8_t low = p[15] & 0x0F;
  uint32_t stream = ((uint32_t)p[16] << 24) | ((uint32_t)p[17] << 16) | ((uint32_t)p[18] << 8) | p[19];
  if (!group || dst != nxdn2dmrTg) { nxdn2dmrStats.otherTg++; return; }
  if (rfActive) return;                             // the radio talks: a simplex hotspot cannot send
  unsigned long now = millis();
  if (netActive && stream != netStream) {
    if (now - netLastMs < 500) return;              // another stream while this one runs: ignored
    netEnd("new stream");
  }
  if (netActive && in.call[0] && strcmp(netCallsign, in.call) != 0 && netSrcId == src)
    strlcpy(netCallsign, in.call, sizeof(netCallsign));   // the lookup finished during the call
  netLastMs = now;
  if (type == 2) {
    if (low == DMR_DT_VOICE_LC_HEADER) {
      if (!netActive) netStart(src, stream, in.call, "header");
    } else if (low == DMR_DT_TERMINATOR_WITH_LC) {
      netEnd("terminator");
    }
    return;
  }
  if (!netActive) netStart(src, stream, in.call, "late entry");
  nxdn2dmrStats.netBursts++;
  nxdn2dmrStats.ambeErrors += B->down.putBurst(p + 20);
  netSendRecords(false);
}

// ---------------------------------------------------------------------------------------------
// Core hooks
// ---------------------------------------------------------------------------------------------
static bool xImplemented() { return true; }

static void xConfigure(MmdvmConfigInput &in) {      // the modem runs NXDN: the NXDN settings apply
  in.nxdnLevel = nxdnLink.s.txLevel;
  in.nxdnHang = nxdnLink.s.hang;
}

static bool linkedOnLogin = false;                 // linked since the last DMR login
static uint32_t linkedTg = 0;

static void xStart() {
  if (!makeBufs()) {
    setNotice("no memory for the mode");
    addLogMessage("[NXDN>DMR] No memory for the mode's buffers");
    return;
  }
  rfActive = netActive = rfSending = false;
  B->rfCall.reset();
  B->netCall.reset();
  outHead = outCount = 0;
  outStarted = false;
  linkedOnLogin = false;
  linkedTg = 0;
  setNotice("");
  if (netInQ) xQueueReset(netInQ);
  if (netOutQ) xQueueReset(netOutQ);
  if (dmrServerEspNow) setNotice("needs a direct DMR network login (not the ESP-NOW relay mode)");
  else if (!nxdn2dmrTg) setNotice("no talkgroup chosen");
  addLogMessage(String("[NXDN>DMR] Active: NXDN radio (RAN ") + String(ran()) + ") <-> DMR " +
                (nxdn2dmrTg ? "TG " + String(nxdn2dmrTg) : String("(no talkgroup chosen yet)")) + " as DMR ID " +
                String(userDmrId) + ", the radio hears NXDN TG " + String(nxdn2dmrRadioTg()));
}

static void xStop() {
  if (!B) return;
  rfEnd("mode change");
  netEnd("mode change");
  // Bursts still waiting are dropped; the terminator goes out at once so the master closes the stream
  if (outCount) {
    outHead = outCount = 0;
    outPushLc(DMR_DT_TERMINATOR_WITH_LC);
    outStarted = true;
    outLastMs = millis() - BURST_MS;
    outPace(millis());
  }
  dmrRfRxActive = false;
}

static void xLoop(unsigned long now) {
  if (!B) return;
  // RF: 500 ms without a frame (a frame lasts 80 ms) = the radio stopped without a trailer
  if (rfActive && now - rfLastMs > 500) rfEnd("no trailer");
  outPace(now);

  // Network: packets from the DMR task, 3 s of silence ends the call (as C4FM > DMR)
  NetIn in;
  for (int guard = 0; guard < 8 && netInQ && xQueueReceive(netInQ, &in, 0) == pdTRUE; guard++) onNetPacket(in);
  // millis(), not now: onNetPacket() just set netLastMs to a later time (now - netLastMs would wrap)
  if (netActive && millis() - netLastMs > 3000) netEnd("timeout");

  // Link the talkgroup on the network once logged in (and again after each new login or TG change)
  bool connected = dmrLoggedIn && dmrState == DMR_STATE::CONNECTED && !dmrServerEspNow;
  if (!connected) linkedOnLogin = false;
  uint32_t tg = nxdn2dmrTg;
  if (connected && ysf2dmrValidTg(tg) && !rfActive && !netActive && !outCount &&
      (linkWanted || !linkedOnLogin || linkedTg != tg)) {
    linkWanted = false;
    linkedOnLogin = true;
    linkedTg = tg;
    dmrRequestLinkTg(tg);                           // the DMR task sends a short call to the TG (TS2)
    if (!strcmp(notice, "no talkgroup chosen")) setNotice("");
  }
}

static void xOnModemFrame(uint8_t cmd, const uint8_t *data, uint8_t len) {
  if (!B) return;
  if (cmd == CMD_NXDN_DATA) onRfFrame(data, len);
  else if (cmd == CMD_NXDN_LOST) rfEnd("signal lost");
}

static void xStatusHook(String &out) { out += ",\"nxdn2dmr\":" + nxdn2dmrStatusJson(); }

static const MmdvmModeOps NXDN2DMR_OPS = {
  MMDVM_MODE_NXDN2DMR,
  CMD_NXDN_DATA,  // txCmd: the modem runs NXDN
  11,             // status byte with the NXDN space
  2,              // minSpace
  3,              // prebuffer
  NXDN_FRAME_MS,
  xImplemented,
  xConfigure,
  xStart,
  xStop,
  xLoop,
  xOnModemFrame,
  xStatusHook,
};

void nxdn2dmrRegisterMode() {
  loadSettings();                                   // the buffers come with the first xStart()
  mmdvmRegisterMode(&NXDN2DMR_OPS);
}

const char *nxdn2dmrNotice() { return notice; }

String nxdn2dmrStatusJson() {
  const Nxdn2DmrStats &s = nxdn2dmrStats;
  String j = "{\"tg\":" + String(nxdn2dmrTg) + ",\"radio_tg\":" + String(nxdn2dmrRadioTg()) +
             ",\"radio_tg_heard\":" + (radioTg ? "true" : "false") + ",\"dmr_id\":" + String(userDmrId) +
             ",\"ran\":" + String(ran()) + ",\"active\":" + (active() ? "true" : "false") +
             ",\"network\":" + (dmrLoggedIn && dmrState == DMR_STATE::CONNECTED ? "true" : "false") +
             ",\"rf\":" + (rfActive ? "true" : "false") + ",\"net\":" + (netActive ? "true" : "false") +
             ",\"mesh\":" + (dmrServerEspNow ? "true" : "false") +   // DMR from the mesh: no login of its own
             ",\"notice\":\"" + String(notice) + "\"" +
             ",\"rf_calls\":" + String(s.rfCalls) + ",\"net_calls\":" + String(s.netCalls) +
             ",\"rf_frames\":" + String(s.rfRecords) + ",\"rf_bursts\":" + String(s.rfBursts) +
             ",\"net_bursts\":" + String(s.netBursts) + ",\"net_frames\":" + String(s.netRecords) +
             ",\"other_tg\":" + String(s.otherTg) + ",\"queue_drops\":" + String(s.queueDrops) +
             ",\"ambe_errors\":" + String(s.ambeErrors) + ",\"bad_ran\":" + String(s.badRan) + "}";
  return j;
}
