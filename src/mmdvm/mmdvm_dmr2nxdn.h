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
 * mmdvm_dmr2nxdn.h - Cross mode "DMR > NXDN": a DMR radio on an NXDN reflector, both ways
 *
 * The mirror of NXDN > DMR, built like DMR > YSF. The modem runs DMR and the DMR task keeps it as in the
 * DMR mode, but its "network" is this bridge instead of a master (no DMR login). The NXDN network side
 * is the NXDN mode's own (mmdvm_nxdn.cpp: link, polls, callers), with this bridge as its radio. The
 * reflector (= NXDN talkgroup) is the one of the NXDN page.
 *
 *   DMR radio -> modem -> DMR task -> this bridge: Dmr2NxdnDown -> NXDN records (VCALL header, voice with
 *                the VCALL in the SACCH, TX_REL) from the user's NXDN ID -> NXDN mode -> reflector
 *   reflector -> NXDN mode -> this bridge: Nxdn2DmrUp -> DMR bursts, group call to the TG the radio
 *                used last (default 9), TS2 -> DMR task -> modem -> radio
 *
 * No vocoder: NXDN and DMR carry the same AMBE+2 voice (nxdn2dmr_codec, on fernandofatech's
 * ysf2dmr_codec streams). NXDN IDs have 16 bits: the user's NXDN ID is a setting (NVS "xmode/dn_id",
 * default the DMR ID when it fits, else 65519). The source ID on the DMR radio is the NXDN caller's DMR
 * ID when radioid.net knows the callsign (from a later call on), else the hotspot's DMR ID.
 */
#ifndef MMDVM_DMR2NXDN_H
#define MMDVM_DMR2NXDN_H

#include <Arduino.h>

void dmr2nxdnRegisterMode();              // called by the core at boot

// ---- DMR task side (mmdvm_dmr.cpp), only while DMR > NXDN is the active mode ----
void dmr2nxdnFromRf(const uint8_t pkt55[55]);  // a DMRD packet from the radio (what would go to a master)
bool dmr2nxdnToRf(uint8_t pkt55[55]);          // next DMRD packet for the radio; false = none waiting
// NXDN ID of the station the radio hears now (0 = none); out = its callsign when known ("" else)
uint16_t dmr2nxdnNetCaller(char out11[11]);

// ---- Settings (any task) ----
extern volatile uint32_t dmr2nxdnRadioTg;  // DMR talkgroup the radio hears the reflector on (last one it called)
bool dmr2nxdnSetRadioTg(uint32_t tg);      // false = not a talkgroup (1-16776415, not 4000 / 9990)
uint16_t dmr2nxdnNxdnId();                 // the user's NXDN ID on the reflector
bool dmr2nxdnSetNxdnId(uint32_t id);       // 1-65519; 0 = back to the default

// ---- Status ----
struct Dmr2NxdnStats {
  uint32_t rfCalls, netCalls, rfBursts, rfRecords, netRecords, netBursts, ambeErrors, queueDrops;
};
extern Dmr2NxdnStats dmr2nxdnStats;
String dmr2nxdnStatusJson();

#endif // MMDVM_DMR2NXDN_H
