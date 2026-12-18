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
 * mmdvm_dmr2nxdn.cpp - Cross mode DMR > NXDN (see mmdvm_dmr2nxdn.h, MODES.md)
 *
 * Built like DMR > YSF (mmdvm_dmr2ysf.cpp), with the NXDN streams of NXDN > DMR (nxdn2dmr_codec, on
 * fernandofatech's ysf2dmr_codec) and the NXDN mode's reflector side (his NXDN port).
 *
 * Tasks: everything here runs in the mode core task, like the NXDN mode whose network side it uses. The
 * DMR task owns the modem and talks to this bridge through two FreeRTOS queues of DMRD packets:
 *   rfQ:  DMR task -> here (the radio's call)
 *   toRf: here -> DMR task (calls from the reflector, handled like packets from a master)
 * The buffers and queues live in PSRAM and are made when the mode starts the first time: with the mode
 * off it takes no internal RAM.
 */
#include "src/mmdvm/mmdvm_dmr2nxdn.h"
#include "src/mmdvm/mmdvm_mode.h"
#include "src/mmdvm/mmdvm_dmr.h"
#include "src/mmdvm/mmdvm_nxdn.h"
#include "src/mmdvm/nxdn_codec.h"
#include "src/mmdvm/nxdn2dmr_codec.h"
#include "src/mmdvm/dmr_lc.h"
#include "src/mmdvm/dmr_encode.h"
#include "src/system/system_logger.h"
#include "src/system/system_ysfdir.h"      // callsign -> DMR ID (radioid.net), as DMR > YSF
#include <Preferences.h>
#include <esp_heap_caps.h>
#include <new>

extern String userCallsign;
extern uint32_t userDmrId;
extern uint8_t dmrColorCode;

static const uint8_t SLOT = 2;                     // simplex hotspots use TS2
static const uint32_t DEFAULT_RADIO_TG = 9;        // the usual hotspot talkgroup in a radio's RX group list
static const uint16_t NXDN_MAX_ID = 65519;         // above: special IDs; also the default ID (DMR2NXDN DefaultID)

volatile uint32_t dmr2nxdnRadioTg = DEFAULT_RADIO_TG;
static volatile uint16_t savedNxdnId = 0;          // 0 = the default
Dmr2NxdnStats dmr2nxdnStats;
static char notice[72] = "";

static bool active() { return mmdvmActiveMode == MMDVM_MODE_DMR2NXDN; }
static void setNotice(const char *n) { strlcpy(notice, n, sizeof(notice)); }
static uint8_t ran() { return (uint8_t)(nxdnLink.s.code & 0x3F); }

// ---------------------------------------------------------------------------------------------
// Settings (NVS "xmode")
// ---------------------------------------------------------------------------------------------
static void loadSettings() {
  Preferences p;
  if (!p.begin("xmode", true)) return;
  uint32_t tg = p.getULong("dn_tg", DEFAULT_RADIO_TG);
  uint16_t id = p.getUShort("dn_id", 0);
  p.end();
  dmr2nxdnRadioTg = (tg >= 1 && tg <= 16776415) ? tg : DEFAULT_RADIO_TG;
  savedNxdnId = id <= NXDN_MAX_ID ? id : 0;
}

static void saveRadioTg(uint32_t tg) {
  if (tg == dmr2nxdnRadioTg) return;
  dmr2nxdnRadioTg = tg;
  Preferences p;
  if (p.begin("xmode", false)) {
    p.putULong("dn_tg", tg);
    p.end();
  }
  addLogMessage("[DMR>NXDN] The radio hears the reflector on TG " + String(tg) + " now");
}

bool dmr2nxdnSetRadioTg(uint32_t tg) {
  if (tg < 1 || tg > 16776415 || tg == 4000 || tg == 9990) return false;
  saveRadioTg(tg);
  return true;
}

uint16_t dmr2nxdnNxdnId() {
  if (savedNxdnId) return savedNxdnId;
  return userDmrId >= 1 && userDmrId <= NXDN_MAX_ID ? (uint16_t)userDmrId : NXDN_MAX_ID;
}

bool dmr2nxdnSetNxdnId(uint32_t id) {
  if (id > NXDN_MAX_ID) return false;
  savedNxdnId = (uint16_t)id;
  Preferences p;
  if (p.begin("xmode", false)) {
    p.putUShort("dn_id", (uint16_t)id);
    p.end();
  }
  addLogMessage("[DMR>NXDN] NXDN ID " + String(dmr2nxdnNxdnId()) + (id ? "" : " (default)"));
  return true;
}

// ---------------------------------------------------------------------------------------------
// Buffers and queues (PSRAM, made at the first start)
// ---------------------------------------------------------------------------------------------
struct RfIn { uint8_t pkt[55]; };
static const int RF_Q = 24, TO_RF_Q = 32;
struct Bufs {
  Dmr2NxdnDown down;                               // the radio's voice -> NXDN records
  Nxdn2DmrUp up;                                   // the reflector's voice -> DMR bursts
  StaticQueue_t rfCtl, toRfCtl;
  uint8_t rfStore[RF_Q * sizeof(RfIn)];
  uint8_t toRfStore[TO_RF_Q * 55];
};
static Bufs *B = nullptr;
static QueueHandle_t rfQ = nullptr, toRfQ = nullptr;

static bool makeBufs() {
  if (B) return true;
  void *m = heap_caps_calloc(1, sizeof(Bufs), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!m) m = heap_caps_calloc(1, sizeof(Bufs), MALLOC_CAP_8BIT);
  if (!m) return false;
  B = new (m) Bufs();
  rfQ = xQueueCreateStatic(RF_Q, sizeof(RfIn), B->rfStore, &B->rfCtl);
  toRfQ = xQueueCreateStatic(TO_RF_Q, 55, B->toRfStore, &B->toRfCtl);
  return true;
}

void dmr2nxdnFromRf(const uint8_t *pkt) {
  if (!active() || !rfQ) return;
  RfIn in;
  memcpy(in.pkt, pkt, 55);
  if (xQueueSend(rfQ, &in, 0) != pdTRUE) dmr2nxdnStats.queueDrops++;
}

bool dmr2nxdnToRf(uint8_t pkt[55]) {
  return toRfQ && xQueueReceive(toRfQ, pkt, 0) == pdTRUE;
}

static portMUX_TYPE callMux = portMUX_INITIALIZER_UNLOCKED;
static uint16_t netIdShown = 0;                    // read by the DMR task
static char netCallShown[11] = "";

uint16_t dmr2nxdnNetCaller(char out[11]) {
  portENTER_CRITICAL(&callMux);
  uint16_t id = netIdShown;
  memcpy(out, netCallShown, 11);
  portEXIT_CRITICAL(&callMux);
  return id;
}

static void setNetCallShown(uint16_t id, const char *c) {
  portENTER_CRITICAL(&callMux);
  netIdShown = id;
  strlcpy(netCallShown, c ? c : "", sizeof(netCallShown));
  portEXIT_CRITICAL(&callMux);
}

// ---------------------------------------------------------------------------------------------
// Radio (DMR) -> reflector (NXDN)
// ---------------------------------------------------------------------------------------------
static bool rfActive = false;
static uint32_t rfStream = 0;
static uint16_t rfNxdnId = 0, rfNxdnTg = 0;
static unsigned long rfLastMs = 0, rfStartMs = 0;
static uint32_t rfRecords = 0;

static void rfSendRecords(bool flush) {
  uint8_t net[NXDN_NET_DATA];
  while (B->down.nextRecord(net, flush)) {
    nxdnRadioRecord(net);
    rfRecords++;
    dmr2nxdnStats.rfRecords++;
  }
}

static void rfStart(uint32_t src, uint32_t dst, bool group, uint32_t stream, const char *how) {
  rfActive = true;
  rfStream = stream;
  rfStartMs = millis();
  rfRecords = 0;
  rfNxdnId = dmr2nxdnNxdnId();
  rfNxdnTg = nxdnLinkedTg();
  dmr2nxdnStats.rfCalls++;
  if (group && dst != 4000 && dst != 9990) saveRadioTg(dst);   // the reflector comes back on this TG
  B->down.startCall(rfNxdnId, rfNxdnTg, ran());
  nxdnRadioStart(rfNxdnId, rfNxdnTg);
  uint8_t net[NXDN_NET_DATA];
  nxdn2dmrControl(net, NXDN_MSG_VCALL, rfNxdnId, rfNxdnTg, ran());
  nxdnRadioRecord(net);
  addLogMessage(String("[DMR>NXDN] RF→Net: ") + String(src) + " (" + (group ? "TG " : "") + String(dst) + ") → NXDN " +
                (rfNxdnTg ? "TG " + String(rfNxdnTg) : String("(no reflector)")) + " as NXDN ID " + String(rfNxdnId) +
                " (" + how + ")" + (nxdnLink.canSend() ? "" : " - not sent, no reflector linked"));
}

static void rfEnd(const char *why) {
  if (!rfActive) return;
  rfActive = false;
  rfSendRecords(true);
  uint8_t net[NXDN_NET_DATA];
  nxdn2dmrControl(net, NXDN_MSG_TX_REL, rfNxdnId, rfNxdnTg, ran());
  nxdnRadioRecord(net);
  nxdnRadioEnd(why);
  addLogMessage(String("[DMR>NXDN] RF→Net ended: ") + String(rfRecords) + " frames, " +
                String((millis() - rfStartMs) / 100 / 10.0f, 1) + " s, " + why);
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
    if (low == DMR_DT_VOICE_LC_HEADER) { if (!rfActive) rfStart(src, dst, group, stream, "header"); }
    else if (low == DMR_DT_TERMINATOR_WITH_LC) rfEnd("terminator");
    return;                                         // data calls (SMS, GPS) do not go to NXDN
  }
  if (!rfActive) rfStart(src, dst, group, stream, "late entry");
  dmr2nxdnStats.rfBursts++;
  dmr2nxdnStats.ambeErrors += B->down.putBurst(p + 20);
  rfSendRecords(false);
}

// ---------------------------------------------------------------------------------------------
// Reflector (NXDN) -> radio (DMR)
// ---------------------------------------------------------------------------------------------
static bool netActive = false;
static uint16_t netNxdnId = 0;
static char netCall[11];
static uint32_t netSrcId = 0, netDst = 0, netStream = 0;
static uint8_t netSeq = 0;
static uint32_t netRecords = 0;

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
  if (!toRfQ || xQueueSend(toRfQ, p, 0) != pdTRUE) dmr2nxdnStats.queueDrops++;
}

