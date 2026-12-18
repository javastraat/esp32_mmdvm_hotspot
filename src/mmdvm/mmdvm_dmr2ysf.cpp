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
 * mmdvm_dmr2ysf.cpp - Cross mode DMR > YSF (see mmdvm_dmr2ysf.h, MODES.md)
 *
 * Built as the mirror of fernandofatech's C4FM > DMR (mmdvm_ysf2dmr.cpp in his CE fork) and with his
 * AMBE+2 streams (ysf2dmr_codec: Dmr2YsfDown for the radio's voice, Ysf2DmrUp for the reflector's).
 *
 * Tasks: everything here runs in the mode core task, like the YSF mode whose network side it uses. The
 * DMR task owns the modem and talks to this bridge through two FreeRTOS queues of DMRD packets:
 *   rfQ:  DMR task -> here (the radio's call, with its callsign)
 *   toRf: here -> DMR task (calls from the reflector, handled like packets from a master)
 */
#include "src/mmdvm/mmdvm_dmr2ysf.h"
#include "src/mmdvm/mmdvm_mode.h"
#include "src/mmdvm/mmdvm_dmr.h"
#include "src/mmdvm/mmdvm_ysf.h"
#include "src/mmdvm/ysf_codec.h"
#include "src/mmdvm/ysf2dmr_codec.h"
#include "src/mmdvm/dmr_lc.h"
#include "src/mmdvm/dmr_encode.h"
#include "src/system/system_logger.h"
#include "src/system/system_ysfdir.h"
#include <Preferences.h>

extern String userCallsign;
extern uint32_t userDmrId;
extern uint8_t dmrColorCode;

static const uint8_t SLOT = 2;                     // simplex hotspots use TS2
static const uint32_t DEFAULT_RADIO_TG = 9;        // the usual hotspot talkgroup in a radio's RX group list

volatile uint32_t dmr2ysfRadioTg = DEFAULT_RADIO_TG;
Dmr2YsfStats dmr2ysfStats;
static char notice[72] = "";

static bool active() { return mmdvmActiveMode == MMDVM_MODE_DMR2YSF; }
static void setNotice(const char *n) { strlcpy(notice, n, sizeof(notice)); }

static void loadSettings() {
  Preferences p;
  if (!p.begin("xmode", true)) return;
  uint32_t tg = p.getULong("d_tg", DEFAULT_RADIO_TG);
  p.end();
  dmr2ysfRadioTg = (tg >= 1 && tg <= 16776415) ? tg : DEFAULT_RADIO_TG;
}

static void saveRadioTg(uint32_t tg) {
  if (tg == dmr2ysfRadioTg) return;
  dmr2ysfRadioTg = tg;
  Preferences p;
  if (p.begin("xmode", false)) {
    p.putULong("d_tg", tg);
    p.end();
  }
  addLogMessage("[DMR>YSF] The radio hears the reflector on TG " + String(tg) + " now");
}

bool dmr2ysfSetRadioTg(uint32_t tg) {
  if (tg < 1 || tg > 16776415 || tg == 4000 || tg == 9990) return false;
  saveRadioTg(tg);
  return true;
}

// ---------------------------------------------------------------------------------------------
// Queues between this mode (core task) and the DMR task
// ---------------------------------------------------------------------------------------------
struct RfIn { uint8_t pkt[55]; char call[11]; };
static QueueHandle_t rfQ = nullptr, toRfQ = nullptr;

void dmr2ysfFromRf(const uint8_t *pkt, const char *callsign) {
  if (!active() || !rfQ) return;
  RfIn in;
  memcpy(in.pkt, pkt, 55);
  strlcpy(in.call, callsign ? callsign : "", sizeof(in.call));
  if (xQueueSend(rfQ, &in, 0) != pdTRUE) dmr2ysfStats.queueDrops++;
}

bool dmr2ysfToRf(uint8_t pkt[55]) {
  return toRfQ && xQueueReceive(toRfQ, pkt, 0) == pdTRUE;
}

static portMUX_TYPE callMux = portMUX_INITIALIZER_UNLOCKED;
static char netCallShown[11] = "";                 // read by the DMR task

void dmr2ysfNetCaller(char out[11]) {
  portENTER_CRITICAL(&callMux);
  memcpy(out, netCallShown, 11);
  portEXIT_CRITICAL(&callMux);
}

static void setNetCallShown(const char *c) {
  portENTER_CRITICAL(&callMux);
  strlcpy(netCallShown, c ? c : "", sizeof(netCallShown));
  portEXIT_CRITICAL(&callMux);
}

// ---------------------------------------------------------------------------------------------
// Radio (DMR) -> reflector (YSF)
// ---------------------------------------------------------------------------------------------
static bool rfActive = false;
static uint32_t rfStream = 0;
static char rfCall[11];
static unsigned long rfLastMs = 0, rfStartMs = 0;
static uint32_t rfFrames = 0;
static Dmr2YsfDown down;

static void inject(const uint8_t *frame) { ysfRadioFrame(frame); }

static void rfSendFrames(bool flush) {
  uint8_t vch[YSF_DN_VOICE_PER_FRAME][YSF_VCH_BYTES], fn;
  while (down.nextFrame(vch, fn, flush)) {
    uint8_t f[YSF_FRAME_BYTES];
    ysf2dmrBuildVoice(f, fn, rfCall, "ALL", "DMR", vch, false);
    inject(f);
    rfFrames++;
    dmr2ysfStats.rfFrames++;
  }
}

static void rfStart(uint32_t src, uint32_t dst, bool group, uint32_t stream, const char *call, const char *how) {
  rfActive = true;
  rfStream = stream;
  strlcpy(rfCall, call && call[0] ? call : userCallsign.c_str(), sizeof(rfCall));
  rfStartMs = millis();
  rfFrames = 0;
  down.start();
  dmr2ysfStats.rfCalls++;
  if (group && dst != 4000 && dst != 9990) saveRadioTg(dst);   // the reflector comes back on this TG
  uint8_t f[YSF_FRAME_BYTES];
  ysf2dmrBuildHeader(f, false, rfCall, "ALL", false);
  inject(f);
  addLogMessage(String("[DMR>YSF] RF→Net: ") + rfCall + " (" + String(src) + ", " + (group ? "TG " : "") + String(dst) +
                ") → " + (ysfSettings.reflName[0] ? ysfSettings.reflName : "no reflector") + " (" + how + ")" +
                (ysfLinked() ? "" : " - not sent, no reflector linked"));
}

static void rfEnd(const char *why) {
  if (!rfActive) return;
  rfActive = false;
  rfSendFrames(true);
  uint8_t f[YSF_FRAME_BYTES];
  ysf2dmrBuildHeader(f, true, rfCall, "ALL", false);   // terminator
  inject(f);
  addLogMessage(String("[DMR>YSF] RF→Net ended: ") + rfCall + " (" + String(rfFrames) + " frames, " +
                String((millis() - rfStartMs) / 100 / 10.0f, 1) + " s, " + why + ")");
}

static void onRfPacket(const RfIn &in) {
  const uint8_t *p = in.pkt;
  uint32_t src = ((uint32_t)p[5] << 16) | ((uint32_t)p[6] << 8) | p[7];
  uint32_t dst = ((uint32_t)p[8] << 16) | ((uint32_t)p[9] << 8) | p[10];
  bool group = (p[15] & 0x40) == 0;
  uint8_t type = (p[15] >> 4) & 0x03;              // 0 voice B-F, 1 voice sync (A), 2 data sync
  uint8_t low = p[15] & 0x0F;
  uint32_t stream = ((uint32_t)p[16] << 24) | ((uint32_t)p[17] << 16) | ((uint32_t)p[18] << 8) | p[19];
  rfLastMs = millis();
  if (rfActive && stream != rfStream) rfEnd("new stream");
  if (type == 2) {
    if (low == DMR_DT_VOICE_LC_HEADER) { if (!rfActive) rfStart(src, dst, group, stream, in.call, "header"); }
    else if (low == DMR_DT_TERMINATOR_WITH_LC) rfEnd("terminator");
    return;                                         // data calls (SMS, GPS) do not go to YSF
  }
  if (!rfActive) rfStart(src, dst, group, stream, in.call, "late entry");
  dmr2ysfStats.rfBursts++;
  dmr2ysfStats.ambeErrors += down.putBurst(p + 20);
  rfSendFrames(false);
}

// ---------------------------------------------------------------------------------------------
// Reflector (YSF) -> radio (DMR)
// ---------------------------------------------------------------------------------------------
static bool netActive = false, netVoice = false, netNotDn = false;
static char netCall[11];
static uint32_t netSrcId = 0, netDst = 0, netStream = 0;
static uint8_t netSeq = 0;
static uint32_t netFrames = 0;
static Ysf2DmrUp up;

static void toRf(uint8_t flags, const uint8_t *burst) {
  uint8_t p[55];
  memcpy(p, "DMRD", 4);
  p[4] = netSeq++;
  p[5] = netSrcId >> 16; p[6] = netSrcId >> 8; p[7] = netSrcId;
  p[8] = netDst >> 16; p[9] = netDst >> 8; p[10] = netDst;
  memset(p + 11, 0, 4);
  p[15] = (SLOT == 2 ? 0x80 : 0x00) | flags;       // group call (bit 6 = 0)
  p[16] = netStream >> 24; p[17] = netStream >> 16; p[18] = netStream >> 8; p[19] = netStream;
  memcpy(p + 20, burst, 33);
  p[53] = 0; p[54] = 0;
  if (!toRfQ || xQueueSend(toRfQ, p, 0) != pdTRUE) dmr2ysfStats.queueDrops++;
}

static void toRfLc(uint8_t dataType) {
  uint8_t lc[12], burst[33];
  dmrBuildFullLc(dataType, netSrcId, netDst, true, lc);
  dmrBuildDataBurst(dataType, dmrColorCode, lc, burst);
  toRf(0x20 | dataType, burst);
}

// The voice starts with the first DN frame: a caller in VW / FR is never keyed up on the radio
static void netVoiceStart() {
  netVoice = true;
  uint32_t id = ysfDmrIdLookup(netCall);            // known when radioid.net answered (2nd call on)
  netSrcId = id ? id : userDmrId;
  netDst = dmr2ysfRadioTg;
  netStream = esp_random();
  netSeq = 0;
  up.start(netSrcId, netDst, dmrColorCode);
  for (int i = 0; i < 3; i++) toRfLc(DMR_DT_VOICE_LC_HEADER);
  addLogMessage(String("[DMR>YSF] Net→RF: ") + netCall + " as DMR ID " + String(netSrcId) +
                (id ? "" : " (the hotspot's: callsign not looked up yet)") + " on TG " + String(netDst));
}

static void netStart(const char *call) {
  netActive = true;
  netVoice = false;
  netNotDn = false;
  netFrames = 0;
  strlcpy(netCall, call && call[0] ? call : "?", sizeof(netCall));
  setNetCallShown(netCall);
  dmr2ysfStats.netCalls++;
}

static void netEnd() {
  if (!netActive) return;
  netActive = false;
  if (netVoice) {
    uint8_t burst[33], flags;
    while (up.nextBurst(burst, flags, true)) { toRf(flags, burst); dmr2ysfStats.netBursts++; }
    toRfLc(DMR_DT_TERMINATOR_WITH_LC);
    addLogMessage(String("[DMR>YSF] Net→RF ended: ") + netCall + " (" + String(netFrames) + " frames)");
  }
  netVoice = false;
  setNetCallShown("");
}

static void notDn(uint8_t dt) {
  dmr2ysfStats.notDn++;
  if (netNotDn) return;
  netNotDn = true;
  const char *kind = dt == YSF_DT_VOICE_FR ? "VW / FR (full rate)" : dt == YSF_DT_VD1 ? "V/D mode 1" : "data";
  addLogMessage(String("[DMR>YSF] ") + netCall + " sends " + kind + ": cannot go to DMR without a vocoder (only DN can)");
  snprintf(notice, sizeof(notice), "last caller %s was in %s: not convertible", netCall, kind);
}

static YsfFich netLastFich;
static bool netHaveFich = false;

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
    if (ysfVd2Decode(frame, cs) && ysfFieldToString(cs, src) > 0 && src[0]) {
      strlcpy(netCall, src, sizeof(netCall));
      setNetCallShown(netCall);
    }
  }
  if (fich.dt() != YSF_DT_VD2) { notDn(fich.dt()); return; }
  if (!netVoice) netVoiceStart();
  netFrames++;
  dmr2ysfStats.netFrames++;
  up.putFrame(frame);
  uint8_t burst[33], flags;
  while (up.nextBurst(burst, flags, false)) { toRf(flags, burst); dmr2ysfStats.netBursts++; }
}

