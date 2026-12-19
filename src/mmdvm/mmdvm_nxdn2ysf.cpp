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
 * mmdvm_nxdn2ysf.cpp - Cross mode NXDN > YSF (see mmdvm_nxdn2ysf.h, MODES.md)
 *
 * The radio side is NXDN > DMR's (NxdnRfCall / NxdnNetCall of the NXDN mode, from fernandofatech's CE fork),
 * the network side is DMR > YSF's (the YSF mode's reflector with the bridge as its radio), and the YSF frames
 * are built with his ysf2dmr_codec. G4KLX has no NXDN2YSF; the YSF side follows his YSF2NXDN the other way.
 *
 * Everything runs in the mode core task (the modem frames, the YSF network, the hooks). The buffers live in
 * PSRAM and are made when the mode starts the first time: with the mode off it takes no internal RAM.
 */
#include "src/mmdvm/mmdvm_nxdn2ysf.h"
#include "src/mmdvm/mmdvm_mode.h"
#include "src/mmdvm/mmdvm_dmr.h"            // dmrRfRxActive
#include "src/mmdvm/mmdvm_nxdn.h"           // nxdnLink (the modem runs NXDN: its settings and RAN)
#include "src/mmdvm/mmdvm_ysf.h"
#include "src/mmdvm/nxdn_codec.h"
#include "src/mmdvm/nxdn2dmr_codec.h"
#include "src/mmdvm/ysf_codec.h"
#include "src/system/system_logger.h"
#include "src/system/system_activity.h"
#include "src/system/system_p25nxdndir.h"
#include "src/system/system_ysfdir.h"
#include "src/system/voice_tap.h"
#include <Preferences.h>
#include <esp_heap_caps.h>
#include <new>

extern String userCallsign;

static const uint8_t CMD_NXDN_DATA = 0x40;
static const uint8_t CMD_NXDN_LOST = 0x41;
static const uint16_t NXDN_DEFAULT_ID = 65519;     // YSF callers without an NXDN ID (DMR2NXDN DefaultID)

static volatile uint16_t radioTg = 0;              // the radio's last group talkgroup (0 = not heard yet)
Nxdn2YsfStats nxdn2ysfStats;
static char notice[72] = "";

static bool active() { return mmdvmActiveMode == MMDVM_MODE_NXDN2YSF; }
static void setNotice(const char *n) { strlcpy(notice, n, sizeof(notice)); }
static uint8_t ran() { return (uint8_t)(nxdnLink.s.code & 0x3F); }

// ---------------------------------------------------------------------------------------------
// Settings (NVS "xmode")
// ---------------------------------------------------------------------------------------------
static void loadSettings() {
  Preferences p;
  if (!p.begin("xmode", true)) return;
  radioTg = p.getUShort("ny_rtg", 0);
  p.end();
}

uint16_t nxdn2ysfRadioTg() { return radioTg ? radioTg : 1; }

static void saveRadioTg(uint16_t tg) {
  if (!tg || tg == radioTg) return;
  radioTg = tg;
  Preferences p;
  if (p.begin("xmode", false)) {
    p.putUShort("ny_rtg", tg);
    p.end();
  }
  addLogMessage("[NXDN>YSF] The radio hears the reflector on NXDN TG " + String(tg) + " now");
}

// ---------------------------------------------------------------------------------------------
// Buffers (PSRAM, made at the first start)
// ---------------------------------------------------------------------------------------------
struct Bufs {
  NxdnRfCall rfCall;
  NxdnNetCall netCall;
  Nxdn2YsfDown down;                               // the radio's voice -> YSF frames
  Ysf2NxdnUp up;                                   // the reflector's voice -> NXDN records
};
static Bufs *B = nullptr;

static bool makeBufs() {
  if (B) return true;
  void *m = heap_caps_calloc(1, sizeof(Bufs), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!m) m = heap_caps_calloc(1, sizeof(Bufs), MALLOC_CAP_8BIT);
  if (!m) return false;
  B = new (m) Bufs();
  return true;
}

