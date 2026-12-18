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
 * dmr_encode.cpp - Build DMR bursts, see dmr_encode.h
 */

#include "src/mmdvm/dmr_encode.h"
#include "src/mmdvm/dmr_lc.h"
#include <string.h>

static void setBit(uint8_t *buf, int bit, bool v) {
  uint8_t mask = (uint8_t)(0x80 >> (bit & 7));
  if (v) buf[bit >> 3] |= mask; else buf[bit >> 3] &= (uint8_t)~mask;
}

static void putBits(uint8_t *buf, int startBit, uint64_t value, int count) {   // MSB first
  for (int i = 0; i < count; i++) setBit(buf, startBit + i, (value >> (count - 1 - i)) & 1);
}

// MS sourced sync patterns (9.1.1): a hotspot in simplex talks to the radio like a radio does
static const uint64_t SYNC_MS_VOICE = 0x7F7D5DD57DFDULL;
static const uint64_t SYNC_MS_DATA  = 0xD5D7F77FD757ULL;

void dmrSetMsSync(uint8_t burst[33], bool voice) {
  putBits(burst, 108, voice ? SYNC_MS_VOICE : SYNC_MS_DATA, 48);
}

// ---- Full LC ----------------------------------------------------------------------------------
void dmrBuildFullLc(uint8_t dataType, uint32_t src, uint32_t dst, bool group, uint8_t lc[12]) {
  memset(lc, 0, 12);
  lc[0] = group ? 0x00 : 0x03;            // FLCO: group voice / unit-to-unit voice
  lc[1] = 0x00;                           // FID: standard
  lc[2] = 0x00;                           // service options
  lc[3] = dst >> 16; lc[4] = dst >> 8; lc[5] = dst;
  lc[6] = src >> 16; lc[7] = src >> 8; lc[8] = src;
  uint8_t parity[3];
  dmrRs129Parity(lc, parity);
  uint8_t mask = (dataType == DMR_DT_TERMINATOR_WITH_LC) ? 0x99 : 0x96;
  for (int i = 0; i < 3; i++) lc[9 + i] = parity[i] ^ mask;
}

// ---- Slot type: Golay(20,8) = Golay(23,12) (generator 0xC75) on 4 zero + 8 data bits, + parity ----
uint16_t dmrGolay2008Parity(uint8_t data8) {
  uint32_t r = (uint32_t)data8 << 11;
  for (int b = 22; b >= 11; b--)
    if (r & (1UL << b)) r ^= 0xC75UL << (b - 11);
  uint32_t p11 = r & 0x7FF;
  uint32_t cw23 = ((uint32_t)data8 << 11) | p11;
  return (uint16_t)((p11 << 1) | (__builtin_popcount(cw23) & 1));
}

void dmrBuildDataBurst(uint8_t dataType, uint8_t colorCode, const uint8_t lc12[12], uint8_t burst[33]) {
  memset(burst, 0, 33);
  bool m[196], tx[196];
  bool reserved[3] = {false, false, false};
  m[0] = false;
  dmrBptcEncode(lc12, reserved, m);
  for (int i = 0; i < 196; i++) tx[(i * 181) % 196] = m[i];          // interleave (Annex B.1.1)
  for (int k = 0; k < 98; k++) setBit(burst, k, tx[k]);
  for (int k = 0; k < 98; k++) setBit(burst, 166 + k, tx[98 + k]);
  dmrSetSlotType(burst, colorCode, dataType);
}

// From fernandofatech's CE fork (e7712ce)
void dmrSetSlotType(uint8_t burst[33], uint8_t colorCode, uint8_t dataType) {
  uint8_t st8 = (uint8_t)((colorCode & 0x0F) << 4) | (dataType & 0x0F);
  uint32_t st20 = ((uint32_t)st8 << 12) | dmrGolay2008Parity(st8);
  putBits(burst, 98, st20 >> 10, 10);                                 // slot type, first half
  putBits(burst, 108, SYNC_MS_DATA, 48);
  putBits(burst, 156, st20 & 0x3FF, 10);                              // slot type, second half
}

// ---- Embedded LC (Annex B.2.1) ------------------------------------------------------------------
static const uint16_t H16_11[5] = {                // check bit k = XOR of the data bits in its mask
  (1<<0)|(1<<1)|(1<<2)|(1<<3)|(1<<5)|(1<<7)|(1<<8),
  (1<<1)|(1<<2)|(1<<3)|(1<<4)|(1<<6)|(1<<8)|(1<<9),
  (1<<2)|(1<<3)|(1<<4)|(1<<5)|(1<<7)|(1<<9)|(1<<10),
  (1<<0)|(1<<1)|(1<<2)|(1<<4)|(1<<6)|(1<<7)|(1<<10),
  (1<<0)|(1<<2)|(1<<5)|(1<<6)|(1<<8)|(1<<9)|(1<<10),
};

void dmrBuildEmbeddedLc(uint32_t src, uint32_t dst, bool group, bool raw[128]) {
  uint8_t lc[9] = {(uint8_t)(group ? 0x00 : 0x03), 0x00, 0x00,
                   (uint8_t)(dst >> 16), (uint8_t)(dst >> 8), (uint8_t)dst,
                   (uint8_t)(src >> 16), (uint8_t)(src >> 8), (uint8_t)src};
  dmrBuildEmbeddedLcRaw(lc, raw);
}