static void toRfLc(uint8_t dataType) {
  uint8_t lc[12], burst[33];
  dmrBuildFullLc(dataType, netSrcId, netDst, true, lc);
  dmrBuildDataBurst(dataType, dmrColorCode, lc, burst);
  toRf(0x20 | dataType, burst);
}

static void netStart(uint16_t nxId) {
  netActive = true;
  netNxdnId = nxId;
  netRecords = 0;
  String call = nxdnCallName(nxId);                 // radioid.net NXDN lookup (the NXDN mode asked for it)
  strlcpy(netCall, call.c_str(), sizeof(netCall));
  uint32_t id = 0;
  if (netCall[0]) {
    id = ysfDmrIdLookup(netCall);                   // the same callsign's DMR ID, when known
    if (!id) ysfNameRequest(netCall);               // for the next call
  }
  netSrcId = id ? id : userDmrId;
  netDst = dmr2nxdnRadioTg;
  netStream = esp_random();
  netSeq = 0;
  setNetCallShown(nxId, netCall);
  dmr2nxdnStats.netCalls++;
  B->up.start(netSrcId, netDst, dmrColorCode);
  for (int i = 0; i < 3; i++) toRfLc(DMR_DT_VOICE_LC_HEADER);
  addLogMessage(String("[DMR>NXDN] Net→RF: NXDN ID ") + String(nxId) + (netCall[0] ? String(" (") + netCall + ")" : String("")) +
                " as DMR ID " + String(netSrcId) + (id ? "" : " (the hotspot's)") + " on TG " + String(netDst));
}

