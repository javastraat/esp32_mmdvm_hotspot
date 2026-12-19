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
 * mmdvm_p252ysf.cpp - Cross mode P25 > YSF (see mmdvm_p252ysf.h, MODES.md)
 *
 * The radio side reads the frames as the P25 mode does (fernandofatech's P25 port: NID, link control, encryption
 * sync), the network side is NXDN > YSF's (the YSF mode's reflector with the bridge as its radio). The flow
 * follows G4KLX's P252DMR / YSF2P25 (MMDVM_CM, GPL): only used as a reference, nothing copied.
 *
 * Everything runs in the mode core task (the modem frames, the YSF network, the hooks). The buffers live in
 * PSRAM and are made when the mode starts the first time: with the mode off it takes no internal RAM.
 */
#include "src/mmdvm/mmdvm_p252ysf.h"
#include "src/mmdvm/mmdvm_mode.h"
#include "src/mmdvm/mmdvm_dmr.h"            // dmrRfRxActive, dmrQueueUserLookup
#include "src/mmdvm/mmdvm_p25.h"            // p25Link (the modem runs P25: its settings and NAC)
#include "src/mmdvm/mmdvm_ysf.h"
#include "src/mmdvm/p25_codec.h"
#include "src/mmdvm/ysf_codec.h"
#include "src/mmdvm/ysfp25_codec.h"
#include "src/system/system_logger.h"
#include "src/system/system_activity.h"
#include "src/system/system_ysfdir.h"
#include "src/system/voice_tap.h"
#include <Preferences.h>
#include <esp_heap_caps.h>
#include <new>

extern String userCallsign;
extern uint32_t userDmrId;

static const uint8_t CMD_P25_HDR = 0x30;
static const uint8_t CMD_P25_LDU = 0x31;
static const uint8_t CMD_P25_LOST = 0x32;

static volatile uint32_t radioTg = 0;              // the radio's last group talkgroup (0 = not heard yet)
P252YsfStats p252ysfStats;
static char notice[72] = "";

static bool active() { return mmdvmActiveMode == MMDVM_MODE_P252YSF; }
static void setNotice(const char *n) { strlcpy(notice, n, sizeof(notice)); }
static uint16_t rxNac() { return p25Link.s.code & 0xFFF; }
static uint16_t txNac() { uint16_t n = rxNac(); return n == P25_NAC_ANY ? P25_DEFAULT_NAC : n; }

// ---------------------------------------------------------------------------------------------
// Settings (NVS "xmode")
// ---------------------------------------------------------------------------------------------
static void loadSettings() {
  Preferences p;
  if (!p.begin("xmode", true)) return;
  radioTg = p.getUInt("py_rtg", 0);
  p.end();
}

uint32_t p252ysfRadioTg() { return radioTg ? radioTg : 1; }

static void saveRadioTg(uint32_t tg) {
  if (!tg || tg == radioTg) return;
  radioTg = tg;
  Preferences p;
  if (p.begin("xmode", false)) {
    p.putUInt("py_rtg", tg);
    p.end();
  }
  addLogMessage("[P25>YSF] The radio hears the reflector on P25 TG " + String(tg) + " now");
}

