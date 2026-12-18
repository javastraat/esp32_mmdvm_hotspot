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
 * dmr_encode.h - Build DMR bursts (counterpart of dmr_lc.h), from ETSI TS 102 361-1
 *
 * Used for the DMR test transmission: voice LC header, silent voice superframes with the
 * embedded LC, terminator with LC. Bursts are MS sourced (direct mode / hotspot simplex).
 *   - 9.1.1 sync patterns, 9.1.3 slot type with Golay(20,8) (Annex B.3.1)
 *   - Annex B.1.1 BPTC(196,96) + RS(12,9) for the Full LC (see dmr_lc.cpp)
 *   - 9.1.2 / Annex B.2.1 embedded LC: 72 bits + 5-bit checksum, BPTC 8 x 16 with Hamming(16,11,4)
 *   - 9.3.2 EMB: colour code, PI, LCSS with QR(16,7,6)
 * Voice content: the standard AMBE+2 silence frame (3 per burst).
 */

#ifndef DMR_ENCODE_H
#define DMR_ENCODE_H

#include <stdint.h>

// 12-byte Full LC: FLCO (0 group / 3 private), FID 0, options 0, destination, source,
// RS(12,9) parity with the checksum mask of the data type (voice LC header / terminator).
void dmrBuildFullLc(uint8_t dataType, uint32_t src, uint32_t dst, bool group, uint8_t lc12[12]);

// Data burst (voice LC header / terminator with LC) with slot type and MS data sync.
void dmrBuildDataBurst(uint8_t dataType, uint8_t colorCode, const uint8_t lc12[12], uint8_t burst[33]);

// The 128 transmitted embedded-LC bits (4 fragments of 32, for voice frames B..E).
void dmrBuildEmbeddedLc(uint32_t src, uint32_t dst, bool group, bool raw128[128]);

// The same for any 9 LC bytes (e.g. a Talker Alias block); the 5-bit checksum is added here.
void dmrBuildEmbeddedLcRaw(const uint8_t lc9[9], bool raw128[128]);

// Talker Alias LCs for up to 27 ISO-8859-1 characters: lc[0] = header (FLCO 4), lc[1..3] = blocks
// (FLCO 5..7). Returns how many are needed (0 for an empty text, else 1..4).
int dmrBuildTalkerAlias(const char *latin1, uint8_t lc[4][9]);

// Silent voice burst n of a superframe (0 = A with MS voice sync, 1..5 = B..F with EMB;
// B..E carry fragment n-1 of the embedded LC, F a null fragment).
void dmrBuildVoiceBurst(uint8_t n, uint8_t colorCode, const bool embRaw128[128], uint8_t burst[33]);
// Same with real voice: voice27 = the three 72-bit AMBE frames one after the other (27 bytes), placed
// in bits 0-107 and 156-263 of the burst; nullptr = silence. (C4FM > DMR cross mode, from fernandofatech's CE fork)
void dmrBuildVoiceBurstWith(uint8_t n, uint8_t colorCode, const bool embRaw128[128], const uint8_t *voice27,
                            uint8_t burst[33]);

// Slot type (colour code + data type, Golay(20,8)) and MS data sync on a data burst; the info bits stay.
void dmrSetSlotType(uint8_t burst[33], uint8_t colorCode, uint8_t dataType);

// Overwrites the 48 sync bits (108..155) with the MS sourced voice or data sync pattern.
void dmrSetMsSync(uint8_t burst[33], bool voice);

// --- exposed for tests ---
uint16_t dmrGolay2008Parity(uint8_t data8);   // 12 parity bits of the slot type

#endif // DMR_ENCODE_H
