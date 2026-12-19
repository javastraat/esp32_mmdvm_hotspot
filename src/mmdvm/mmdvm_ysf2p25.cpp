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
 * mmdvm_ysf2p25.cpp - Cross mode C4FM > P25 (see mmdvm_ysf2p25.h, MODES.md)
 *
 * The radio side is C4FM > NXDN's (FICH repair, header, late entry, from fernandofatech's C4FM > DMR), the
 * network side is the P25 mode's reflector (his P25 port) with the bridge as its radio. The flow follows
 * G4KLX's YSF2P25 (MMDVM_CM, GPL): only used as a reference, nothing copied.
 *
 * Everything runs in the mode core task (the modem frames, the P25 network, the hooks). The buffers live in
 * PSRAM and are made when the mode starts the first time: with the mode off it takes no internal RAM.
 */
#include "src/mmdvm/mmdvm_ysf2p25.h"
#include "src/mmdvm/mmdvm_mode.h"
#include "src/mmdvm/mmdvm_dmr.h"            // dmrRfRxActive
#include "src/mmdvm/mmdvm_p25.h"
#include "src/mmdvm/mmdvm_ysf.h"            // ysfSettings (the modem runs YSF)
#include "src/mmdvm/p25_codec.h"
#include "src/mmdvm/ysf_codec.h"
#include "src/mmdvm/ysfp25_codec.h"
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
extern uint32_t userDmrId;

static const uint8_t CMD_YSF_DATA = 0x20;
static const uint8_t CMD_YSF_LOST = 0x21;

Ysf2P25Stats ysf2p25Stats;
static char notice[72] = "";

static bool active() { return mmdvmActiveMode == MMDVM_MODE_YSF2P25; }
static void setNotice(const char *n) { strlcpy(notice, n, sizeof(notice)); }

// ---------------------------------------------------------------------------------------------
// Buffers (PSRAM, made at the first start)
// ---------------------------------------------------------------------------------------------
struct Bufs {
  ImbeToP25 up;                                    // the radio's voice -> LDUs
  ImbeToYsfVw down;                                // the reflector's voice -> VW frames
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
// Radio (C4FM VW) -> reflector (P25)
// ---------------------------------------------------------------------------------------------
static bool rfActive = false;
static bool rfSending = false;                     // this call goes to the reflector (VW)
static bool rfNotVw = false;                       // this transmission is not VW (logged once)
static char rfSrc[11];
static uint32_t rfTg = 0;
static unsigned long rfLastMs = 0, rfStartMs = 0;
static uint32_t rfFrames = 0, rfLdus = 0;
static YsfFich rfLastFich;
static bool rfHaveFich = false;

static void showRfCall(bool fresh) {
  if (fresh) setModeCallRoute(MMDVM_MODE_YSF2P25, rfTg ? "P25 TG " + String(rfTg) : String("P25"), false);
  String name, city, country;
  ysfNameLookup(rfSrc, name, city, country);
  setDmrTxUserInfo(rfSrc, String(userDmrId), name, city, "", country);
}

static void rfSendLdus(bool flush) {
  uint8_t ldu[P25_LDU_BYTES];
  while (B->up.nextLdu(ldu, flush)) {
    p25RadioFrame(ldu, P25_LDU_BYTES);              // the P25 mode starts the call on the first LDU1
    rfLdus++;
    ysf2p25Stats.rfLdus++;
  }
}

// A call the radio makes. vw = false: shown, but nothing goes out (DN / V/D mode 1 / data)
static void rfStart(const char *src, bool vw, const char *how) {
  strlcpy(rfSrc, src && src[0] ? src : userCallsign.c_str(), sizeof(rfSrc));
  rfActive = true;
  rfSending = vw;
  rfNotVw = false;
  rfFrames = rfLdus = 0;
  rfStartMs = millis();
  dmrRfRxActive = true;                             // the P25 mode leaves this flag to its bridge
  rfTg = p25LinkedTg();
  ysf2p25Stats.rfCalls++;
  ysfNameRequest(rfSrc);
  showRfCall(true);
  if (!vw) return;
  P25Lc lc;
  lc.lcf = P25_LCF_GROUP;
  lc.src = userDmrId;
  lc.dst = rfTg ? rfTg : 1;
  B->up.start(lc, p25TxNac());
  addLogMessage(String("[C4FM>P25] RF→Net: ") + rfSrc + " → P25 " +
                (rfTg ? "TG " + String(rfTg) : String("(no reflector)")) + " as DMR ID " + String(userDmrId) +
                " (" + how + ")" + (p25Link.canSend() ? "" : " - not sent, no reflector linked"));
}

static void rfEnd(const char *why) {
  if (!rfActive) return;
  rfActive = false;
  rfHaveFich = false;
  dmrRfRxActive = false;
  if (rfSending) {
    rfSendLdus(true);
    p25RadioEnd(why);                               // the end record to the reflector
    rfSending = false;
  }
  addLogMessage(String("[C4FM>P25] RF→Net ended: ") + rfSrc + " (" + String(rfFrames) + " frames, " +
                String(rfLdus) + " LDUs, " + String((millis() - rfStartMs) / 100 / 10.0f, 1) + " s, " + why + ")");
}

static void rfNotVwFrame(uint8_t dt) {
  ysf2p25Stats.notVw++;
  if (rfNotVw) return;
  rfNotVw = true;
  const char *kind = dt == YSF_DT_VD2 ? "DN (V/D mode 2)" : dt == YSF_DT_VD1 ? "V/D mode 1" : "data";
  addLogMessage(String("[C4FM>P25] The radio sends ") + kind + ", which cannot go to P25 without a vocoder: "
                "set the radio to VW (voice wide, full rate)");
  setNotice("The radio is not in VW: set it to VW (voice wide)");
#if BOARD_HAS_TFT
  tftNotify("C4FM > P25", "The radio is not in VW", "Set the radio to VW", 4000);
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
    ysf2p25Stats.fichRepairs++;
  }
  rfLastMs = millis();
  dmrRfRxActive = true;
  uint8_t fi = fich.fi();
  if (fi == YSF_FI_TEST) return;
  bool vw = fich.dt() == YSF_DT_VOICE_FR;

