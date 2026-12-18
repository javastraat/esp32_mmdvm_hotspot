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
 * mmdvm_nxdn.h - NXDN mode: radio <-> NXDN reflector (talkgroup)
 * Ported from fernandofatech's Community Edition fork (9a98529), all credit to him.
 *
 * Runs inside the multi-mode core (mmdvm_mode.h) while NXDN is the active mode. The voice (AMBE) is
 * never transcoded: frames from the radio are decoded (LICH, SACCH, FACCH1, layer 3) and go to the
 * reflector as NXDND packets; packets from the reflector are rebuilt into frames for the radio
 * (MMDVMHost NXDNControl logic). The reflector number is the talkgroup. Settings: NVS namespace "nxdn".
 */
#ifndef MMDVM_NXDN_H
#define MMDVM_NXDN_H

#include <Arduino.h>
#include "src/mmdvm/tgrefl_link.h"

void nxdnRegisterMode();              // called by the core at boot
extern TgReflLink nxdnLink;           // settings (nxdnLink.s, code = RAN), favourites, link, counters

// Kept for the old task code paths (admin page, modem flasher): NXDN has no task of its own
extern TaskHandle_t nxdnTaskHandle;   // always NULL
void initNxdnTask();                  // nothing to do: the mode core runs NXDN

bool   nxdnRfActive();
bool   nxdnNetActive();
String nxdnCallName(uint32_t id);     // callsign from the radioid.net NXDN lookup, "" while unknown
String nxdnStatusJson();              // {"tg":...,"state":...,"ran":1,...}

// ---- DMR > NXDN cross mode (mmdvm_dmr2nxdn.cpp): the bridge is this mode's radio ----
// While set, calls from the reflector go to `out` (33-byte network records, the caller's NXDN ID) instead
// of the modem, and out(nullptr, 0) when such a call ends. nullptr = the modem (NXDN mode).
typedef void (*NxdnRadioOut)(const uint8_t *net33, uint16_t src);
void nxdnSetRadioOut(NxdnRadioOut out);
void nxdnNetStart();                  // as when NXDN becomes active: link the saved reflector
void nxdnNetStop();
void nxdnNetLoop(unsigned long now);
void nxdnRadioStart(uint16_t src, uint16_t dst);   // a call "from the radio" starts (group call)
void nxdnRadioRecord(const uint8_t *net33);        // one record of it to the reflector (header, voice, trailer)
void nxdnRadioEnd(const char *why);
uint16_t nxdnLinkedTg();              // the reflector (= talkgroup), 0 = none

#endif // MMDVM_NXDN_H
