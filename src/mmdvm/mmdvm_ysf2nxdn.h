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
 * mmdvm_ysf2nxdn.h - Cross mode "C4FM > NXDN": a Yaesu radio in DN (V/D mode 2) on an NXDN reflector, both ways
 *
 * Like G4KLX's YSF2NXDN. The modem runs YSF (the YSF settings apply), the network side is the NXDN mode's own
 * (mmdvm_nxdn.cpp: link, polls, callers) with this bridge as its radio, as DMR > NXDN does. The reflector
 * (= NXDN talkgroup) is the one of the NXDN page. Everything runs in the mode core task.
 *
 *   radio (C4FM DN) -> modem -> this mode: Ysf2NxdnUp -> NXDN records (VCALL header, voice with the VCALL in
 *                the SACCH, TX_REL) from the user's NXDN ID -> NXDN mode -> reflector
 *   reflector -> NXDN mode -> this mode: Nxdn2YsfDown -> YSF header, V/D mode 2 frames FN 0-6, terminator,
 *                with the caller's callsign (radioid.net) -> modem -> radio
 *
 * No vocoder: YSF DN and NXDN carry the same AMBE+2 voice (nxdn2dmr_codec, on fernandofatech's ysf2dmr_codec).
 * Only DN: VW / voice FR (IMBE) and V/D mode 1 cannot be converted. The user's NXDN ID is the one of DMR > NXDN
 * (NVS "xmode/dn_id", default the DMR ID when it fits in 16 bits, else 65519).
 */
#ifndef MMDVM_YSF2NXDN_H
#define MMDVM_YSF2NXDN_H

#include <Arduino.h>

void ysf2nxdnRegisterMode();              // called by the core at boot

struct Ysf2NxdnStats {
  uint32_t rfCalls, netCalls, rfFrames, rfRecords, netRecords, netFrames, notDn, fichRepairs;
};
extern Ysf2NxdnStats ysf2nxdnStats;
String ysf2nxdnStatusJson();              // {"tg":...,"linked":...,"nxdn_id":...,"rf":false,...}

#endif // MMDVM_YSF2NXDN_H
