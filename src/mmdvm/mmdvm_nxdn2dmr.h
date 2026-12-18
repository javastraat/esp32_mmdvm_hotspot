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
 * mmdvm_nxdn2dmr.h - Cross mode "NXDN > DMR": an NXDN radio on a DMR talkgroup, both ways
 *
 * Built like fernandofatech's C4FM > DMR (mmdvm_ysf2dmr, from his CE fork), with his AMBE+2 streams
 * (ysf2dmr_codec) under nxdn2dmr_codec. The modem runs NXDN, the network side is the DMR network login
 * the hotspot already has (the DMR task stays logged in and only leaves the modem serial port).
 * One talkgroup at a time (NVS "xmode/n_tg"), set on the web page (/mode-nxdn2dmr).
 *
 *   radio (NXDN 4800 EHR) -> modem -> this mode: NxdnRfCall, the 49-bit speech frames with the DMR FEC
 *                      -> DMR bursts A-F with the embedded LC, voice LC header and terminator, from the
 *                      user's DMR ID to the TG, TS2 -> DMR task -> master
 *   master -> DMR task -> this mode (group calls to the TG only) -> NXDN voice records (VCALL header,
 *                      VCALL in the SACCH, TX_REL trailer) -> NxdnNetCall -> modem -> radio
 *
 * No vocoder: NXDN and DMR both carry AMBE+2. NXDN IDs are 16 bits: a DMR caller above 65519 reaches
 * the radio as ID 65519 (the DefaultID of G4KLX's DMR2NXDN); the hotspot's screen and web page show
 * the DMR caller. The radio hears the call on the NXDN talkgroup it last called (NVS "xmode/n_rtg").
 * Modem settings (RAN, TX level, hang) are the NXDN mode's.
 */
#ifndef MMDVM_NXDN2DMR_H
#define MMDVM_NXDN2DMR_H

#include <Arduino.h>

void nxdn2dmrRegisterMode();              // called by the core at boot

// ---- Talkgroup (any task) ----
extern volatile uint32_t nxdn2dmrTg;      // DMR talkgroup, 0 = none chosen yet
// Validates (1..16776415, not 4000 / 9990), saves, and links it on the network when the mode is active.
bool nxdn2dmrSetTg(uint32_t tg, const char *from);
uint16_t nxdn2dmrRadioTg();               // NXDN talkgroup the radio hears the DMR calls on

// ---- DMR task side (mmdvm_dmr.cpp) ----
// A DMRD packet from the master while the bridge is active (callsign from the DMR ID lookup, "" = not
// known yet). Only group calls to the bridge talkgroup are kept. false = not for the bridge.
bool nxdn2dmrFromNetwork(const uint8_t pkt55[55], const char *callsign);
// Next DMRD packet for the master (55 bytes, repeater ID left 0 for the DMR task)
bool nxdn2dmrToNetwork(uint8_t pkt55[55]);
bool nxdn2dmrRfBusy();                    // the user's radio is talking through the bridge

// ---- Status ----
struct Nxdn2DmrStats {
  uint32_t rfCalls, netCalls, rfRecords, rfBursts, netBursts, netRecords, otherTg, queueDrops, ambeErrors,
           badRan;
};
extern Nxdn2DmrStats nxdn2dmrStats;
const char *nxdn2dmrNotice();             // last problem to show ("" = none)
String nxdn2dmrStatusJson();              // {"tg":91,"radio_tg":10,"rf":false,...}

#endif // MMDVM_NXDN2DMR_H
