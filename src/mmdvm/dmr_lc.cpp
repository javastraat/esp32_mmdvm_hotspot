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
 * dmr_lc.cpp - Full LC from DMR data bursts (see dmr_lc.h), from ETSI TS 102 361-1
 */

#include "src/mmdvm/dmr_lc.h"
#include <string.h>

// ---- Burst → 196 info bits -------------------------------------------------------------------
// A 264-bit burst: info bits 0..97, slot type 98..107, sync 108..155, slot type 156..165,
// info bits 166..263. Bits are MSB first.
void dmrExtractInfoBits(const uint8_t burst[33], bool bits196[196]) {
  for (int k = 0; k < 98; k++)
    bits196[k] = (burst[k >> 3] >> (7 - (k & 7))) & 1;
  for (int k = 0; k < 98; k++) {
    int b = 166 + k;
    bits196[98 + k] = (burst[b >> 3] >> (7 - (b & 7))) & 1;
  }
}

// ---- BPTC(196,96) ------------------------------------------------------------------------------
// Annex B.1.1: matrix bit i is transmitted at position (i * 181) mod 196.
void dmrBptcDeinterleave(const bool in196[196], bool matrix196[196]) {
  for (int i = 0; i < 196; i++)
    matrix196[i] = in196[(i * 181) % 196];
}

// Matrix: bit 0 unused, then 13 rows x 15 columns. Rows 0..8: 11 information bits + 4 Hamming(15,11)
// check bits; rows 9..12: Hamming(13,9) column check bits. The first 3 information bits of row 0
// are reserved, leaving 96 LC bits (MSB first into 12 bytes).
void dmrBptcExtractData(const bool matrix196[196], uint8_t lc12[12]) {
  memset(lc12, 0, 12);
  int out = 0;
  for (int row = 0; row < 9; row++) {
    for (int col = (row == 0 ? 3 : 0); col < 11; col++, out++) {
      if (matrix196[1 + row * 15 + col])
        lc12[out >> 3] |= (uint8_t)(0x80 >> (out & 7));
    }
  }
}

// ---- Hamming codes (Annex B.3) ------------------------------------------------------------------
// Check bit k = XOR of the data bits listed in its mask (bit n = data bit n, in transmission order).
static const uint16_t H15_11[4] = {               // rows: 11 data + 4 check bits
  (1<<0)|(1<<1)|(1<<2)|(1<<3)|(1<<5)|(1<<7)|(1<<8),
  (1<<1)|(1<<2)|(1<<3)|(1<<4)|(1<<6)|(1<<8)|(1<<9),
  (1<<2)|(1<<3)|(1<<4)|(1<<5)|(1<<7)|(1<<9)|(1<<10),
  (1<<0)|(1<<1)|(1<<2)|(1<<4)|(1<<6)|(1<<7)|(1<<10),
};
static const uint16_t H13_9[4] = {                // columns: 9 data + 4 check bits
  (1<<0)|(1<<1)|(1<<3)|(1<<5)|(1<<6),
  (1<<0)|(1<<1)|(1<<2)|(1<<4)|(1<<6)|(1<<7),
  (1<<0)|(1<<1)|(1<<2)|(1<<3)|(1<<5)|(1<<7)|(1<<8),
  (1<<0)|(1<<2)|(1<<4)|(1<<5)|(1<<8),
};

// Generic single-error Hamming check on n bits (k data + 4 check). Returns 0 = ok, 1 = fixed, -1 = bad.
static int hammingFix(bool *bit[], int k, const uint16_t checks[4]) {
  uint16_t data = 0;
  for (int i = 0; i < k; i++) if (*bit[i]) data |= (uint16_t)(1u << i);
  uint8_t syn = 0;
  for (int c = 0; c < 4; c++)
    if ((bool)__builtin_parity(data & checks[c]) != *bit[k + c]) syn |= (uint8_t)(1u << c);
  if (!syn) return 0;
  for (int i = 0; i < k + 4; i++) {
    uint8_t s;
    if (i >= k) s = (uint8_t)(1u << (i - k));
    else { s = 0; for (int c = 0; c < 4; c++) if (checks[c] & (1u << i)) s |= (uint8_t)(1u << c); }
    if (s == syn) { *bit[i] = !*bit[i]; return 1; }
  }
  return -1;
}

int dmrBptcCorrect(bool m[196], int &syndromes) {
  syndromes = 0;
  int fixed = 0;
  // columns first (13 bits: rows 0..12), then rows 0..8 (15 bits)
  for (int col = 0; col < 15; col++) {
    bool *b[13];
    for (int r = 0; r < 13; r++) b[r] = &m[1 + r * 15 + col];
    int res = hammingFix(b, 9, H13_9);
    if (res != 0) syndromes++;
    if (res == 1) fixed++;
  }
  for (int row = 0; row < 9; row++) {
    bool *b[15];
    for (int c = 0; c < 15; c++) b[c] = &m[1 + row * 15 + c];
    int res = hammingFix(b, 11, H15_11);
    if (res != 0) syndromes++;
    if (res == 1) fixed++;
  }
  return fixed;
}

