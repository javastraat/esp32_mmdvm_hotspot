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
 * mmdvm_dmr2ysf.h - Cross mode "DMR > YSF": a DMR radio on a YSF reflector (or FCS room), both ways
 *
 * The mirror of C4FM > DMR (mmdvm_ysf2dmr, by fernandofatech). The modem runs DMR and the DMR task keeps
 * it as in the DMR mode, but its "network" is this bridge instead of BrandMeister (no DMR login). The
 * YSF network side is the YSF mode's own (mmdvm_ysf.cpp: link, polls, FCS, callers), with this bridge
 * as its radio. The reflector is the one of the YSF page.
 *
 *   DMR radio -> modem -> DMR task -> this bridge: AMBE+2 re-packed (Dmr2YsfDown) -> YSF V/D mode 2
 *                frames with the caller's callsign -> YSF mode -> reflector
 *   reflector -> YSF mode -> this bridge (DN only): Ysf2DmrUp -> DMR bursts, group call to the TG the
 *                radio used last (default 9), TS2 -> DMR task -> modem -> radio
 *
 * No vocoder: callers on the reflector in VW / FR (full rate) or V/D mode 1 cannot be heard (counted,
 * and the page says so). The source ID on the radio is the YSF caller's DMR ID when radioid.net knows
 * the callsign (from the second call on), else the hotspot's ID; the Talker Alias carries the callsign.
 * The AMBE+2 re-packing (ysf2dmr_codec) is fernandofatech's, from his CE fork.
 */
#ifndef MMDVM_DMR2YSF_H
#define MMDVM_DMR2YSF_H

#include <Arduino.h>

void dmr2ysfRegisterMode();               // called by the core at boot

// ---- DMR task side (mmdvm_dmr.cpp), only while DMR > YSF is the active mode ----
// A DMRD packet from the radio (what would go to the master). callsign = the radio user ("" = unknown).
void dmr2ysfFromRf(const uint8_t pkt55[55], const char *callsign);
// Next DMRD packet for the radio (processed like one from the master). False = none waiting.
bool dmr2ysfToRf(uint8_t pkt55[55]);
// Callsign of the YSF station the radio hears now (for the screen and the Talker Alias). "" = none.
void dmr2ysfNetCaller(char out11[11]);

// ---- Status ----
extern volatile uint32_t dmr2ysfRadioTg;  // talkgroup the radio hears the reflector on (last one it called)
bool dmr2ysfSetRadioTg(uint32_t tg);      // any task; false = not a talkgroup (1-16776415, not 4000 / 9990)
struct Dmr2YsfStats {
  uint32_t rfCalls, netCalls, rfBursts, rfFrames, netFrames, netBursts, notDn, ambeErrors, queueDrops;
};
extern Dmr2YsfStats dmr2ysfStats;
String dmr2ysfStatusJson();

#endif // MMDVM_DMR2YSF_H