// ---------------------------------------------------------------------------------------------
// Radio (NXDN) -> reflector (YSF)
// ---------------------------------------------------------------------------------------------
static bool rfActive = false;
static uint16_t rfSrc = 0;
static char rfCallsign[11];
static unsigned long rfLastMs = 0, rfStartMs = 0, lastBadRanLogMs = 0;
static uint32_t rfRecords = 0, rfFrames = 0;

static void rfSendFrames(bool flush) {
  uint8_t vch[YSF_DN_VOICE_PER_FRAME][YSF_VCH_BYTES], fn;
  while (B->down.nextFrame(vch, fn, flush)) {
    uint8_t f[YSF_FRAME_BYTES];
    ysf2dmrBuildVoice(f, fn, rfCallsign, "ALL", "NXDN", vch, false);
    ysfRadioFrame(f);                                // the YSF mode sends it, shows the call and keeps its TX limit
    rfFrames++;
    nxdn2ysfStats.rfFrames++;
  }
}

static void rfStart(const char *how) {
  rfSrc = B->rfCall.src();
  if (B->rfCall.group()) saveRadioTg(B->rfCall.dst());
  rfActive = true;
  rfRecords = rfFrames = 0;
  rfStartMs = millis();
  dmrRfRxActive = true;                             // the YSF mode leaves this flag to its bridge
  nxdn2ysfStats.rfCalls++;
  nxdnNameRequest(rfSrc);                           // radioid.net, from the web server task
  String call = nxdnCallName(rfSrc);                // known from the 2nd call on
  strlcpy(rfCallsign, call.length() ? call.c_str() : userCallsign.c_str(), sizeof(rfCallsign));
  B->down.start();
  uint8_t f[YSF_FRAME_BYTES];
  ysf2dmrBuildHeader(f, false, rfCallsign, "ALL", false);
  ysfRadioFrame(f);
  addLogMessage(String("[NXDN>YSF] RF→Net: NXDN ID ") + String(rfSrc) + " (TG " + String(B->rfCall.dst()) + ") → " +
                (ysfSettings.reflName[0] ? ysfSettings.reflName : "no reflector") + " as " + rfCallsign +
                (call.length() ? "" : " (the hotspot's callsign: ID not looked up yet)") + " (" + how + ")" +
                (ysfLinked() ? "" : " - not sent, no reflector linked"));
}

static void rfEnd(const char *why) {
  if (!rfActive) return;
  rfActive = false;
  dmrRfRxActive = false;
  B->rfCall.reset();
  rfSendFrames(true);
  uint8_t f[YSF_FRAME_BYTES];
  ysf2dmrBuildHeader(f, true, rfCallsign, "ALL", false);   // terminator
  ysfRadioFrame(f);
  addLogMessage(String("[NXDN>YSF] RF→Net ended: ") + String(rfSrc) + " (" + String(rfRecords) + " NXDN frames, " +
                String(rfFrames) + " YSF frames, " + String((millis() - rfStartMs) / 100 / 10.0f, 1) + " s, " + why + ")");
}