static void netEnd() {
  if (!netActive) return;
  netActive = false;
  uint8_t burst[33], flags;
  while (B->up.nextBurst(burst, flags, true)) { toRf(flags, burst); dmr2nxdnStats.netBursts++; }
  toRfLc(DMR_DT_TERMINATOR_WITH_LC);
  addLogMessage(String("[DMR>NXDN] Net→RF ended: NXDN ID ") + String(netNxdnId) + " (" + String(netRecords) + " frames)");
  setNetCallShown(0, "");
}

// A record from the reflector (the NXDN mode calls this instead of sending it to the modem)
static void onNxdnRecord(const uint8_t *net, uint16_t src) {
  if (!net) { netEnd(); return; }                  // the NXDN mode ended the call
  if (rfActive) return;                             // the radio talks: a simplex hotspot cannot send
  if (!netActive) netStart(src);
  if (!B->up.putNet(net)) return;                   // header / trailer / data: no voice
  netRecords++;
  dmr2nxdnStats.netRecords++;
  uint8_t burst[33], flags;
  while (B->up.nextBurst(burst, flags, false)) { toRf(flags, burst); dmr2nxdnStats.netBursts++; }
}

// ---------------------------------------------------------------------------------------------
// Core hooks
// ---------------------------------------------------------------------------------------------
static bool xImplemented() { return true; }