// ---- Reed-Solomon (12,9) over GF(2^8) ----------------------------------------------------------
// Field polynomial x^8 + x^4 + x^3 + x^2 + 1, generator g(x) = (x + a)(x + a^2)(x + a^3).
static uint8_t gfExp[512], gfLog[256];
static uint8_t rsGen[4];          // g(x) = x^3 + g[2] x^2 + g[1] x + g[0]
static bool gfReady = false;

static uint8_t gfMul(uint8_t a, uint8_t b) {
  if (a == 0 || b == 0) return 0;
  return gfExp[gfLog[a] + gfLog[b]];
}

static void gfInit() {
  int x = 1;
  for (int i = 0; i < 255; i++) {
    gfExp[i] = (uint8_t)x;
    gfLog[x] = (uint8_t)i;
    x <<= 1;
    if (x & 0x100) x ^= 0x11D;
  }
  for (int i = 255; i < 512; i++) gfExp[i] = gfExp[i - 255];
  // multiply out (x + a^1)(x + a^2)(x + a^3)
  uint8_t g[4] = {1, 0, 0, 0};   // g[0] = constant term
  int deg = 0;
  for (int r = 1; r <= 3; r++) {
    uint8_t root = gfExp[r];
    uint8_t next[4] = {0, 0, 0, 0};
    for (int i = 0; i <= deg; i++) {
      next[i + 1] ^= g[i];               // * x
      next[i] ^= gfMul(g[i], root);      // * root
    }
    deg++;
    memcpy(g, next, sizeof(g));
  }
  memcpy(rsGen, g, sizeof(rsGen));
  gfReady = true;
}

// Systematic parity: remainder of data(x) * x^3 / g(x); parity3[0] = highest degree.
void dmrRs129Parity(const uint8_t data9[9], uint8_t parity3[3]) {
  if (!gfReady) gfInit();
  uint8_t p[3] = {0, 0, 0};
  for (int i = 0; i < 9; i++) {
    uint8_t fb = data9[i] ^ p[0];
    p[0] = p[1] ^ gfMul(fb, rsGen[2]);
    p[1] = p[2] ^ gfMul(fb, rsGen[1]);
    p[2] = gfMul(fb, rsGen[0]);
  }
  memcpy(parity3, p, 3);
}

// ---- Full LC --------------------------------------------------------------------------------------
static void fillLc(const uint8_t b[12], uint8_t dataType, DmrFullLc &lc) {
  lc.flco      = b[0] & 0x3F;
  lc.fid       = b[1];
  lc.options   = b[2];
  lc.dst       = ((uint32_t)b[3] << 16) | ((uint32_t)b[4] << 8) | b[5];
  lc.src       = ((uint32_t)b[6] << 16) | ((uint32_t)b[7] << 8) | b[8];
  lc.groupCall = (lc.flco == 0);
  // CRC mask on the three RS parity bytes (Annex B): voice LC header 0x96, terminator 0x99
  uint8_t mask = (dataType == DMR_DT_TERMINATOR_WITH_LC) ? 0x99 : 0x96;
  uint8_t parity[3];
  dmrRs129Parity(b, parity);
  uint8_t rx[3] = {(uint8_t)(b[9] ^ mask), (uint8_t)(b[10] ^ mask), (uint8_t)(b[11] ^ mask)};
  lc.rsOk = (rx[0] == parity[0] && rx[1] == parity[1] && rx[2] == parity[2]);
  lc.rsReversed = !lc.rsOk && (rx[0] == parity[2] && rx[1] == parity[1] && rx[2] == parity[0]);
  if (lc.rsReversed) lc.rsOk = true;
}

bool dmrDecodeFullLc(const uint8_t burst[33], uint8_t dataType, DmrFullLc &lc) {
  bool bits[196], matrix[196];
  uint8_t b[12];
  dmrExtractInfoBits(burst, bits);
  dmrBptcDeinterleave(bits, matrix);

  // 1. without correction
  dmrBptcExtractData(matrix, b);
  fillLc(b, dataType, lc);
  lc.fecUsed = false;
  lc.fecFixed = 0;
  int syn = 0;
  bool corrected[196];
  memcpy(corrected, matrix, sizeof(corrected));
  int fixed = dmrBptcCorrect(corrected, syn);
  lc.rawSyndromes = (uint8_t)syn;          // on a frame with RS ok this must be 0 (checks the Hamming tables)
  if (lc.rsOk) return true;

  // 2. with Hamming correction
  uint8_t bc[12];
  dmrBptcExtractData(corrected, bc);
  DmrFullLc lc2;
  fillLc(bc, dataType, lc2);
  if (lc2.rsOk) {
    lc2.fecUsed = true;
    lc2.fecFixed = (uint8_t)fixed;
    lc2.rawSyndromes = (uint8_t)syn;
    lc = lc2;
  }
  return lc.rsOk;
}