  if (fi == YSF_FI_HEADER) {
    if (rfActive) rfEnd("new header");
    char src[11] = "", dst[11] = "";
    ysfHeaderCallsigns(frame, src, dst);
    rfStart(src, vw, "header");
    if (!vw) rfNotVwFrame(fich.dt());
    return;
  }

  if (!rfActive) {
    if (fi == YSF_FI_TERMINATOR) return;
    rfStart("", vw, "late entry");                  // VW frames carry no callsign after the header
  }

  rfFrames++;
  if (fi == YSF_FI_COMMS) {
    if (!vw) { rfNotVwFrame(fich.dt()); return; }
    ysf2p25Stats.rfFrames++;
    voiceTapYsf(frame);                              // web player (/player)
    if (rfSending) {                                 // the P25 mode keeps the time limit (no records past it)
      ysfVwGetImbe(frame, fich, B->up.fifo);
      rfSendLdus(false);
    }
    if (rfFrames % 5 == 0) showRfCall(false);
  }
  if (fi == YSF_FI_TERMINATOR) rfEnd("terminator");
}

// ---------------------------------------------------------------------------------------------
// Reflector (P25) -> radio (C4FM VW)
// ---------------------------------------------------------------------------------------------
static bool netActive = false, netEncrypted = false;
static uint32_t netId = 0;
static char netCall[11];
static uint32_t netLdus = 0, netFrames = 0;

static void queueYsf(uint8_t *frame) {
  uint8_t out[1 + YSF_FRAME_BYTES];
  out[0] = 0x00;
  ysfPrepareNetFrame(frame, ysfSettings.lowDev);    // sync, FICH marked as from the internet, as the YSF mode does
  memcpy(out + 1, frame, YSF_FRAME_BYTES);
  mmdvmTxEnqueue(out, sizeof(out));
}

static void netSendFrames(bool flush) {
  uint8_t f[YSF_FRAME_BYTES];
  while (B->down.nextFrame(f, flush)) {
    queueYsf(f);
    netFrames++;
    ysf2p25Stats.netFrames++;
  }
}

static void netStart(uint32_t id) {
  netActive = true;
  netEncrypted = false;
  netId = id;
  netLdus = netFrames = 0;
  String call = p25CallName(id);                    // DMR ID lookup (the P25 mode asked for it)
  strlcpy(netCall, call.length() ? call.c_str() : String(id).c_str(), sizeof(netCall));
  B->down.start();
  ysf2p25Stats.netCalls++;
  uint8_t f[YSF_FRAME_BYTES];
  ysfVwBuildHeader(f, false, netCall);
  queueYsf(f);
  addLogMessage(String("[C4FM>P25] Net→RF: ") + String(id) + " as " + netCall);
}

static void netEnd() {
  if (!netActive) return;
  netActive = false;
  if (rfActive) {                                   // the radio took over: nothing more to send
    mmdvmTxClear();
  } else {
    if (!netEncrypted) netSendFrames(true);
    uint8_t f[YSF_FRAME_BYTES];
    ysfVwBuildHeader(f, true, netCall);             // terminator
    queueYsf(f);
  }
  addLogMessage(String("[C4FM>P25] Net→RF ended: ") + netCall + " (" + String(netLdus) + " LDUs, " +
                String(netFrames) + " YSF frames" + (netEncrypted ? ", encrypted: not sent" : "") + ")");
}

