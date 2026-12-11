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
 * Decoding: first without correction (RS validates); if RS fails, Hamming(15,11,3) rows and
 * Hamming(13,9,3) columns (Annex B.3) correct single-bit errors, then RS is checked again.
 */

#ifndef DMR_LC_H
#define DMR_LC_H

#include <stdint.h>

// Data types (ETSI TS 102 361-1, 9.3.6) used here
const uint8_t DMR_DT_VOICE_LC_HEADER   = 0x01;
const uint8_t DMR_DT_TERMINATOR_WITH_LC = 0x02;
const uint8_t DMR_DT_CSBK              = 0x03;
const uint8_t DMR_DT_DATA_HEADER       = 0x06;
const uint8_t DMR_DT_RATE_12           = 0x07;   // rate 1/2 data block (BPTC)
const uint8_t DMR_DT_RATE_34           = 0x08;   // rate 3/4 data block (trellis)
const uint8_t DMR_DT_RATE_1            = 0x0A;   // rate 1 data block (no FEC)
inline bool dmrIsDataBlock(uint8_t dt) { return dt == DMR_DT_RATE_12 || dt == DMR_DT_RATE_34 || dt == DMR_DT_RATE_1; }

struct DmrFullLc {
  uint8_t  flco;        // 0 = group voice call, 3 = unit-to-unit (private) voice call
  uint8_t  fid;         // feature set ID
  uint8_t  options;     // service options
  uint32_t dst;         // talkgroup or destination ID (24 bit)
  uint32_t src;         // source DMR ID (24 bit)
  bool     groupCall;   // flco == 0
  bool     rsOk;        // Reed-Solomon (12,9) checksum correct for this data type
  bool     rsReversed;  // (diagnostics) parity matched with the byte order reversed
  bool     fecUsed;     // RS only passed after Hamming correction
  uint8_t  fecFixed;    // number of bits corrected by the Hamming row/column checks
  uint8_t  rawSyndromes;// (diagnostics) rows+columns with a non-zero syndrome before correction
  uint8_t  bitErrors;   // (rsOk only) received 196 bits vs. the re-encoded LC: bit errors on air
};

// Decode the Full LC from a 33-byte DMR data burst of the given data type.
// Always fills `lc` (so the fields can be logged); returns lc.rsOk.
bool dmrDecodeFullLc(const uint8_t burst[33], uint8_t dataType, DmrFullLc &lc);

// Bit errors in the 48-bit sync field (burst bits 108..155) against the nearest ETSI sync pattern
// (BS/MS sourced voice/data, direct mode TS1/TS2), 0..24. Used for the RF bit error rate.
int  dmrSyncErrors(const uint8_t burst[33]);

// --- exposed for tests ---
void dmrExtractInfoBits(const uint8_t burst[33], bool bits196[196]);
void dmrBptcDeinterleave(const bool in196[196], bool matrix196[196]);
void dmrBptcExtractData(const bool matrix196[196], uint8_t lc12[12]);
// Hamming correction of the BPTC matrix in place; returns bits fixed. syndromes = rows+columns flagged.
int  dmrBptcCorrect(bool matrix196[196], int &syndromes);
void dmrRs129Parity(const uint8_t data9[9], uint8_t parity3[3]);
// Build the 196-bit BPTC matrix (rows 0..8 data + Hamming, rows 9..12 column checks) from 12 LC bytes.
// reserved3 = the 3 reserved bits at the start of row 0; matrix bit 0 is left as it is.
void dmrBptcEncode(const uint8_t lc12[12], const bool reserved3[3], bool matrix196[196]);

// Data calls (SMS, GPS) - from fernandofatech's CE fork (e7712ce). The data header (9.3.5 / TS 102 361-3)
// or a CSBK (9.3.4 / TS 102 361-2), both BPTC(196,96) like the Full LC, checked with CRC-CCITT
// (Annex B.3.7, mask 0xCCCC header, 0xA5A5 CSBK).
struct DmrDataInfo {
  uint8_t  kind;        // data header: DPF (2 unconfirmed, 3 confirmed, 13 short ...); CSBK: CSBKO
  bool     group;       // group data / group preamble
  uint32_t src, dst;
  uint8_t  blocks;      // data header: blocks that follow; CSBK preamble: CSBKs/blocks to follow
  bool     dataPreamble;// CSBK preamble announcing data (not another CSBK)
};
const uint8_t DMR_CSBKO_BSDWNACT = 0x38;   // BS outbound activation: never forwarded (MMDVMHost)
const uint8_t DMR_CSBKO_PREAMBLE = 0x3D;
// Decode a data header (DMR_DT_DATA_HEADER) or a CSBK (DMR_DT_CSBK) burst, Hamming-corrected; false = CRC bad.
bool dmrDecodeDataInfo(const uint8_t burst[33], uint8_t dataType, DmrDataInfo &d);
// Blocks that follow a data header (the 12 decoded bytes), as MMDVMHost counts them per DPF.
uint8_t dmrDataHeaderBlocks(const uint8_t h[12]);
uint16_t dmrCrcCcitt(const uint8_t *data, int len);   // CRC-16 CCITT, init 0, inverted (B.3.7)

#endif // DMR_LC_H