static void xStart() {
  if (!makeBufs()) {
    setNotice("no memory for the mode");
    addLogMessage("[DMR>NXDN] No memory for the mode's buffers");
    return;
  }
  rfActive = netActive = false;
  setNotice("");
  setNetCallShown(0, "");
  xQueueReset(rfQ);
  xQueueReset(toRfQ);
  nxdnSetRadioOut(onNxdnRecord);
  nxdnNetStart();
  if (!nxdnLinkedTg()) setNotice("no reflector chosen (NXDN page)");
  addLogMessage(String("[DMR>NXDN] Active: DMR radio <-> NXDN ") +
                (nxdnLinkedTg() ? "TG " + String(nxdnLinkedTg()) : String("(no reflector chosen yet)")) +
                " as NXDN ID " + String(dmr2nxdnNxdnId()) + ", the radio hears it on TG " + String(dmr2nxdnRadioTg));
}

static void xStop() {
  if (!B) return;
  rfEnd("mode change");
  nxdnNetStop();                                    // ends a reflector call: onNxdnRecord(nullptr)
  netEnd();
  nxdnSetRadioOut(nullptr);
}

static void xLoop(unsigned long now) {
  if (!B) return;
  RfIn in;
  for (int guard = 0; guard < 8 && xQueueReceive(rfQ, &in, 0) == pdTRUE; guard++) onRfPacket(in);
  // 500 ms without a burst = the radio stopped without a terminator. millis(): onRfPacket just set rfLastMs.
  if (rfActive && millis() - rfLastMs > 500) rfEnd("no terminator");
  nxdnNetLoop(millis());
  if (nxdnLinkedTg() && !strncmp(notice, "no reflector", 12)) setNotice("");
}

static void xStatusHook(String &out) { out += ",\"dmr2nxdn\":" + dmr2nxdnStatusJson(); }

static const MmdvmModeOps DMR2NXDN_OPS = {
  MMDVM_MODE_DMR2NXDN,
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

void dmr2nxdnRegisterMode() {
  loadSettings();                                   // the buffers come with the first xStart()
  mmdvmRegisterMode(&DMR2NXDN_OPS);
}

static String jsonEsc(const char *s) {
  String o;
  for (; *s; s++) {
    if (*s == '"' || *s == '\\') o += '\\';
    if ((uint8_t)*s >= 0x20) o += *s;
  }
  return o;
}

String dmr2nxdnStatusJson() {
  const Dmr2NxdnStats &s = dmr2nxdnStats;
  char call[11];
  uint16_t nid = dmr2nxdnNetCaller(call);
  uint16_t tg = nxdnLinkedTg();
  return String("{\"tg\":") + String(tg) + ",\"host\":\"" + (tg ? jsonEsc(nxdnLink.s.reflHost) : String("")) + "\"" +
         ",\"linked\":" + (nxdnLink.linked() ? "true" : "false") +
         ",\"state\":\"" + tgLinkStateName(nxdnLink.state()) + "\",\"radio_tg\":" + String(dmr2nxdnRadioTg) +
         ",\"nxdn_id\":" + String(dmr2nxdnNxdnId()) + ",\"nxdn_id_set\":" + (savedNxdnId ? "true" : "false") +
         ",\"ran\":" + String(ran()) +
         ",\"active\":" + (active() ? "true" : "false") + ",\"rf\":" + (rfActive ? "true" : "false") +
         ",\"net\":" + (netActive ? "true" : "false") + ",\"net_id\":" + String(nid) +
         ",\"net_call\":\"" + jsonEsc(call) + "\",\"notice\":\"" + jsonEsc(notice) + "\"" +
         ",\"rf_calls\":" + String(s.rfCalls) + ",\"net_calls\":" + String(s.netCalls) +
         ",\"rf_bursts\":" + String(s.rfBursts) + ",\"rf_frames\":" + String(s.rfRecords) +
         ",\"net_frames\":" + String(s.netRecords) + ",\"net_bursts\":" + String(s.netBursts) +
         ",\"ambe_errors\":" + String(s.ambeErrors) + ",\"queue_drops\":" + String(s.queueDrops) + "}";
}