// A frame from the reflector (the P25 mode calls this instead of sending it to the modem)
static void onP25Frame(const uint8_t *frame, int len, uint32_t src) {
  if (!frame) { netEnd(); return; }                // the P25 mode ended the call
  if (rfActive) return;                             // the radio talks: a simplex hotspot cannot send
  if (len != P25_LDU_BYTES) return;                 // header / terminator: the YSF ones come with the call
  if (!netActive) netStart(src);
  uint16_t nac;
  uint8_t duid;
  bool ldu2 = p25NidDecode(frame, p25TxNac(), nac, duid, false) >= 0 && duid == P25_DUID_LDU2;
  uint8_t alg = P25_ALGO_CLEAR;
  if (ldu2) {
    P25Es es;
    if (p25Ldu2Decode(frame, es)) alg = es.algId;
    if (alg != P25_ALGO_CLEAR && !netEncrypted) {
      netEncrypted = true;
      B->down.start();                              // drop the voice: it would only be noise
      setNotice("last P25 caller was encrypted: not sent");
    }
  }
  voiceTapP25Ldu(frame, ldu2, alg);                 // web player (/player)
  netLdus++;
  ysf2p25Stats.netLdus++;
  if (netEncrypted) return;
  if (netCall[0] >= '0' && netCall[0] <= '9') {     // the callsign came in during the call
    String call = p25CallName(src);
    if (call.length()) strlcpy(netCall, call.c_str(), sizeof(netCall));
  }
  p25LduGetImbe(frame, B->down.fifo);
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
    addLogMessage("[C4FM>P25] No memory for the mode's buffers");
    return;
  }
  rfActive = rfSending = netActive = false;
  rfHaveFich = false;
  setNotice("");
  p25SetRadioOut(onP25Frame);
  p25NetStart();
  if (!p25LinkedTg()) setNotice("no reflector chosen (P25 page)");
  addLogMessage(String("[C4FM>P25] Active: C4FM radio in VW <-> P25 ") +
                (p25LinkedTg() ? "TG " + String(p25LinkedTg()) : String("(no reflector chosen yet)")) +
                " as DMR ID " + String(userDmrId));
}

static void xStop() {
  if (!B) return;
  rfEnd("mode change");
  p25NetStop();                                     // ends a reflector call: onP25Frame(nullptr)
  netEnd();
  p25SetRadioOut(nullptr);
  dmrRfRxActive = false;
}

static void xLoop(unsigned long now) {
  if (!B) return;
  // 500 ms without a frame = the radio stopped without a terminator. millis(): a frame may have just set rfLastMs.
  if (rfActive && millis() - rfLastMs > 500) rfEnd("no terminator");
  if (!rfActive && dmrRfRxActive && millis() - rfLastMs > 500) dmrRfRxActive = false;
  p25NetLoop(millis());
  if (p25LinkedTg() && !strncmp(notice, "no reflector", 12)) setNotice("");
}

static void xOnModemFrame(uint8_t cmd, const uint8_t *data, uint8_t len) {
  if (!B) return;
  if (cmd == CMD_YSF_DATA) onRfFrame(data, len);
  else if (cmd == CMD_YSF_LOST) rfEnd("signal lost");
}

static void xStatusHook(String &out) { out += ",\"ysf2p25\":" + ysf2p25StatusJson(); }

static const MmdvmModeOps YSF2P25_OPS = {
  MMDVM_MODE_YSF2P25,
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

void ysf2p25RegisterMode() { mmdvmRegisterMode(&YSF2P25_OPS); }   // the buffers come with the first xStart()

static String jsonEsc(const char *s) {
  String o;
  for (; *s; s++) {
    if (*s == '"' || *s == '\\') o += '\\';
    if ((uint8_t)*s >= 0x20) o += *s;
  }
  return o;
}

String ysf2p25StatusJson() {
  const Ysf2P25Stats &s = ysf2p25Stats;
  uint32_t tg = p25LinkedTg();
  char nac[8];
  snprintf(nac, sizeof(nac), "%03X", p25TxNac());
  return String("{\"tg\":") + String(tg) + ",\"host\":\"" + (tg ? jsonEsc(p25Link.s.reflHost) : String("")) + "\"" +
         ",\"linked\":" + (p25Link.linked() ? "true" : "false") +
         ",\"state\":\"" + tgLinkStateName(p25Link.state()) + "\"" +
         ",\"dmr_id\":" + String(userDmrId) + ",\"nac\":\"" + nac + "\"" +
         ",\"active\":" + (active() ? "true" : "false") + ",\"rf\":" + (rfActive ? "true" : "false") +
         ",\"net\":" + (netActive ? "true" : "false") + ",\"net_id\":" + String(netActive ? netId : 0) +
         ",\"net_call\":\"" + (netActive ? jsonEsc(netCall) : String("")) + "\",\"notice\":\"" + jsonEsc(notice) + "\"" +
         ",\"rf_calls\":" + String(s.rfCalls) + ",\"net_calls\":" + String(s.netCalls) +
         ",\"rf_frames\":" + String(s.rfFrames) + ",\"rf_ldus\":" + String(s.rfLdus) +
         ",\"net_ldus\":" + String(s.netLdus) + ",\"net_frames\":" + String(s.netFrames) +
         ",\"not_vw\":" + String(s.notVw) + ",\"fich_repairs\":" + String(s.fichRepairs) + "}";
}
