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
 * mmdvm_ysf2dmr.h - Cross mode "C4FM > DMR": a Yaesu radio in DN (V/D mode 2) on a DMR talkgroup
 *
 * Written by Fernando (fernandofatech) for his CE fork of this firmware
 * (https://github.com/fernandofatech/esp32-mmdvm-hotspot-ce, commit 5637ebf "C4FM radio on DMR talkgroups",
 * with his later fixes up to 9414ad6), ported here with thanks. All credit for the cross mode to him.
 *
 * Works both ways: C4FM > DMR and DMR > C4FM. The modem runs YSF, the network side is the DMR network
 * login the hotspot already has (the DMR task stays logged in while this mode is active and only leaves
 * the modem serial port). One talkgroup at a time (NVS "xmode/x_tg"), set on the web page (/mode-ysf2dmr).
 *
 *   radio (C4FM DN) -> modem -> this mode: AMBE+2 re-encoded (ysf2dmr_codec) -> DMR bursts A-F with the
 *                      embedded LC, voice LC header and terminator, from the user's DMR ID to the TG, TS2
 *                      -> DMR task -> master
 *   master -> DMR task -> this mode (group calls to the TG only) -> YSF V/D mode 2 frames with the
 *                      caller's callsign (DMR ID lookup) -> modem -> radio
 *
 * No vocoder: only DN works. Voice FR ("VW" / wide), V/D mode 1 and data from the radio are ignored and
 * the screen and the log say to set the radio to DN. Modem settings (TX level, hang, low deviation)
 * are the YSF ones.
 */
#ifndef MMDVM_YSF2DMR_H
#define MMDVM_YSF2DMR_H

#include <Arduino.h>

void ysf2dmrRegisterMode();               // called by the core at boot

// ---- Talkgroup (any task) ----
extern volatile uint32_t ysf2dmrTg;       // 0 = none chosen yet
// Validates (1..16776415, not 4000 / 9990), saves, and links it on the network when the mode is active.
bool ysf2dmrSetTg(uint32_t tg, const char *from);

// ---- DMR task side (mmdvm_dmr.cpp) ----
// (Whether the DMR login stays up while DMR is parked: mmdvmDmrNetworkWanted() in mmdvm_mode.h)
// A DMRD packet from the master while the bridge is active. callsign = from the DMR ID lookup ("" =
// not known yet). Only group calls to the bridge talkgroup are kept. false = not for the bridge.
bool ysf2dmrFromNetwork(const uint8_t pkt55[55], const char *callsign);
// Next DMRD packet the bridge wants sent to the master (55 bytes, repeater ID left 0 for the DMR task)
bool ysf2dmrToNetwork(uint8_t pkt55[55]);
bool ysf2dmrRfBusy();                     // the user's radio is talking through the bridge

// ---- Status ----
struct Ysf2DmrStats {
  uint32_t rfCalls, netCalls, rfFrames, netBursts, rfBursts, netFrames, notDn, otherTg, queueDrops, ambeErrors,
           fichRepairs;
};
extern Ysf2DmrStats ysf2dmrStats;
const char *ysf2dmrNotice();              // last problem to show ("" = none), e.g. the radio is not in DN
String ysf2dmrStatusJson();               // {"tg":91,"rf":false,...}

#endif // MMDVM_YSF2DMR_H
