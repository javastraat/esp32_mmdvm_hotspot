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
 * mmdvm_ysf2nxdn.cpp - Cross mode C4FM > NXDN (see mmdvm_ysf2nxdn.h, MODES.md)
 *
 * The radio side is fernandofatech's C4FM > DMR (mmdvm_ysf2dmr.cpp, from his CE fork: FICH repair, header,
 * late entry, "not DN"), the network side is DMR > NXDN's (the NXDN mode's reflector with the bridge as its
 * radio). The flow follows G4KLX's YSF2NXDN (MMDVM_CM, GPL): only used as a reference, nothing copied.
 *
 * Everything runs in the mode core task (the modem frames, the NXDN network, the hooks). The buffers live in
 * PSRAM and are made when the mode starts the first time: with the mode off it takes no internal RAM.
 */
#include "src/mmdvm/mmdvm_ysf2nxdn.h"
#include "src/mmdvm/mmdvm_mode.h"
#include "src/mmdvm/mmdvm_dmr.h"            // dmrRfRxActive
#include "src/mmdvm/mmdvm_dmr2nxdn.h"       // the user's NXDN ID (a setting shared with DMR > NXDN)
#include "src/mmdvm/mmdvm_nxdn.h"
#include "src/mmdvm/mmdvm_ysf.h"            // ysfSettings (the modem runs YSF)
#include "src/mmdvm/nxdn_codec.h"
#include "src/mmdvm/nxdn2dmr_codec.h"
#include "src/mmdvm/ysf_codec.h"
#include "src/mmdvm/rf_tot.h"
#include "src/system/system_logger.h"
#include "src/system/system_activity.h"
#include "src/system/system_ysfdir.h"
#include "src/system/voice_tap.h"
#include "src/boards/board.h"
#include <esp_heap_caps.h>
#include <new>
#if BOARD_HAS_TFT
#include "src/display/tft_display.h"
#endif

extern String userCallsign;

static const uint8_t CMD_YSF_DATA = 0x20;
static const uint8_t CMD_YSF_LOST = 0x21;

Ysf2NxdnStats ysf2nxdnStats;
static char notice[72] = "";

static bool active() { return mmdvmActiveMode == MMDVM_MODE_YSF2NXDN; }
static void setNotice(const char *n) { strlcpy(notice, n, sizeof(notice)); }
static uint8_t ran() { return (uint8_t)(nxdnLink.s.code & 0x3F); }

