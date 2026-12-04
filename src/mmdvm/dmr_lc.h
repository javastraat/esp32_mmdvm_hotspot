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
 * dmr_lc.h - Full Link Control from DMR data bursts (voice LC header, terminator with LC)
 *
 * Written from the published standard ETSI TS 102 361-1:
 *   - burst layout: 98 info bits + 10 slot type + 48 sync + 10 slot type + 98 info bits
 *   - Annex B.1.1: BPTC(196,96) — interleaving (index * 181 mod 196) and the 13 x 15 matrix
 *   - Annex B.3.x: Reed-Solomon (12,9) over GF(2^8), checksum masks per data type
 *   - 7.1: Full LC fields (FLCO, FID, service options, destination, source)
 * Step 1 of RF → network: no Hamming correction yet (clean signals); the RS check validates the LC.
 */

#ifndef DMR_LC_H
#define DMR_LC_H

#include <stdint.h>

// Data types (ETSI TS 102 361-1, 9.3.6) used here
const uint8_t DMR_DT_VOICE_LC_HEADER   = 0x01;
const uint8_t DMR_DT_TERMINATOR_WITH_LC = 0x02;

struct DmrFullLc {
  uint8_t  flco;        // 0 = group voice call, 3 = unit-to-unit (private) voice call
  uint8_t  fid;         // feature set ID
  uint8_t  options;     // service options
  uint32_t dst;         // talkgroup or destination ID (24 bit)
  uint32_t src;         // source DMR ID (24 bit)
  bool     groupCall;   // flco == 0
  bool     rsOk;        // Reed-Solomon (12,9) checksum correct for this data type
  bool     rsReversed;  // (diagnostics) parity matched with the byte order reversed
};

// Decode the Full LC from a 33-byte DMR data burst of the given data type.
// Always fills `lc` (so the fields can be logged); returns lc.rsOk.
bool dmrDecodeFullLc(const uint8_t burst[33], uint8_t dataType, DmrFullLc &lc);

// --- exposed for tests ---
void dmrExtractInfoBits(const uint8_t burst[33], bool bits196[196]);
void dmrBptcDeinterleave(const bool in196[196], bool matrix196[196]);
void dmrBptcExtractData(const bool matrix196[196], uint8_t lc12[12]);
void dmrRs129Parity(const uint8_t data9[9], uint8_t parity3[3]);

#endif // DMR_LC_H