static void rfVoice(const uint8_t *net) {
  voiceTapNxdn(net);                               // web player (/player)
  if (!B->down.putNet(net)) return;                 // both halves FACCH1: nothing to send
  rfRecords++;
  nxdn2ysfStats.rfRecords++;
  rfSendFrames(false);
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
      nxdn2ysfStats.badRan++;
      if (now - lastBadRanLogMs > 10000) {
        lastBadRanLogMs = now;
        addLogMessage(String("[NXDN>YSF] Ignored a frame with another RAN (this hotspot uses ") + String(ran()) + ")");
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
// Reflector (YSF) -> radio (NXDN)
// ---------------------------------------------------------------------------------------------
static bool netActive = false, netVoice = false, netNotDn = false;
static char netCall[11];
static uint16_t netNxdnSrc = 0, netNxdnDst = 0;
static uint32_t netFrames = 0, netRecords = 0;
static YsfFich netLastFich;
static bool netHaveFich = false;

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
  while (B->up.nextRecord(net, flush)) {
    toRadio(net);
    netRecords++;
    nxdn2ysfStats.netRecords++;
  }
}

// The voice starts with the first DN frame: a caller in VW / FR is never keyed up on the radio
static void netVoiceStart() {
  netVoice = true;
  uint32_t id = ysfDmrIdLookup(netCall);            // the callsign's DMR ID, when it fits in 16 bits
  netNxdnSrc = id >= 1 && id <= NXDN_DEFAULT_ID ? (uint16_t)id : NXDN_DEFAULT_ID;
  netNxdnDst = nxdn2ysfRadioTg();
  netRecords = 0;
  B->netCall.reset();
  B->up.startCall(netNxdnSrc, netNxdnDst, ran());
  uint8_t net[NXDN_NET_DATA];
  nxdn2dmrControl(net, NXDN_MSG_VCALL, netNxdnSrc, netNxdnDst, ran());
  toRadio(net);
  addLogMessage(String("[NXDN>YSF] Net→RF: ") + netCall + " → NXDN TG " + String(netNxdnDst) + " as ID " +
                String(netNxdnSrc));
}

static void netStart(const char *call) {
  netActive = true;
  netVoice = false;
  netNotDn = false;
  netFrames = 0;
  strlcpy(netCall, call && call[0] ? call : "?", sizeof(netCall));
  nxdn2ysfStats.netCalls++;
}

static void netEnd() {
  if (!netActive) return;
  netActive = false;
  if (netVoice) {
    if (rfActive) {                                 // the radio took over: nothing more to send
      mmdvmTxClear();
    } else {
      netSendRecords(true);
      uint8_t net[NXDN_NET_DATA];
      nxdn2dmrControl(net, NXDN_MSG_TX_REL, netNxdnSrc, netNxdnDst, ran());
      toRadio(net);
    }
    B->netCall.reset();
    addLogMessage(String("[NXDN>YSF] Net→RF ended: ") + netCall + " (" + String(netFrames) + " YSF frames, " +
                  String(netRecords) + " NXDN frames)");
  }
  netVoice = false;
}

static void notDn(uint8_t dt) {
  nxdn2ysfStats.notDn++;
  if (netNotDn) return;
  netNotDn = true;
  const char *kind = dt == YSF_DT_VOICE_FR ? "VW / FR (full rate)" : dt == YSF_DT_VD1 ? "V/D mode 1" : "data";
  addLogMessage(String("[NXDN>YSF] ") + netCall + " sends " + kind + ": cannot go to NXDN without a vocoder (only DN can)");
  snprintf(notice, sizeof(notice), "last caller %s was in %s: not convertible", netCall, kind);
}

// A frame from the reflector (the YSF mode calls this instead of sending it to the modem)
static void onYsfFrame(const uint8_t *frame) {
  if (!frame) { netEnd(); return; }                // the YSF mode ended the call
  if (rfActive) return;                             // the radio talks: a simplex hotspot cannot send
  YsfFich fich;
  if (ysfFichDecode(frame, fich)) { netLastFich = fich; netHaveFich = true; }
  else if (netHaveFich) {
    fich = netLastFich;
    uint8_t fn = fich.fn() + 1;
    fich.setFn(fn > fich.ft() ? 0 : fn);
    if (fich.fi() == YSF_FI_HEADER) fich.setFi(YSF_FI_COMMS);
    netLastFich = fich;
  } else return;
  uint8_t fi = fich.fi();
  if (fi == YSF_FI_TEST) return;
  if (fi == YSF_FI_HEADER) {
    netEnd();
    char src[11] = "", dst[11] = "";
    ysfHeaderCallsigns(frame, src, dst);
    netStart(src);
    return;
  }
  if (fi == YSF_FI_TERMINATOR) { netEnd(); return; }
  if (!netActive) {                                 // late entry: the source comes with frame 1 (DN)
    char src[11] = "";
    if (fich.dt() == YSF_DT_VD2 && fich.fn() == 1) {
      uint8_t cs[10];
      if (ysfVd2Decode(frame, cs)) ysfFieldToString(cs, src);
    }
    netStart(src);
  } else if (!strcmp(netCall, "?") && fich.dt() == YSF_DT_VD2 && fich.fn() == 1) {
    uint8_t cs[10];
    char src[11] = "";
    if (ysfVd2Decode(frame, cs) && ysfFieldToString(cs, src) > 0 && src[0]) strlcpy(netCall, src, sizeof(netCall));
  }
  voiceTapYsf(frame);                               // web player (/player): DN and VW both play
  if (fich.dt() != YSF_DT_VD2) { notDn(fich.dt()); return; }
  if (!netVoice) netVoiceStart();
  netFrames++;
  B->up.putFrame(frame);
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

static void xStart() {
  if (!makeBufs()) {
    setNotice("no memory for the mode");
    addLogMessage("[NXDN>YSF] No memory for the mode's buffers");
    return;
  }
  rfActive = netActive = netVoice = false;
  netHaveFich = false;
  B->rfCall.reset();
  B->netCall.reset();
  setNotice("");
  ysfSetRadioOut(onYsfFrame);
  ysfNetStart(true);
  if (!ysfSettings.reflName[0]) setNotice("no reflector chosen (YSF page)");
  addLogMessage(String("[NXDN>YSF] Active: NXDN radio (RAN ") + String(ran()) + ") <-> " +
                (ysfSettings.reflName[0] ? ysfSettings.reflName : "(no reflector chosen yet)") +
                ", the radio hears it on NXDN TG " + String(nxdn2ysfRadioTg()));
}

static void xStop() {
  if (!B) return;
  rfEnd("mode change");
  ysfNetStop();                                     // ends a reflector call: onYsfFrame(nullptr)
  netEnd();
  ysfSetRadioOut(nullptr);
  dmrRfRxActive = false;
}

static void xLoop(unsigned long now) {
  if (!B) return;
  // 500 ms without a frame (a frame lasts 80 ms) = the radio stopped without a trailer. millis(): a frame may
  // have just set rfLastMs.
  if (rfActive && millis() - rfLastMs > 500) rfEnd("no trailer");
  ysfNetLoop(millis());
  if (ysfSettings.reflName[0] && !strncmp(notice, "no reflector", 12)) setNotice("");
}

static void xOnModemFrame(uint8_t cmd, const uint8_t *data, uint8_t len) {
  if (!B) return;
  if (cmd == CMD_NXDN_DATA) onRfFrame(data, len);
  else if (cmd == CMD_NXDN_LOST) rfEnd("signal lost");
}

static void xStatusHook(String &out) { out += ",\"nxdn2ysf\":" + nxdn2ysfStatusJson(); }

static const MmdvmModeOps NXDN2YSF_OPS = {
  MMDVM_MODE_NXDN2YSF,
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

void nxdn2ysfRegisterMode() {
  loadSettings();                                   // the buffers come with the first xStart()
  mmdvmRegisterMode(&NXDN2YSF_OPS);
}

static String jsonEsc(const char *s) {
  String o;
  for (; *s; s++) {
    if (*s == '"' || *s == '\\') o += '\\';
    if ((uint8_t)*s >= 0x20) o += *s;
  }
  return o;
}

String nxdn2ysfStatusJson() {
  const Nxdn2YsfStats &s = nxdn2ysfStats;
  return String("{\"reflector\":\"") + jsonEsc(ysfSettings.reflName) + "\",\"linked\":" + (ysfLinked() ? "true" : "false") +
         ",\"state\":\"" + ysfLinkStateName(ysfLinkState()) + "\",\"radio_tg\":" + String(nxdn2ysfRadioTg()) +
         ",\"radio_tg_heard\":" + (radioTg ? "true" : "false") + ",\"ran\":" + String(ran()) +
         ",\"active\":" + (active() ? "true" : "false") + ",\"rf\":" + (rfActive ? "true" : "false") +
         ",\"net\":" + (netVoice ? "true" : "false") + ",\"net_call\":\"" + (netVoice ? jsonEsc(netCall) : String("")) + "\"" +
         ",\"notice\":\"" + jsonEsc(notice) + "\"" +
         ",\"rf_calls\":" + String(s.rfCalls) + ",\"net_calls\":" + String(s.netCalls) +
         ",\"rf_records\":" + String(s.rfRecords) + ",\"rf_frames\":" + String(s.rfFrames) +
         ",\"net_frames\":" + String(s.netFrames) + ",\"net_records\":" + String(s.netRecords) +
         ",\"not_dn\":" + String(s.notDn) + ",\"bad_ran\":" + String(s.badRan) + "}";
}