// ---------------------------------------------------------------------------------------------
// Buffers (PSRAM, made at the first start)
// ---------------------------------------------------------------------------------------------
struct Bufs {
  Ysf2NxdnUp up;                                   // the radio's voice -> NXDN records
  Nxdn2YsfDown down;                               // the reflector's voice -> YSF frames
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
// Radio (C4FM DN) -> reflector (NXDN)
// ---------------------------------------------------------------------------------------------
static bool rfActive = false;
static bool rfSending = false;                     // this call goes to the reflector (DN)
static bool rfNotDn = false;                       // this transmission is not V/D mode 2 (logged once)
static char rfSrc[11];
static uint16_t rfNxdnId = 0, rfNxdnTg = 0;
static unsigned long rfLastMs = 0, rfStartMs = 0;
static uint32_t rfFrames = 0, rfRecords = 0;
static YsfFich rfLastFich;
static bool rfHaveFich = false;
static RfTot rfTot;

static void showRfCall(bool fresh) {
  if (fresh) setModeCallRoute(MMDVM_MODE_YSF2NXDN, rfNxdnTg ? "NXDN TG " + String(rfNxdnTg) : String("NXDN"), false);
  String name, city, country;
  ysfNameLookup(rfSrc, name, city, country);
  setDmrTxUserInfo(rfSrc, String(rfNxdnId), name, city, "", country);
}

static void rfSendRecords(bool flush) {
  uint8_t net[NXDN_NET_DATA];
  while (B->up.nextRecord(net, flush)) {
    nxdnRadioRecord(net);
    rfRecords++;
    ysf2nxdnStats.rfRecords++;
  }
}

// A call the radio makes. dn = false: shown, but nothing goes out (VW / V/D mode 1 / data)
static void rfStart(const char *src, bool dn, const char *how) {
  strlcpy(rfSrc, src && src[0] ? src : userCallsign.c_str(), sizeof(rfSrc));
  rfActive = true;
  rfSending = dn;
  rfNotDn = false;
  rfFrames = rfRecords = 0;
  rfStartMs = millis();
  rfTotStart(rfTot, rfStartMs);
  dmrRfRxActive = true;                             // the NXDN mode leaves this flag to its bridge
  rfNxdnId = dmr2nxdnNxdnId();
  rfNxdnTg = nxdnLinkedTg();
  ysf2nxdnStats.rfCalls++;
  ysfNameRequest(rfSrc);
  showRfCall(true);
  if (!dn) return;
  B->up.startCall(rfNxdnId, rfNxdnTg, ran());
  nxdnRadioStart(rfNxdnId, rfNxdnTg);
  uint8_t net[NXDN_NET_DATA];
  nxdn2dmrControl(net, NXDN_MSG_VCALL, rfNxdnId, rfNxdnTg, ran());
  nxdnRadioRecord(net);
  addLogMessage(String("[C4FM>NXDN] RF→Net: ") + rfSrc + " → NXDN " +
                (rfNxdnTg ? "TG " + String(rfNxdnTg) : String("(no reflector)")) + " as NXDN ID " + String(rfNxdnId) +
                " (" + how + ")" + (nxdnLink.canSend() ? "" : " - not sent, no reflector linked"));
}

static void rfEnd(const char *why) {
  if (!rfActive) return;
  rfActive = false;
  rfHaveFich = false;
  dmrRfRxActive = false;
  if (rfSending) {
    rfSendRecords(true);
    uint8_t net[NXDN_NET_DATA];
    nxdn2dmrControl(net, NXDN_MSG_TX_REL, rfNxdnId, rfNxdnTg, ran());
    nxdnRadioRecord(net);
    nxdnRadioEnd(why);
    rfSending = false;
  }
  addLogMessage(String("[C4FM>NXDN] RF→Net ended: ") + rfSrc + " (" + String(rfFrames) + " frames, " +
                String((millis() - rfStartMs) / 100 / 10.0f, 1) + " s, " + why + ")");
}

static void rfNotDnFrame(uint8_t dt) {
  ysf2nxdnStats.notDn++;
  if (rfNotDn) return;
  rfNotDn = true;
  const char *kind = dt == YSF_DT_VOICE_FR ? "voice FR (VW / wide)" : dt == YSF_DT_VD1 ? "V/D mode 1" : "data";
  addLogMessage(String("[C4FM>NXDN] The radio sends ") + kind + ", which cannot go to NXDN without a vocoder: "
                "set the radio to DN (digital narrow, V/D mode 2)");
  setNotice("The radio is not in DN: set it to DN (V/D mode 2)");
#if BOARD_HAS_TFT
  tftNotify("C4FM > NXDN", "The radio is not in DN", "Set the radio to DN", 4000);
#endif
}

static void onRfFrame(const uint8_t *data, uint8_t len) {
  if (len < 1 + YSF_FRAME_BYTES) return;
  uint8_t frame[YSF_FRAME_BYTES];
  memcpy(frame, data + 1, YSF_FRAME_BYTES);         // data[0] = control byte from the modem
  ysfAddSync(frame);
  YsfFich fich;
  if (ysfFichDecode(frame, fich)) {
    rfLastFich = fich;
    rfHaveFich = true;
  } else {
    if (!rfActive || !rfHaveFich) return;           // nothing to repair from
    fich = rfLastFich;                              // next frame of the same superframe
    uint8_t fn = fich.fn() + 1;
    fich.setFn(fn > fich.ft() ? 0 : fn);
    if (fich.fi() == YSF_FI_HEADER) fich.setFi(YSF_FI_COMMS);
    rfLastFich = fich;
    ysf2nxdnStats.fichRepairs++;
  }
  rfLastMs = millis();
  dmrRfRxActive = true;
  uint8_t fi = fich.fi();
  if (fi == YSF_FI_TEST) return;
  bool dn = fich.dt() == YSF_DT_VD2;

  if (fi == YSF_FI_HEADER) {
    if (rfActive) rfEnd("new header");
    char src[11] = "", dst[11] = "";
    ysfHeaderCallsigns(frame, src, dst);
    rfStart(src, dn, "header");
    if (!dn) rfNotDnFrame(fich.dt());
    return;
  }

  if (!rfActive) {
    if (fi == YSF_FI_TERMINATOR) return;
    char src[11] = "";
    if (dn && fich.fn() == 1) {
      uint8_t cs[10];
      if (ysfVd2Decode(frame, cs)) ysfFieldToString(cs, src);
    }
    rfStart(src, dn, "late entry");
  }

  rfFrames++;
  if (fi == YSF_FI_COMMS) {
    if (!dn) { rfNotDnFrame(fich.dt()); return; }
    ysf2nxdnStats.rfFrames++;
    voiceTapYsf(frame);                              // web player (/player)
    if (rfSending && !rfTotPass(rfTot, "C4FM>NXDN")) {   // over the time limit: close the NXDN call now
      uint8_t net[NXDN_NET_DATA];
      nxdn2dmrControl(net, NXDN_MSG_TX_REL, rfNxdnId, rfNxdnTg, ran());
      nxdnRadioRecord(net);
      nxdnRadioEnd("time limit");
      rfSending = false;
    }
    if (rfSending) {
      B->up.putFrame(frame);
      rfSendRecords(false);
    }
    if (rfFrames % 5 == 0) showRfCall(false);
  }
  if (fi == YSF_FI_TERMINATOR) rfEnd("terminator");
}

// ---------------------------------------------------------------------------------------------
// Reflector (NXDN) -> radio (C4FM DN)
// ---------------------------------------------------------------------------------------------
static bool netActive = false;
static uint16_t netNxdnId = 0;
static char netCall[11];
static uint32_t netRecords = 0, netFrames = 0;

static String tgText() { uint16_t tg = nxdnLinkedTg(); return tg ? "NXDN " + String(tg) : String("NXDN"); }

static void queueYsf(const uint8_t *frame) {
  uint8_t out[1 + YSF_FRAME_BYTES];
  out[0] = 0x00;
  memcpy(out + 1, frame, YSF_FRAME_BYTES);
  mmdvmTxEnqueue(out, sizeof(out));
}

static void netSendFrames(bool flush) {
  uint8_t vch[YSF_DN_VOICE_PER_FRAME][YSF_VCH_BYTES], fn;
  while (B->down.nextFrame(vch, fn, flush)) {
    uint8_t f[YSF_FRAME_BYTES];
    ysf2dmrBuildVoice(f, fn, netCall, "ALL", tgText().c_str(), vch, ysfSettings.lowDev);
    queueYsf(f);
    netFrames++;
    ysf2nxdnStats.netFrames++;
  }
}

static void netStart(uint16_t nxId) {
  netActive = true;
  netNxdnId = nxId;
  netRecords = netFrames = 0;
  String call = nxdnCallName(nxId);                 // radioid.net NXDN lookup (the NXDN mode asked for it)
  strlcpy(netCall, call.length() ? call.c_str() : String(nxId).c_str(), sizeof(netCall));
  B->down.start();
  ysf2nxdnStats.netCalls++;
  uint8_t f[YSF_FRAME_BYTES];
  ysf2dmrBuildHeader(f, false, netCall, "ALL", ysfSettings.lowDev);
  queueYsf(f);
  addLogMessage(String("[C4FM>NXDN] Net→RF: NXDN ID ") + String(nxId) + " as " + netCall);
}

static void netEnd() {
  if (!netActive) return;
  netActive = false;
  if (rfActive) {                                   // the radio took over: nothing more to send
    mmdvmTxClear();
  } else {
    netSendFrames(true);
    uint8_t f[YSF_FRAME_BYTES];
    ysf2dmrBuildHeader(f, true, netCall, "ALL", ysfSettings.lowDev);   // terminator
    queueYsf(f);
  }
  addLogMessage(String("[C4FM>NXDN] Net→RF ended: ") + netCall + " (" + String(netRecords) + " NXDN frames, " +
                String(netFrames) + " YSF frames)");
}

// A record from the reflector (the NXDN mode calls this instead of sending it to the modem)
static void onNxdnRecord(const uint8_t *net, uint16_t src) {
  if (!net) { netEnd(); return; }                  // the NXDN mode ended the call
  if (rfActive) return;                             // the radio talks: a simplex hotspot cannot send
  if (!netActive) netStart(src);
  voiceTapNxdn(net);                                // web player (/player)
  if (!B->down.putNet(net)) return;                 // header / trailer / data: no voice
  netRecords++;
  ysf2nxdnStats.netRecords++;
  if (netCall[0] >= '0' && netCall[0] <= '9') {     // the callsign came in during the call
    String call = nxdnCallName(src);
    if (call.length()) strlcpy(netCall, call.c_str(), sizeof(netCall));
  }
  netSendFrames(false);
}

// ---------------------------------------------------------------------------------------------
// Core hooks
// ---------------------------------------------------------------------------------------------
static bool xImplemented() { return true; }

static void xConfigure(MmdvmConfigInput &in) {      // the modem runs YSF: the YSF settings apply
  in.ysfLevel = ysfSettings.txLevel;
  in.ysfHang = ysfSettings.hang;
  in.ysfLowDev = ysfSettings.lowDev;
}

static void xStart() {
  if (!makeBufs()) {
    setNotice("no memory for the mode");
    addLogMessage("[C4FM>NXDN] No memory for the mode's buffers");
    return;
  }
  rfActive = rfSending = netActive = false;
  rfHaveFich = false;
  setNotice("");
  nxdnSetRadioOut(onNxdnRecord);
  nxdnNetStart();
  if (!nxdnLinkedTg()) setNotice("no reflector chosen (NXDN page)");
  addLogMessage(String("[C4FM>NXDN] Active: C4FM radio in DN <-> NXDN ") +
                (nxdnLinkedTg() ? "TG " + String(nxdnLinkedTg()) : String("(no reflector chosen yet)")) +
                " as NXDN ID " + String(dmr2nxdnNxdnId()));
}

static void xStop() {
  if (!B) return;
  rfEnd("mode change");
  nxdnNetStop();                                    // ends a reflector call: onNxdnRecord(nullptr)
  netEnd();
  nxdnSetRadioOut(nullptr);
  dmrRfRxActive = false;
}

static void xLoop(unsigned long now) {
  if (!B) return;
  // 500 ms without a frame = the radio stopped without a terminator. millis(): a frame may have just set rfLastMs.
  if (rfActive && millis() - rfLastMs > 500) rfEnd("no terminator");
  if (!rfActive && dmrRfRxActive && millis() - rfLastMs > 500) dmrRfRxActive = false;
  nxdnNetLoop(millis());
  if (nxdnLinkedTg() && !strncmp(notice, "no reflector", 12)) setNotice("");
}

static void xOnModemFrame(uint8_t cmd, const uint8_t *data, uint8_t len) {
  if (!B) return;
  if (cmd == CMD_YSF_DATA) onRfFrame(data, len);
  else if (cmd == CMD_YSF_LOST) rfEnd("signal lost");
}

static void xStatusHook(String &out) { out += ",\"ysf2nxdn\":" + ysf2nxdnStatusJson(); }

static const MmdvmModeOps YSF2NXDN_OPS = {
  MMDVM_MODE_YSF2NXDN,
  CMD_YSF_DATA,   // txCmd: the modem runs YSF
  9,              // status byte with the YSF space
  2,              // minSpace
  3,              // prebuffer
  YSF_FRAME_MS,
  xImplemented,
  xConfigure,
  xStart,
  xStop,
  xLoop,
  xOnModemFrame,
  xStatusHook,
};

void ysf2nxdnRegisterMode() { mmdvmRegisterMode(&YSF2NXDN_OPS); }   // the buffers come with the first xStart()

static String jsonEsc(const char *s) {
  String o;
  for (; *s; s++) {
    if (*s == '"' || *s == '\\') o += '\\';
    if ((uint8_t)*s >= 0x20) o += *s;
  }
  return o;
}

String ysf2nxdnStatusJson() {
  const Ysf2NxdnStats &s = ysf2nxdnStats;
  uint16_t tg = nxdnLinkedTg();
  return String("{\"tg\":") + String(tg) + ",\"host\":\"" + (tg ? jsonEsc(nxdnLink.s.reflHost) : String("")) + "\"" +
         ",\"linked\":" + (nxdnLink.linked() ? "true" : "false") +
         ",\"state\":\"" + tgLinkStateName(nxdnLink.state()) + "\"" +
         ",\"nxdn_id\":" + String(dmr2nxdnNxdnId()) + ",\"ran\":" + String(ran()) +
         ",\"active\":" + (active() ? "true" : "false") + ",\"rf\":" + (rfActive ? "true" : "false") +
         ",\"net\":" + (netActive ? "true" : "false") + ",\"net_id\":" + String(netActive ? netNxdnId : 0) +
         ",\"net_call\":\"" + (netActive ? jsonEsc(netCall) : String("")) + "\",\"notice\":\"" + jsonEsc(notice) + "\"" +
         ",\"rf_calls\":" + String(s.rfCalls) + ",\"net_calls\":" + String(s.netCalls) +
         ",\"rf_frames\":" + String(s.rfFrames) + ",\"rf_records\":" + String(s.rfRecords) +
         ",\"net_records\":" + String(s.netRecords) + ",\"net_frames\":" + String(s.netFrames) +
         ",\"not_dn\":" + String(s.notDn) + ",\"fich_repairs\":" + String(s.fichRepairs) + "}";
}
