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
 * mmdvm_p25.h - APCO P25 phase 1 mode: radio <-> P25 reflector (talkgroup)
 * Ported from fernandofatech's Community Edition fork (9a98529), all credit to him.
 *
 * Runs inside the multi-mode core (mmdvm_mode.h) while P25 is the active mode. The voice (IMBE) is
 * never transcoded: LDUs from the radio go to the reflector as P25Network records, records from the
 * reflector are rebuilt into header / LDU1 / LDU2 / terminator frames for the radio (MMDVMHost
 * P25Control logic). The reflector number is the talkgroup. Settings: NVS namespace "p25".
 */
#ifndef MMDVM_P25_H
#define MMDVM_P25_H

#include <Arduino.h>
#include "src/mmdvm/tgrefl_link.h"

void p25RegisterMode();               // called by the core at boot
extern TgReflLink p25Link;            // settings (p25Link.s, code = NAC), favourites, link, counters

// Kept for the old task code paths (admin page, modem flasher): P25 has no task of its own
extern TaskHandle_t p25TaskHandle;    // always NULL
void initP25Task();                   // nothing to do: the mode core runs P25

bool   p25RfActive();
bool   p25NetActive();
String p25CallName(uint32_t id);      // callsign from the DMR id lookup, "" while unknown
String p25StatusJson();               // {"tg":...,"state":...,"nac":"293",...}

// ---- C4FM > P25 cross mode (mmdvm_ysf2p25.cpp): the bridge is this mode's radio ----
// While set, calls from the reflector go to `out` (the frames P25NetAssembler builds: header, LDUs,
// terminator; the caller's DMR ID) instead of the modem, and out(nullptr, 0, 0) when such a call ends.
// nullptr = the modem (P25 mode).
typedef void (*P25RadioOut)(const uint8_t *frame, int len, uint32_t src);
void p25SetRadioOut(P25RadioOut out);
void p25NetStart();                   // as when P25 becomes active: link the saved reflector
void p25NetStop();
void p25NetLoop(unsigned long now);
void p25RadioFrame(const uint8_t *frame, int len);   // one frame "from the radio" (LDU1 starts the call)
void p25RadioEnd(const char *why);    // the end record to the reflector
uint32_t p25LinkedTg();               // the reflector (= talkgroup), 0 = none
uint16_t p25TxNac();                  // the NAC frames for the radio get

#endif // MMDVM_P25_H