// ---------------------------------------------------------------------------------------------
// Core hooks
// ---------------------------------------------------------------------------------------------
static bool xImplemented() { return true; }

static void xStart() {
  rfActive = netActive = netVoice = false;
  netHaveFich = false;
  setNotice("");
  setNetCallShown("");
  if (rfQ) xQueueReset(rfQ);
  if (toRfQ) xQueueReset(toRfQ);
  ysfSetRadioOut(onYsfFrame);
  ysfNetStart(true);
  if (!ysfSettings.reflName[0]) setNotice("no reflector chosen (YSF page)");
  addLogMessage(String("[DMR>YSF] Active: DMR radio <-> ") +
                (ysfSettings.reflName[0] ? ysfSettings.reflName : "(no reflector chosen yet)") +
                ", the radio hears it on TG " + String(dmr2ysfRadioTg));
}

static void xStop() {
  rfEnd("mode change");
  ysfNetStop();                                     // ends a reflector call: onYsfFrame(nullptr)
  netEnd();
  ysfSetRadioOut(nullptr);
}

static void xLoop(unsigned long now) {
  RfIn in;
  for (int guard = 0; guard < 8 && rfQ && xQueueReceive(rfQ, &in, 0) == pdTRUE; guard++) onRfPacket(in);
  // 500 ms without a burst = the radio stopped without a terminator. millis(): onRfPacket just set rfLastMs.
  if (rfActive && millis() - rfLastMs > 500) rfEnd("no terminator");
  ysfNetLoop(millis());
  if (notice[0] == 'n' && ysfSettings.reflName[0] && !strncmp(notice, "no reflector", 12)) setNotice("");
}

