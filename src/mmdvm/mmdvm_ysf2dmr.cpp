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
 * mmdvm_ysf2dmr.cpp - Cross mode C4FM > DMR (see mmdvm_ysf2dmr.h, MODES.md)
 *
 * Written by Fernando (fernandofatech) for his CE fork (5637ebf, fixes up to 9414ad6), ported here with
 * thanks. Changes for this firmware: the talkgroup is linked with dmrRequestLinkTg() after each new DMR
 * login, the web player hears both directions (voice_tap), no screen translations.
 *
 * The flow follows G4KLX / CA6JAU YSF2DMR (MMDVM_CM, GPL-2.0-or-later): DMR voice LC header three times
 * at the start, speech re-encoded frame by frame, the last superframe filled with silence before the
 * terminator, and on the way back a YSF header, V/D mode 2 frames FN 0-6 and a YSF terminator. The code
 * is written for this firmware (mode core hooks, the DMR task's login); nothing was copied from it.
 *
 * Tasks: the hooks run in the mode core task. The DMR task owns the UDP socket of the DMR login, so the
 * two talk through two FreeRTOS queues of DMRD packets:
 *   netIn:  DMR task -> here (group calls to the talkgroup, with the caller's callsign when known)
 *   netOut: here -> DMR task (one packet per 60 ms, paced here, like a radio)
 */
#include "src/mmdvm/mmdvm_ysf2dmr.h"
#include "src/mmdvm/mmdvm_mode.h"
#include "src/mmdvm/mmdvm_dmr.h"
#include "src/mmdvm/mmdvm_ysf.h"
#include "src/mmdvm/ysf_codec.h"
#include "src/mmdvm/ysf2dmr_codec.h"
#include "src/mmdvm/dmr_lc.h"
#include "src/mmdvm/dmr_encode.h"
#include "src/system/system_logger.h"
#include "src/system/system_activity.h"
#include "src/system/system_ysfdir.h"
#include "src/system/voice_tap.h"
#include "src/boards/board.h"
#include <Preferences.h>
#if BOARD_HAS_TFT
#include "src/display/tft_display.h"
#endif

extern String userCallsign;
extern uint32_t userDmrId;
extern uint8_t dmrColorCode;
extern bool dmrServerEspNow;

static const uint8_t CMD_YSF_DATA = 0x20;
static const uint8_t CMD_YSF_LOST = 0x21;
static const uint8_t SLOT = 2;                     // simplex hotspots use TS2
static const unsigned long BURST_MS = 60;

volatile uint32_t ysf2dmrTg = 0;
Ysf2DmrStats ysf2dmrStats;
static char notice[64] = "";

// ---------------------------------------------------------------------------------------------
// Settings (NVS "xmode")
// ---------------------------------------------------------------------------------------------
static void loadSettings() {
  Preferences p;
  if (!p.begin("xmode", true)) return;
  uint32_t tg = p.getULong("x_tg", 0);
  p.end();
  ysf2dmrTg = ysf2dmrValidTg(tg) ? tg : 0;
}

static volatile bool linkWanted = false;           // link the TG on the network (core task does it)

bool ysf2dmrSetTg(uint32_t tg, const char *from) {
  if (!ysf2dmrValidTg(tg)) return false;
  bool changed = tg != ysf2dmrTg;
  ysf2dmrTg = tg;
  Preferences p;
  if (p.begin("xmode", false)) {
    p.putULong("x_tg", tg);
    p.end();
  }
  addLogMessage("[C4FM>DMR] Talkgroup " + String(tg) + (changed ? "" : " (again)") + " (" + (from ? from : "?") + ")");
  linkWanted = true;
  return true;
}

// ---------------------------------------------------------------------------------------------
// Queues between this mode (core task) and the DMR task
// ---------------------------------------------------------------------------------------------
struct NetIn { uint8_t pkt[55]; char call[11]; };
static QueueHandle_t netInQ = nullptr, netOutQ = nullptr;

static bool active() { return mmdvmActiveMode == MMDVM_MODE_YSF2DMR; }

bool ysf2dmrFromNetwork(const uint8_t *pkt, const char *callsign) {
  if (!active() || !netInQ) return false;
  NetIn in;
  memcpy(in.pkt, pkt, 55);
  strlcpy(in.call, callsign ? callsign : "", sizeof(in.call));
  if (xQueueSend(netInQ, &in, 0) != pdTRUE) { ysf2dmrStats.queueDrops++; return false; }
  return true;
}

bool ysf2dmrToNetwork(uint8_t pkt[55]) {
  return netOutQ && xQueueReceive(netOutQ, pkt, 0) == pdTRUE;
}

// ---------------------------------------------------------------------------------------------
// RF -> network
// ---------------------------------------------------------------------------------------------
struct OutBurst { uint8_t flags; uint8_t burst[33]; uint32_t stream, dst; };   // stream and TG of its call
static const int OUT_CAP = 40;                     // 2.4 s of bursts
static OutBurst outRing[OUT_CAP];
static int outHead = 0, outCount = 0;
static bool outStarted = false;
static unsigned long outLastMs = 0;
static uint32_t outStream = 0, outDst = 0;        // the call being built
static uint32_t outSentStream = 0;                 // the call being paced out
static uint8_t outSeq = 0;

static volatile bool rfActive = false;
static bool rfSending = false;                     // this call goes to the network
static bool rfNotDn = false;                       // this transmission is not V/D mode 2 (logged once)
static char rfSrc[11];
static unsigned long rfLastMs = 0, rfStartMs = 0;
static uint32_t rfFrames = 0;
static YsfFich rfLastFich;
static bool rfHaveFich = false;
static Ysf2DmrUp up;

bool ysf2dmrRfBusy() { return rfActive; }

static void outPush(uint8_t flags, const uint8_t *burst) {
  if (outCount == OUT_CAP) { ysf2dmrStats.queueDrops++; return; }
  OutBurst &o = outRing[(outHead + outCount) % OUT_CAP];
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

// One burst per 60 ms to the DMR task, after a small prebuffer (YSF frames come every 100 ms with 5
// speech frames, bursts leave every 60 ms with 3: two waiting bursts absorb the difference)
static void outPace(unsigned long now) {
  if (!outCount) { outStarted = false; return; }
  if (!outStarted) {
    if (outCount < 5 && rfActive) return;          // 3 headers + 2 voice bursts
    outStarted = true;
    outLastMs = now - BURST_MS;
  }
  if (now - outLastMs < BURST_MS) return;
  outLastMs = (now - outLastMs > 2 * BURST_MS) ? now : outLastMs + BURST_MS;
  const OutBurst &o = outRing[outHead];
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
  if (netOutQ && xQueueSend(netOutQ, p, 0) != pdTRUE) ysf2dmrStats.queueDrops++;
  outHead = (outHead + 1) % OUT_CAP;
  outCount--;
}

static RfTot rfTot;

static void showRfCall(bool fresh) {
  if (fresh) setModeCallRoute(MMDVM_MODE_YSF2DMR, ysf2dmrTg ? "TG " + String(ysf2dmrTg) : String("-"), false);
  String name, city, country;
  ysfNameLookup(rfSrc, name, city, country);
  setDmrTxUserInfo(rfSrc, String(userDmrId), name, city, "", country);
}

static void setNotice(const char *n) { strlcpy(notice, n, sizeof(notice)); }

static void rfStart(const char *src, const char *how) {
  strlcpy(rfSrc, src && src[0] ? src : userCallsign.c_str(), sizeof(rfSrc));
  rfActive = true;
  rfNotDn = false;
  rfFrames = 0;
  rfStartMs = millis();
  rfTotStart(rfTot, rfStartMs);
  dmrRfRxActive = true;
  ysf2dmrStats.rfCalls++;
  ysfNameRequest(rfSrc);
  showRfCall(true);
  uint32_t tg = ysf2dmrTg;
  const char *why = nullptr;
  if (!ysf2dmrValidTg(tg)) why = "no talkgroup chosen";
  else if (dmrServerEspNow) why = "ESP-NOW relay mode has no DMR network login";
  else if (!dmrLoggedIn || dmrState != DMR_STATE::CONNECTED) why = "DMR network not connected";
  rfSending = why == nullptr;
  if (rfSending) {
    setNotice("");
    outDst = tg;
    outStream = esp_random();
    up.start(userDmrId, tg, dmrColorCode);
    for (int i = 0; i < 3; i++) outPushLc(DMR_DT_VOICE_LC_HEADER);
  } else {
    setNotice(why);
  }
  addLogMessage(String("[C4FM>DMR] RF→Net: ") + rfSrc + " → TG " + String(tg) + " as DMR ID " + String(userDmrId) +
                " (" + how + ")" + (why ? String(" - not sent: ") + why : String("")));
}

static void rfEnd(const char *why) {
  if (!rfActive) return;
  rfActive = false;
  rfHaveFich = false;
  dmrRfRxActive = false;
  if (rfSending) {
    uint8_t burst[33], flags;
    while (up.nextBurst(burst, flags, true)) { outPush(flags, burst); ysf2dmrStats.rfBursts++; }
    outPushLc(DMR_DT_TERMINATOR_WITH_LC);
    rfSending = false;
  }
  addLogMessage(String("[C4FM>DMR] RF→Net ended: ") + rfSrc + " (" + String(rfFrames) + " frames, " +
                String((millis() - rfStartMs) / 100 / 10.0f, 1) + " s, " + why + ")");
}

static void rfNotDnFrame(uint8_t dt) {
  ysf2dmrStats.notDn++;
  if (rfNotDn) return;
  rfNotDn = true;
  const char *kind = dt == YSF_DT_VOICE_FR ? "voice FR (VW / wide)" : dt == YSF_DT_VD1 ? "V/D mode 1" : "data";
  addLogMessage(String("[C4FM>DMR] The radio sends ") + kind + ", which cannot go to DMR without a vocoder: "
                "set the radio to DN (digital narrow, V/D mode 2)");
  setNotice("The radio is not in DN: set it to DN (V/D mode 2)");
#if BOARD_HAS_TFT
  tftNotify("C4FM > DMR", "The radio is not in DN", "Set the radio to DN", 4000);
#endif
}

static void onRfFrame(const uint8_t *data, uint8_t len) {
  if (len < 1 + YSF_FRAME_BYTES) return;
  uint8_t frame[YSF_FRAME_BYTES];
  memcpy(frame, data + 1, YSF_FRAME_BYTES);
  ysfAddSync(frame);
  YsfFich fich;
  if (ysfFichDecode(frame, fich)) {
    rfLastFich = fich;
    rfHaveFich = true;
  } else {
    if (!rfActive || !rfHaveFich) return;          // nothing to repair from
    fich = rfLastFich;                              // next frame of the same superframe
    uint8_t fn = fich.fn() + 1;
    fich.setFn(fn > fich.ft() ? 0 : fn);
    if (fich.fi() == YSF_FI_HEADER) fich.setFi(YSF_FI_COMMS);
    rfLastFich = fich;
    ysf2dmrStats.fichRepairs++;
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
    if (!dn) {                                      // still on the screen, but nothing goes out
      strlcpy(rfSrc, src[0] ? src : userCallsign.c_str(), sizeof(rfSrc));
      rfActive = true;
      rfSending = false;
      rfNotDn = false;
      rfFrames = 0;
      rfStartMs = millis();
      showRfCall(true);
      rfNotDnFrame(fich.dt());
      return;
    }
    rfStart(src, "header");
    return;
  }

  if (!rfActive) {
    if (fi == YSF_FI_TERMINATOR) return;
    if (!dn) {
      rfActive = true;                              // late entry of a call we cannot convert
      rfSending = false;
      rfNotDn = false;
      rfFrames = 0;
      rfStartMs = millis();
      strlcpy(rfSrc, userCallsign.c_str(), sizeof(rfSrc));
      rfNotDnFrame(fich.dt());
      return;
    }
    char src[11] = "";
    if (fich.fn() == 1) {
      uint8_t cs[10];
      if (ysfVd2Decode(frame, cs)) ysfFieldToString(cs, src);
    }
    rfStart(src, "late entry");
  }

  rfFrames++;
  if (fi == YSF_FI_COMMS) {
    if (!dn) { rfNotDnFrame(fich.dt()); return; }
    ysf2dmrStats.rfFrames++;
    voiceTapYsf(frame);                              // web player (/player)
    if (rfSending && !rfTotPass(rfTot, "C4FM>DMR")) {   // over the time limit: close the DMR call now
      outPushLc(DMR_DT_TERMINATOR_WITH_LC);
      rfSending = false;
    }
    if (rfSending) {
      up.putFrame(frame);
      uint8_t burst[33], flags;
      while (up.nextBurst(burst, flags, false)) { outPush(flags, burst); ysf2dmrStats.rfBursts++; }
    }
    if (rfFrames % 5 == 0) showRfCall(false);
  }
  if (fi == YSF_FI_TERMINATOR) rfEnd("terminator");
}

// ---------------------------------------------------------------------------------------------
// Network -> RF
// ---------------------------------------------------------------------------------------------
static bool netActive = false;
static uint32_t netStream = 0, netSrcId = 0;
static char netCall[11];
static unsigned long netLastMs = 0, netStartMs = 0;
static uint32_t netYsfFrames = 0;
static Dmr2YsfDown down;

static String tgText() { return "TG " + String(ysf2dmrTg); }

static void queueYsf(const uint8_t *frame) {
  uint8_t out[1 + YSF_FRAME_BYTES];
  out[0] = 0x00;
  memcpy(out + 1, frame, YSF_FRAME_BYTES);
  mmdvmTxEnqueue(out, sizeof(out));
}

static void netSendFrames(bool flush) {
  uint8_t vch[YSF_DN_VOICE_PER_FRAME][YSF_VCH_BYTES], fn;
  while (down.nextFrame(vch, fn, flush)) {
    uint8_t f[YSF_FRAME_BYTES];
    ysf2dmrBuildVoice(f, fn, netCall, "", tgText().c_str(), vch, ysfSettings.lowDev);
    queueYsf(f);
    netYsfFrames++;
    ysf2dmrStats.netFrames++;
  }
}

static void netStart(uint32_t src, uint32_t stream, const char *call, const char *how) {
  netActive = true;
  netStream = stream;
  netSrcId = src;
  strlcpy(netCall, call && call[0] ? call : String(src).c_str(), sizeof(netCall));
  netStartMs = millis();
  netYsfFrames = 0;
  down.start();
  ysf2dmrStats.netCalls++;
  uint8_t f[YSF_FRAME_BYTES];
  ysf2dmrBuildHeader(f, false, netCall, "", ysfSettings.lowDev);
  queueYsf(f);
  addLogMessage(String("[C4FM>DMR] Net→RF: ") + netCall + " (" + String(src) + ") on TG " + String(ysf2dmrTg) + " (" + how + ")");
}

static void netEnd(const char *why) {
  if (!netActive) return;
  netActive = false;
  if (rfActive) {                                   // the radio took over: nothing more to send
    mmdvmTxClear();
  } else {
    netSendFrames(true);
    uint8_t f[YSF_FRAME_BYTES];
    ysf2dmrBuildHeader(f, true, netCall, "", ysfSettings.lowDev);
    queueYsf(f);
  }
  addLogMessage(String("[C4FM>DMR] Net→RF ended: ") + netCall + " (" + String(netYsfFrames) + " frames, " + why + ")");
}

static void onNetPacket(const NetIn &in) {
  const uint8_t *p = in.pkt;
  uint32_t src = ((uint32_t)p[5] << 16) | ((uint32_t)p[6] << 8) | p[7];
  uint32_t dst = ((uint32_t)p[8] << 16) | ((uint32_t)p[9] << 8) | p[10];
  bool group = (p[15] & 0x40) == 0;
  uint8_t type = (p[15] >> 4) & 0x03;              // 0 voice B-F, 1 voice sync (A), 2 data sync
  uint8_t low = p[15] & 0x0F;
  uint32_t stream = ((uint32_t)p[16] << 24) | ((uint32_t)p[17] << 16) | ((uint32_t)p[18] << 8) | p[19];
  if (!group || dst != ysf2dmrTg) { ysf2dmrStats.otherTg++; return; }
  if (rfActive) return;                             // the radio talks: a simplex hotspot cannot send
  unsigned long now = millis();
  if (netActive && stream != netStream) {
    if (now - netLastMs < 500) return;              // another stream while this one runs: ignored
    netEnd("new stream");
  }
  if (netActive && in.call[0] && strcmp(netCall, in.call) != 0 && netSrcId == src)
    strlcpy(netCall, in.call, sizeof(netCall));    // the lookup finished during the call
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
  ysf2dmrStats.netBursts++;
  ysf2dmrStats.ambeErrors += down.putBurst(p + 20);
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

static bool linkedOnLogin = false;                 // linked since the last DMR login
static uint32_t linkedTg = 0;

static void xStart() {
  rfActive = netActive = rfSending = false;
  outHead = outCount = 0;
  outStarted = false;
  linkedOnLogin = false;
  linkedTg = 0;
  setNotice("");
  if (netInQ) xQueueReset(netInQ);
  if (netOutQ) xQueueReset(netOutQ);
  if (dmrServerEspNow) setNotice("needs a direct DMR network login (not the ESP-NOW relay mode)");
  else if (!ysf2dmrTg) setNotice("no talkgroup chosen");
  addLogMessage(String("[C4FM>DMR] Active: C4FM radio in DN <-> DMR ") +
                (ysf2dmrTg ? "TG " + String(ysf2dmrTg) : String("(no talkgroup chosen yet)")) + " as DMR ID " + String(userDmrId));
}

static void xStop() {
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
  // RF: 500 ms without a frame = the radio stopped without a terminator
  if (rfActive && now - rfLastMs > 500) rfEnd("no terminator");
  if (!rfActive && dmrRfRxActive && now - rfLastMs > 500) dmrRfRxActive = false;
  outPace(now);

  // Network: packets from the DMR task, 3 s of silence ends the call. BrandMeister sometimes holds the
  // packets of a distant station for more than a second; 1 s cut one call into many (same as P25/NXDN).
  NetIn in;
  for (int guard = 0; guard < 8 && netInQ && xQueueReceive(netInQ, &in, 0) == pdTRUE; guard++) onNetPacket(in);
  // millis(), not now: onNetPacket() just set netLastMs to a later time, and now - netLastMs would wrap
  // around and end the call after every packet (the P25/NXDN bug PD2EMC found, edb7074)
  if (netActive && millis() - netLastMs > 3000) netEnd("timeout");

  // Link the talkgroup on the network once logged in (and again after each new login or TG change)
  bool connected = dmrLoggedIn && dmrState == DMR_STATE::CONNECTED && !dmrServerEspNow;
  if (!connected) linkedOnLogin = false;            // a new login links the talkgroup again
  uint32_t tg = ysf2dmrTg;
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
  if (cmd == CMD_YSF_DATA) onRfFrame(data, len);
  else if (cmd == CMD_YSF_LOST) rfEnd("signal lost");
}

static void xStatusHook(String &out) { out += ",\"ysf2dmr\":" + ysf2dmrStatusJson(); }

static const MmdvmModeOps YSF2DMR_OPS = {
  MMDVM_MODE_YSF2DMR,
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

void ysf2dmrRegisterMode() {
  loadSettings();
  if (!netInQ) netInQ = xQueueCreate(24, sizeof(NetIn));
  if (!netOutQ) netOutQ = xQueueCreate(24, 55);
  mmdvmRegisterMode(&YSF2DMR_OPS);
}

const char *ysf2dmrNotice() { return notice; }

String ysf2dmrStatusJson() {
  const Ysf2DmrStats &s = ysf2dmrStats;
  String j = "{\"tg\":" + String(ysf2dmrTg) + ",\"dmr_id\":" + String(userDmrId) +
             ",\"active\":" + (active() ? "true" : "false") +
             ",\"network\":" + (dmrLoggedIn && dmrState == DMR_STATE::CONNECTED ? "true" : "false") +
             ",\"rf\":" + (rfActive ? "true" : "false") + ",\"net\":" + (netActive ? "true" : "false") +
             ",\"mesh\":" + (dmrServerEspNow ? "true" : "false") +   // DMR from the mesh: no login of its own
             ",\"notice\":\"" + String(notice) + "\"" +
             ",\"rf_calls\":" + String(s.rfCalls) + ",\"net_calls\":" + String(s.netCalls) +
             ",\"rf_frames\":" + String(s.rfFrames) + ",\"rf_bursts\":" + String(s.rfBursts) +
             ",\"net_bursts\":" + String(s.netBursts) + ",\"net_frames\":" + String(s.netFrames) +
             ",\"not_dn\":" + String(s.notDn) + ",\"other_tg\":" + String(s.otherTg) +
             ",\"queue_drops\":" + String(s.queueDrops) + ",\"ambe_errors\":" + String(s.ambeErrors) +
             ",\"fich_repairs\":" + String(s.fichRepairs) + "}";
  return j;
}
