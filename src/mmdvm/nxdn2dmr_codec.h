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
 * nxdn2dmr_codec.h - NXDN <-> DMR voice without a vocoder (the streams of the NXDN > DMR cross mode)
 *
 * NXDN (4800 EHR) and DMR carry the same AMBE+2 2450 speech, 49 bits every 20 ms. The NXDN network form
 * (33 bytes: LICH, SACCH, two halves of 14 bytes) already holds the 49 bits without FEC, in the same
 * a (12) + b (12) + c (25) order as Ambe49, two frames per half. So only the DMR FEC is redone.
 *
 * Built on fernandofatech's C4FM > DMR streams (ysf2dmr_codec, from his CE fork): the speech FIFO, the
 * DMR burst building (Ysf2DmrUp::nextBurst) and the burst reading (Dmr2YsfDown::putBurst) are his.
 *
 * Pure C++ (no Arduino), host tested.
 */
#pragma once
#include <stdint.h>
#include "src/mmdvm/ysf2dmr_codec.h"

static const int NXDN2DMR_NET = 33;             // one NXDN network record = 80 ms = 4 speech frames

// The 49 bits at bit `at` of an NXDN network half <-> Ambe49
Ambe49 nxdnNetGetAmbe(const uint8_t *half14, int frame);         // frame 0 or 1
void   nxdnNetPutAmbe(uint8_t *half14, int frame, const Ambe49 &f);

// Layer 3 VCALL / TX_REL (group call, 4800 EHR, clear) from src to the NXDN talkgroup dst
void nxdn2dmrLayer3(uint8_t d10[10], uint8_t type, uint16_t src, uint16_t dst);
// Header (VCALL) or trailer (TX_REL) record: FACCH1 with the layer 3 message in both halves
void nxdn2dmrControl(uint8_t net33[NXDN2DMR_NET], uint8_t type, uint16_t src, uint16_t dst, uint8_t ran);

// RF -> network: NXDN network records in, DMR voice bursts A-F out (nextBurst as in Ysf2DmrUp)
struct Nxdn2DmrUp : Ysf2DmrUp {
  // A voice record: its speech frames go to the FIFO; a half stolen by a FACCH1 becomes 2 silent frames
  // (the timing stays). Header / trailer / data records are not voice: false, nothing queued.
  bool putNet(const uint8_t net33[NXDN2DMR_NET]);
};

// Network -> RF: DMR voice bursts in (putBurst as in Dmr2YsfDown), NXDN voice records out, with the
// VCALL message spread over the SACCH of each 4 records (the radio shows the caller from it)
struct Dmr2NxdnDown : Dmr2YsfDown {
  uint8_t vcall[10] = {0};
  uint8_t ran = 1;
  uint8_t sr = 0;                                // record in the SACCH superframe, 0..3
  void startCall(uint16_t src, uint16_t dst, uint8_t ranIn);
  bool nextRecord(uint8_t net33[NXDN2DMR_NET], bool flush);
};