static void xStatusHook(String &out) { out += ",\"dmr2ysf\":" + dmr2ysfStatusJson(); }

static const MmdvmModeOps DMR2YSF_OPS = {
  MMDVM_MODE_DMR2YSF,
  0,              // txCmd: unused, the DMR task owns the modem
  0,              // spaceIndex
  0,              // minSpace
  0,              // prebuffer
  60,             // frameMs
  xImplemented,
  nullptr,        // configure: the modem runs DMR with the DMR settings
  xStart,
  xStop,
  xLoop,
  nullptr,        // onModemFrame: the DMR task reads the modem
  xStatusHook,
};

void dmr2ysfRegisterMode() {
  loadSettings();
  if (!rfQ) rfQ = xQueueCreate(24, sizeof(RfIn));
  if (!toRfQ) toRfQ = xQueueCreate(32, 55);
  mmdvmRegisterMode(&DMR2YSF_OPS);
}

static String jsonEsc(const char *s) {
  String o;
  for (; *s; s++) {
    if (*s == '"' || *s == '\\') o += '\\';
    if ((uint8_t)*s >= 0x20) o += *s;
  }
  return o;
}

String dmr2ysfStatusJson() {
  const Dmr2YsfStats &s = dmr2ysfStats;
  char call[11];
  dmr2ysfNetCaller(call);
  return String("{\"reflector\":\"") + jsonEsc(ysfSettings.reflName) + "\",\"linked\":" + (ysfLinked() ? "true" : "false") +
         ",\"state\":\"" + ysfLinkStateName(ysfLinkState()) + "\",\"radio_tg\":" + String(dmr2ysfRadioTg) +
         ",\"active\":" + (active() ? "true" : "false") + ",\"rf\":" + (rfActive ? "true" : "false") +
         ",\"net\":" + (netVoice ? "true" : "false") + ",\"net_call\":\"" + jsonEsc(call) + "\"" +
         ",\"notice\":\"" + jsonEsc(notice) + "\"" +
         ",\"rf_calls\":" + String(s.rfCalls) + ",\"net_calls\":" + String(s.netCalls) +
         ",\"rf_bursts\":" + String(s.rfBursts) + ",\"rf_frames\":" + String(s.rfFrames) +
         ",\"net_frames\":" + String(s.netFrames) + ",\"net_bursts\":" + String(s.netBursts) +
         ",\"not_dn\":" + String(s.notDn) + ",\"ambe_errors\":" + String(s.ambeErrors) +
         ",\"queue_drops\":" + String(s.queueDrops) + "}";
}