// ---------------------------------------------------------------------------------------------
// Buffers (PSRAM, made at the first start)
// ---------------------------------------------------------------------------------------------
struct Bufs {
  ImbeToYsfVw down;                                // the radio's voice -> VW frames
  ImbeToP25 up;                                    // the reflector's voice -> LDUs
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
// Radio (P25) -> reflector (YSF)
// ---------------------------------------------------------------------------------------------
static bool rfActive = false;
static int8_t rfClear = 0;                         // 1 = clear voice, -1 = encrypted, 0 = not known yet
static bool rfOpen = false;                        // the YSF header went out
static P25Lc rfLc;
static uint8_t rfAlg = P25_ALGO_CLEAR;
static char rfCallsign[11];
static unsigned long rfLastMs = 0, rfStartMs = 0, lastFullNidMs = 0, lastBadNacLogMs = 0;
static uint32_t rfLdus = 0, rfFrames = 0;

static void rfSendFrames(bool flush) {
  uint8_t f[YSF_FRAME_BYTES];
  while (B->down.nextFrame(f, flush)) {
    ysfRadioFrame(f);                                // the YSF mode sends it, shows the call and keeps its TX limit
    rfFrames++;
    p252ysfStats.rfFrames++;
  }
}

static void rfStart(const char *how) {
  if (rfLc.lcf == P25_LCF_GROUP) saveRadioTg(rfLc.dst);
  rfActive = true;
  rfClear = 0;
  rfOpen = false;
  rfAlg = P25_ALGO_CLEAR;
  rfLdus = rfFrames = 0;
  rfStartMs = millis();
  dmrRfRxActive = true;                             // the YSF mode leaves this flag to its bridge
  p252ysfStats.rfCalls++;
  String call = p25CallName(rfLc.src);              // DMR ID lookup
  if (!call.length()) dmrQueueUserLookup(rfLc.src);
  strlcpy(rfCallsign, call.length() ? call.c_str() : userCallsign.c_str(), sizeof(rfCallsign));
  B->down.start();
  addLogMessage(String("[P25>YSF] RF→Net: ") + String(rfLc.src) + " (TG " + String(rfLc.dst) + ") → " +
                (ysfSettings.reflName[0] ? ysfSettings.reflName : "no reflector") + " as " + rfCallsign +
                (call.length() ? "" : " (the hotspot's callsign: ID not looked up yet)") + " (" + how + ")" +
                (ysfLinked() ? "" : " - not sent, no reflector linked"));
}

// The voice is clear: the YSF call starts (header, then the voice waiting in the FIFO)
static void rfGoClear() {
  rfClear = 1;
  if (rfOpen) return;
  rfOpen = true;
  uint8_t f[YSF_FRAME_BYTES];
  ysfVwBuildHeader(f, false, rfCallsign);
  ysfRadioFrame(f);
  rfSendFrames(false);
}

static void rfEnd(const char *why) {
  if (!rfActive) return;
  rfActive = false;
  dmrRfRxActive = false;
  if (rfClear == 0 && rfLdus) rfGoClear();          // never saw an LDU2: a short over, sent as clear
  if (rfOpen) {
    rfSendFrames(true);
    uint8_t f[YSF_FRAME_BYTES];
    ysfVwBuildHeader(f, true, rfCallsign);          // terminator
    ysfRadioFrame(f);
  }
  addLogMessage(String("[P25>YSF] RF→Net ended: ") + String(rfLc.src) + " (" + String(rfLdus) + " LDUs, " +
                String(rfFrames) + " YSF frames, " + String((millis() - rfStartMs) / 100 / 10.0f, 1) + " s, " + why +
                (rfClear < 0 ? ", encrypted: not sent" : "") + ")");
}

static void rfEncrypted() {
  rfClear = -1;
  B->down.fifo.clear();
  p252ysfStats.encrypted++;
  char b[64];
  snprintf(b, sizeof(b), "[P25>YSF] %u is encrypted (algorithm %02X): not sent", (unsigned)rfLc.src, rfAlg);
  addLogMessage(b);
  setNotice("The radio sends encrypted: not sent to YSF");
}

static void rfVoice(const uint8_t *frame, bool ldu2) {
  voiceTapP25Ldu(frame, ldu2, rfAlg);               // web player (/player)
  rfLdus++;
  p252ysfStats.rfLdus++;
  if (rfClear < 0) return;
  p25LduGetImbe(frame, B->down.fifo);
  if (rfClear > 0) rfSendFrames(false);
}

static void onRfFrame(const uint8_t *data, uint8_t len) {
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
  if (p25NidDecode(frame, rxNac(), nac, duid, full) < 0) return;
  if (rxNac() != P25_NAC_ANY && nac != rxNac()) {
    p252ysfStats.badNac++;
    if (now - lastBadNacLogMs > 10000) {
      lastBadNacLogMs = now;
      char b[80];
      snprintf(b, sizeof(b), "[P25>YSF] Ignored a frame with NAC %03X (this hotspot uses %03X)", nac, rxNac());
      addLogMessage(b);
      setNotice("The radio uses another NAC than the P25 page");
    }
    return;
  }
  rfLastMs = now;
  dmrRfRxActive = true;
  switch (duid) {
    case P25_DUID_HDU:
      if (flen >= P25_HDR_BYTES && !rfActive) {
        P25Es es;
        uint8_t mf;
        uint16_t tg;
        if (p25HdrDecode(frame, es, mf, tg)) { rfLc.dst = tg; rfLc.mfId = mf; rfAlg = es.algId; }
      }
      break;
    case P25_DUID_LDU1: {
      if (flen < P25_LDU_BYTES) break;
      P25Lc lc;
      if (p25Ldu1Decode(frame, lc)) {
        if (!rfActive) {
          uint8_t alg = rfAlg;                      // from a header just before
          rfLc = lc;
          rfStart("LDU1");
          rfAlg = alg;
          if (alg != P25_ALGO_CLEAR) rfEncrypted();
        } else {
          rfLc.src = lc.src;
        }
      } else if (!rfActive) break;                  // no source yet: wait for a clean LDU1
      rfVoice(frame, false);
      if (rfLdus % 3 == 0 && rfClear >= 0) {        // the callsign came in during the call
        String call = p25CallName(rfLc.src);
        if (call.length()) strlcpy(rfCallsign, call.c_str(), sizeof(rfCallsign));
      }
      break;
    }
    case P25_DUID_LDU2: {
      if (!rfActive || flen < P25_LDU_BYTES) break;
      P25Es es;
      if (p25Ldu2Decode(frame, es) && rfClear == 0) {
        rfAlg = es.algId;
        if (es.algId == P25_ALGO_CLEAR) rfGoClear(); else rfEncrypted();
      }
      rfVoice(frame, true);
      break;
    }
    case P25_DUID_TDU:
    case P25_DUID_TDULC:
      rfEnd("terminator");
      rfAlg = P25_ALGO_CLEAR;
      break;
    default:
      break;                                        // TSDU / PDU: not handled
  }
}

// ---------------------------------------------------------------------------------------------
// Reflector (YSF) -> radio (P25)
// ---------------------------------------------------------------------------------------------
static bool netActive = false, netVoice = false, netNotVw = false;
static char netCall[11];
static uint32_t netP25Src = 0, netP25Dst = 0;
static uint32_t netFrames = 0, netLdus = 0;
static YsfFich netLastFich;
static bool netHaveFich = false;

static void queueFrame(const uint8_t *frame, int len) {
  uint8_t out[1 + P25_LDU_BYTES];
  out[0] = 0x00;
  memcpy(out + 1, frame, len);
  mmdvmTxEnqueue(out, (uint8_t)(1 + len));
}

static void netSendLdus(bool flush) {
  uint8_t ldu[P25_LDU_BYTES];
  while (B->up.nextLdu(ldu, flush)) {
    queueFrame(ldu, P25_LDU_BYTES);
    netLdus++;
    p252ysfStats.netLdus++;
  }
}

// The voice starts with the first VW frame: a caller in DN is never keyed up on the radio
static void netVoiceStart() {
  netVoice = true;
  uint32_t id = ysfDmrIdLookup(netCall);            // the callsign's DMR ID
  netP25Src = id ? id : userDmrId;
  netP25Dst = p252ysfRadioTg();
  netLdus = 0;
  P25Lc lc;
  lc.lcf = P25_LCF_GROUP;
  lc.src = netP25Src;
  lc.dst = netP25Dst;
  B->up.start(lc, txNac());
  uint8_t hdu[P25_HDR_BYTES];
  p25BuildHdu(hdu, lc, txNac());
  queueFrame(hdu, P25_HDR_BYTES);
  addLogMessage(String("[P25>YSF] Net→RF: ") + netCall + " → P25 TG " + String(netP25Dst) + " as ID " +
                String(netP25Src));
}

static void netStart(const char *call) {
  netActive = true;
  netVoice = false;
  netNotVw = false;
  netFrames = 0;
  strlcpy(netCall, call && call[0] ? call : "?", sizeof(netCall));
  p252ysfStats.netCalls++;
}

static void netEnd() {
  if (!netActive) return;
  netActive = false;
  if (netVoice) {
    if (rfActive) {                                 // the radio took over: nothing more to send
      mmdvmTxClear();
    } else {
      netSendLdus(true);
      uint8_t tdu[P25_TERM_BYTES];
      p25BuildTdu(tdu, txNac());
      queueFrame(tdu, P25_TERM_BYTES);
    }
    addLogMessage(String("[P25>YSF] Net→RF ended: ") + netCall + " (" + String(netFrames) + " YSF frames, " +
                  String(netLdus) + " LDUs)");
  }
  netVoice = false;
}

static void notVw(uint8_t dt) {
  p252ysfStats.notVw++;
  if (netNotVw) return;
  netNotVw = true;
  const char *kind = dt == YSF_DT_VD2 ? "DN (V/D mode 2)" : dt == YSF_DT_VD1 ? "V/D mode 1" : "data";
  addLogMessage(String("[P25>YSF] ") + netCall + " sends " + kind + ": cannot go to P25 without a vocoder (only VW can)");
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
  if (!netActive) netStart("");                     // late entry: VW frames carry no callsign
  voiceTapYsf(frame);                               // web player (/player): DN and VW both play
  if (fich.dt() != YSF_DT_VOICE_FR) { notVw(fich.dt()); return; }
  if (!netVoice) netVoiceStart();
  netFrames++;
  p252ysfStats.netFrames++;
  ysfVwGetImbe(frame, fich, B->up.fifo);
  netSendLdus(false);
}

// ---------------------------------------------------------------------------------------------
// Core hooks
// ---------------------------------------------------------------------------------------------
static bool xImplemented() { return true; }

static void xConfigure(MmdvmConfigInput &in) {      // the modem runs P25: the P25 settings apply
  in.p25Level = p25Link.s.txLevel;
  in.p25Hang = p25Link.s.hang;
}

static void xStart() {
  if (!makeBufs()) {
    setNotice("no memory for the mode");
    addLogMessage("[P25>YSF] No memory for the mode's buffers");
    return;
  }
  rfActive = netActive = netVoice = false;
  netHaveFich = false;
  rfAlg = P25_ALGO_CLEAR;
  setNotice("");
  ysfSetRadioOut(onYsfFrame);
  ysfNetStart(true);
  if (!ysfSettings.reflName[0]) setNotice("no reflector chosen (YSF page)");
  char nac[8];
  snprintf(nac, sizeof(nac), "%03X", rxNac());
  addLogMessage(String("[P25>YSF] Active: P25 radio (NAC ") + nac + ") <-> " +
                (ysfSettings.reflName[0] ? ysfSettings.reflName : "(no reflector chosen yet)") +
                ", the radio hears it on P25 TG " + String(p252ysfRadioTg()));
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
  // 1 s without a frame (an LDU lasts 180 ms) = the radio stopped without a terminator. millis(): a frame may
  // have just set rfLastMs.
  if (rfActive && millis() - rfLastMs > 1000) rfEnd("no terminator");
  if (!rfActive && dmrRfRxActive && millis() - rfLastMs > 1000) dmrRfRxActive = false;
  ysfNetLoop(millis());
  if (ysfSettings.reflName[0] && !strncmp(notice, "no reflector", 12)) setNotice("");
}

static void xOnModemFrame(uint8_t cmd, const uint8_t *data, uint8_t len) {
  if (!B) return;
  if (cmd == CMD_P25_HDR || cmd == CMD_P25_LDU) onRfFrame(data, len);
  else if (cmd == CMD_P25_LOST) rfEnd("signal lost");
}

static void xStatusHook(String &out) { out += ",\"p252ysf\":" + p252ysfStatusJson(); }

static const MmdvmModeOps P252YSF_OPS = {
  MMDVM_MODE_P252YSF,
  CMD_P25_LDU,    // txCmd: the modem runs P25 (header, LDU and terminator on the same queue)
  10,             // status byte with the P25 space (LDUs)
  1,              // minSpace
  2,              // prebuffer
  P25_LDU_MS,
  xImplemented,
  xConfigure,
  xStart,
  xStop,
  xLoop,
  xOnModemFrame,
  xStatusHook,
};

void p252ysfRegisterMode() {
  loadSettings();                                   // the buffers come with the first xStart()
  mmdvmRegisterMode(&P252YSF_OPS);
}

static String jsonEsc(const char *s) {
  String o;
  for (; *s; s++) {
    if (*s == '"' || *s == '\\') o += '\\';
    if ((uint8_t)*s >= 0x20) o += *s;
  }
  return o;
}

String p252ysfStatusJson() {
  const P252YsfStats &s = p252ysfStats;
  char nac[8];
  snprintf(nac, sizeof(nac), "%03X", rxNac());
  return String("{\"reflector\":\"") + jsonEsc(ysfSettings.reflName) + "\",\"linked\":" + (ysfLinked() ? "true" : "false") +
         ",\"state\":\"" + ysfLinkStateName(ysfLinkState()) + "\",\"radio_tg\":" + String(p252ysfRadioTg()) +
         ",\"radio_tg_heard\":" + (radioTg ? "true" : "false") + ",\"nac\":\"" + nac + "\"" +
         ",\"active\":" + (active() ? "true" : "false") + ",\"rf\":" + (rfActive ? "true" : "false") +
         ",\"net\":" + (netVoice ? "true" : "false") + ",\"net_call\":\"" + (netVoice ? jsonEsc(netCall) : String("")) + "\"" +
         ",\"notice\":\"" + jsonEsc(notice) + "\"" +
         ",\"rf_calls\":" + String(s.rfCalls) + ",\"net_calls\":" + String(s.netCalls) +
         ",\"rf_ldus\":" + String(s.rfLdus) + ",\"rf_frames\":" + String(s.rfFrames) +
         ",\"net_frames\":" + String(s.netFrames) + ",\"net_ldus\":" + String(s.netLdus) +
         ",\"not_vw\":" + String(s.notVw) + ",\"bad_nac\":" + String(s.badNac) + ",\"encrypted\":" + String(s.encrypted) + "}";
}