// Talker Alias (ETSI TS 102 361-2 7.1.1 / 7.2.18): header = FLCO 4, blocks 1..3 = FLCO 5..7, FID 0.
// The 7 data bytes of the header start with format (bits 7-6, 1 = ISO-8859-1) and length in
// characters (bits 5-1), then 6 characters; each block carries 7 more. Unused bytes stay 0.
int dmrBuildTalkerAlias(const char *latin1, uint8_t lc[4][9]) {
  int len = 0;
  while (latin1[len] && len < 27) len++;
  if (len == 0) return 0;
  uint8_t data[28];
  memset(data, 0, sizeof(data));
  data[0] = (uint8_t)((1 << 6) | (len << 1));
  memcpy(data + 1, latin1, len);
  int pieces = len <= 6 ? 1 : 1 + (len - 6 + 6) / 7;
  for (int p = 0; p < pieces; p++) {
    lc[p][0] = (uint8_t)(4 + p);              // FLCO, PF = 0
    lc[p][1] = 0x00;                          // FID: standard
    memcpy(&lc[p][2], data + 7 * p, 7);
  }
  return pieces;
}

void dmrBuildEmbeddedLcRaw(const uint8_t lc[9], bool raw[128]) {
  uint32_t sum = 0;
  for (int i = 0; i < 9; i++) sum += lc[i];
  uint8_t checksum = (uint8_t)(sum % 31);

  bool m[128];
  memset(m, 0, sizeof(m));
  int in = 0;
  for (int r = 0; r < 7; r++) {                    // rows 0..1: 11 LC bits, rows 2..6: 10 + checksum bit
    int width = (r < 2) ? 11 : 10;
    for (int c = 0; c < width; c++, in++) m[r * 16 + c] = (lc[in >> 3] >> (7 - (in & 7))) & 1;
    if (r >= 2) m[r * 16 + 10] = (checksum >> (6 - r)) & 1;          // MSB in row 2
    uint16_t d = 0;
    for (int c = 0; c < 11; c++) if (m[r * 16 + c]) d |= (uint16_t)(1u << c);
    for (int k = 0; k < 5; k++) m[r * 16 + 11 + k] = __builtin_parity(d & H16_11[k]);
  }
  for (int c = 0; c < 16; c++) {                   // row 7: column parity
    bool p = false;
    for (int r = 0; r < 7; r++) p ^= m[r * 16 + c];
    m[7 * 16 + c] = p;
  }
  for (int i = 0; i < 127; i++) raw[i] = m[(i * 16) % 127];           // transmitted column-wise
  raw[127] = m[127];
}

// ---- EMB: QR(16,7,6) = cyclic (15,7), generator x^8+x^5+x^4+x^3+1, + overall parity ----------------
static uint16_t embCodeword(uint8_t colorCode, uint8_t lcss) {
  uint8_t data7 = (uint8_t)(((colorCode & 0x0F) << 3) | (0 << 2) | (lcss & 0x03));   // PI = 0
  uint32_t r = (uint32_t)data7 << 8;
  for (int b = 14; b >= 8; b--)
    if (r & (1UL << b)) r ^= 0x139UL << (b - 8);
  uint32_t w15 = ((uint32_t)data7 << 8) | (r & 0xFF);
  return (uint16_t)((w15 << 1) | (__builtin_popcount(w15) & 1));
}

// ---- Voice bursts -----------------------------------------------------------------------------------
// AMBE+2 silence frame (72 bits), three per burst: 108 bits before and 108 bits after the centre
static const uint8_t AMBE_SILENCE[9] = {0xB9, 0xE8, 0x81, 0x52, 0x61, 0x73, 0x00, 0x2A, 0x6B};

void dmrBuildVoiceBurst(uint8_t n, uint8_t colorCode, const bool emb[128], uint8_t burst[33]) {
  dmrBuildVoiceBurstWith(n, colorCode, emb, nullptr, burst);
}

// From fernandofatech's CE fork (5637ebf, C4FM > DMR)
void dmrBuildVoiceBurstWith(uint8_t n, uint8_t colorCode, const bool emb[128], const uint8_t *voice27, uint8_t burst[33]) {
  memset(burst, 0, 33);
  for (int i = 0; i < 216; i++) {
    bool v = voice27 ? (voice27[i / 8] >> (7 - (i % 8))) & 1 : (AMBE_SILENCE[(i / 8) % 9] >> (7 - (i % 8))) & 1;
    setBit(burst, i < 108 ? i : i + 48, v);
  }
  if (n == 0) {                                    // frame A: voice sync
    putBits(burst, 108, SYNC_MS_VOICE, 48);
    return;
  }
  // B: first (1), C/D: continuation (3), E: last (2), F: single/null (0)
  static const uint8_t LCSS[6] = {0, 1, 3, 3, 2, 0};
  uint16_t embCw = embCodeword(colorCode, LCSS[n]);
  putBits(burst, 108, embCw >> 8, 8);
  putBits(burst, 148, embCw & 0xFF, 8);
  for (int i = 0; i < 32; i++)
    setBit(burst, 116 + i, (n >= 1 && n <= 4) ? emb[(n - 1) * 32 + i] : false);
}
