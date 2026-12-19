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
 * mmdvm_ysf2p25.h - Cross mode "C4FM > P25": a Yaesu radio in VW (voice FR, wide) on a P25 reflector, both ways
 *
 * Like G4KLX's YSF2P25. The modem runs YSF (the YSF settings apply), the network side is the P25 mode's own
 * (mmdvm_p25.cpp: link, polls, callers) with this bridge as its radio, as C4FM > NXDN does with the NXDN mode.
 * The reflector (= P25 talkgroup) and the NAC are the ones of the P25 page. Everything runs in the mode core task.
 *
 *   radio (C4FM VW) -> modem -> this mode: IMBE -> P25 LDU1 / LDU2 from the user's DMR ID -> P25 mode -> reflector
 *   reflector -> P25 mode -> this mode: IMBE -> YSF header, VW frames, terminator, with the caller's callsign
 *                (DMR ID lookup) -> modem -> radio
 *
 * No vocoder: YSF VW and P25 carry the same IMBE voice (ysfp25_codec, on fernandofatech's P25 code and
 * IMBE FEC). Only VW: DN (V/D mode 2, AMBE+2) cannot be converted; a radio in DN gets a notice to switch to VW.
 */
#ifndef MMDVM_YSF2P25_H
#define MMDVM_YSF2P25_H

#include <Arduino.h>

void ysf2p25RegisterMode();               // called by the core at boot

struct Ysf2P25Stats {
  uint32_t rfCalls, netCalls, rfFrames, rfLdus, netLdus, netFrames, notVw, fichRepairs;
};
extern Ysf2P25Stats ysf2p25Stats;
String ysf2p25StatusJson();               // {"tg":...,"linked":...,"dmr_id":...,"nac":"293","rf":false,...}

#endif // MMDVM_YSF2P25_H
