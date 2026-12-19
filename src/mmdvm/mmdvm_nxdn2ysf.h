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
 * mmdvm_nxdn2ysf.h - Cross mode "NXDN > YSF": an NXDN radio on a YSF reflector / FCS room, both ways
 *
 * The mirror of C4FM > NXDN. The modem runs NXDN (the NXDN settings and RAN apply), the network side is the YSF
 * mode's own (mmdvm_ysf.cpp: link, polls, callers) with this bridge as its radio, as DMR > YSF does. The
 * reflector is the one of the YSF page. Everything runs in the mode core task.
 *
 *   radio (NXDN) -> modem -> this mode: Nxdn2YsfDown -> YSF header, V/D mode 2 frames FN 0-6, terminator, with
 *                the radio's callsign (radioid.net NXDN lookup, else the hotspot's) -> YSF mode -> reflector
 *   reflector -> YSF mode -> this mode: Ysf2NxdnUp -> NXDN VCALL, voice, TX_REL to the talkgroup the radio
 *                used last (default 1), from NXDN ID 65519 (or the caller's DMR ID when it fits) -> modem -> radio
 *
 * No vocoder: NXDN and YSF DN carry the same AMBE+2 voice (nxdn2dmr_codec, on fernandofatech's ysf2dmr_codec).
 * Only DN callers come back: VW / voice FR (IMBE) and V/D mode 1 cannot be converted.
 */
#ifndef MMDVM_NXDN2YSF_H
#define MMDVM_NXDN2YSF_H

#include <Arduino.h>

void nxdn2ysfRegisterMode();              // called by the core at boot
uint16_t nxdn2ysfRadioTg();               // NXDN talkgroup the radio hears the reflector on

struct Nxdn2YsfStats {
  uint32_t rfCalls, netCalls, rfRecords, rfFrames, netFrames, netRecords, notDn, badRan;
};
extern Nxdn2YsfStats nxdn2ysfStats;
String nxdn2ysfStatusJson();              // {"reflector":...,"linked":...,"radio_tg":1,"rf":false,...}

#endif // MMDVM_NXDN2YSF_H
