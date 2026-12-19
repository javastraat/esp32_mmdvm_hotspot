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
 * mmdvm_p252ysf.h - Cross mode "P25 > YSF": a P25 radio on a YSF reflector / FCS room, both ways
 *
 * The mirror of C4FM > P25. The modem runs P25 (the P25 settings and NAC apply), the network side is the YSF
 * mode's own (mmdvm_ysf.cpp: link, polls, callers) with this bridge as its radio, as NXDN > YSF does. The
 * reflector is the one of the YSF page. Everything runs in the mode core task.
 *
 *   radio (P25) -> modem -> this mode: IMBE -> YSF header, VW frames, terminator, with the radio's callsign
 *                (DMR ID lookup, else the hotspot's) -> YSF mode -> reflector
 *   reflector -> YSF mode -> this mode: IMBE -> P25 header, LDU1 / LDU2, terminator to the talkgroup the radio
 *                used last (default 1), from the caller's DMR ID (else the user's) -> modem -> radio
 *
 * No vocoder: P25 and YSF VW carry the same IMBE voice (ysfp25_codec, on fernandofatech's P25 code and
 * IMBE FEC). Only VW callers come back: DN (V/D mode 2, AMBE+2) cannot be converted. Encrypted P25 calls are
 * not sent.
 */
#ifndef MMDVM_P252YSF_H
#define MMDVM_P252YSF_H

#include <Arduino.h>

void p252ysfRegisterMode();               // called by the core at boot
uint32_t p252ysfRadioTg();                // P25 talkgroup the radio hears the reflector on

struct P252YsfStats {
  uint32_t rfCalls, netCalls, rfLdus, rfFrames, netFrames, netLdus, notVw, badNac, encrypted;
};
extern P252YsfStats p252ysfStats;
String p252ysfStatusJson();               // {"reflector":...,"linked":...,"radio_tg":1,"nac":"293","rf":false,...}

#endif // MMDVM_P252YSF_H
