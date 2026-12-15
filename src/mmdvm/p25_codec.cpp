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
 * p25_codec.cpp - P25 frame fields and reflector records (see p25_codec.h). No Arduino code here.
 * Ported from fernandofatech's Community Edition fork (9a98529), all credit to him.
 */
#include "src/mmdvm/p25_codec.h"
#include "src/mmdvm/ysf_codec.h"     // Golay (24,12) / (23,12)
#include <string.h>
#include <ctype.h>
#include <initializer_list>

const uint8_t P25_SYNC[P25_SYNC_BYTES] = {0x55, 0x75, 0xF5, 0xFF, 0x77, 0xFF};
const uint8_t P25_NULL_IMBE[P25_IMBE_BYTES] = {0x04, 0x0C, 0xFD, 0x7B, 0xFB, 0x7D, 0xF2, 0x7B, 0x3D, 0x9E, 0x45};

static inline bool getBit(const uint8_t *p, int i) { return (p[i >> 3] >> (7 - (i & 7))) & 1; }
static inline void setBit(uint8_t *p, int i, bool v) {
  uint8_t m = (uint8_t)(0x80 >> (i & 7));
  if (v) p[i >> 3] |= m; else p[i >> 3] &= (uint8_t)~m;
}
static inline bool isStatusBit(int i) { int r = i % 72; return r == 70 || r == 71; }
static int popcount64(uint64_t v) { int n = 0; while (v) { v &= v - 1; n++; } return n; }

int p25Extract(const uint8_t *frame, uint8_t *out, int start, int stop) {
  int n = 0;
  for (int i = start; i < stop; i++) {
    if (isStatusBit(i)) continue;
    setBit(out, n++, getBit(frame, i));
  }
  return n;
}

int p25Insert(const uint8_t *in, uint8_t *frame, int start, int stop) {
  int n = 0;
  for (int i = start; i < stop; i++) {
    if (isStatusBit(i)) continue;
    setBit(frame, i, getBit(in, n++));
  }
  return n;
}

void p25AddStatusBits(uint8_t *frame, int bits) {
  for (int p = 70; p < bits; p += 72) {
    setBit(frame, p, false);
    setBit(frame, p + 1, true);
  }
}

void p25AddSync(uint8_t *frame) { memcpy(frame, P25_SYNC, P25_SYNC_BYTES); }

// ---------------------------------------------------------------------------------------------
// NID: BCH(63,16,23). Generator polynomial of degree 47, coefficients g0..g47.
// ---------------------------------------------------------------------------------------------
static const uint8_t BCH_G[48] = {1, 1, 0, 0, 1, 1, 0, 1, 1, 0, 0, 1, 0, 0, 1, 1, 0, 0, 0, 0, 1, 0, 1, 1,
                                  1, 1, 0, 1, 1, 1, 0, 1, 0, 0, 1, 1, 1, 0, 1, 1, 0, 0, 1, 0, 1, 0, 1, 1};

// 63-bit code word (bit 63 of the result = first bit on air, bit 0 = free for the parity bit)
static uint64_t bchCodeword(uint16_t data16) {
  uint8_t bb[47];
  memset(bb, 0, sizeof(bb));
  // data bit i = bit i on air (0 = first); the remainder of x^47 d(x) / g(x), d(x) = sum d_i x^i
  for (int i = 15; i >= 0; i--) {
    int d = (data16 >> (15 - i)) & 1;
    int fb = d ^ bb[46];
    for (int j = 46; j > 0; j--) bb[j] = (uint8_t)(bb[j - 1] ^ (fb & BCH_G[j]));
    bb[0] = (uint8_t)(fb & BCH_G[0]);
  }
  uint64_t cw = (uint64_t)data16 << 48;
  for (int i = 0; i < 47; i++) if (bb[i]) cw |= 1ULL << (47 - i);
  return cw;
}

uint64_t p25NidCodeword(uint16_t nac, uint8_t duid) {
  uint64_t cw = bchCodeword((uint16_t)(((nac & 0xFFF) << 4) | (duid & 0xF)));
  if (duid == P25_DUID_LDU1 || duid == P25_DUID_LDU2) cw |= 1;
  return cw;
}

void p25NidEncode(uint8_t *frame, uint16_t nac, uint8_t duid) {
  uint64_t cw = p25NidCodeword(nac, duid);
  uint8_t nid[8];
  for (int i = 0; i < 8; i++) nid[i] = (uint8_t)(cw >> (56 - 8 * i));
  p25Insert(nid, frame, 48, 114);
}

int p25NidDecode(const uint8_t *frame, uint16_t nac, uint16_t &gotNac, uint8_t &duid, bool full) {
  uint8_t nid[8];
  p25Extract(frame, nid, 48, 114);
  uint64_t rx = 0;
  for (int i = 0; i < 8; i++) rx = (rx << 8) | nid[i];
  static const uint8_t DUIDS[] = {P25_DUID_LDU1, P25_DUID_LDU2, P25_DUID_TDU, P25_DUID_TDULC, P25_DUID_HDU,
                                  P25_DUID_TSDU, P25_DUID_PDU};
  if (nac != P25_NAC_ANY) {
    for (uint8_t d : DUIDS) {
      int e = popcount64(rx ^ p25NidCodeword(nac, d));
      if (e < 5) { gotNac = nac; duid = d; return e; }
    }
    if (!full) return -1;
  }
  // Maximum likelihood over all code words (the 63 BCH bits; the parity bit is left out)
  static uint64_t rows[16];
  static bool rowsReady = false;
  if (!rowsReady) {
    for (int i = 0; i < 16; i++) rows[i] = bchCodeword((uint16_t)(1u << i));
    rowsReady = true;
  }
  uint64_t r63 = rx & ~1ULL, cw = 0;
  uint32_t gray = 0;
  int best = 64;
  uint16_t bestData = 0;
  for (uint32_t k = 0; k < 65536; k++) {
    if (k) {
      int bit = __builtin_ctz(k);
      gray ^= 1u << bit;
      cw ^= rows[bit];
    }
    int e = popcount64(cw ^ r63);
    if (e < best) { best = e; bestData = (uint16_t)gray; if (!e) break; }
  }
  if (best > 11) return -1;                         // BCH(63,16) corrects up to 11
  gotNac = bestData >> 4;
  duid = bestData & 0xF;
  return best;
}

// ---------------------------------------------------------------------------------------------
// GF(64), primitive polynomial x^6 + x + 1. Reed-Solomon codes with roots a^1 .. a^(n-k).
// ---------------------------------------------------------------------------------------------
static uint8_t gfExp[128], gfLog[64];
static bool gfReady = false;
static void gfInit() {
  if (gfReady) return;
  uint8_t x = 1;
  for (int i = 0; i < 63; i++) {
    gfExp[i] = x;
    gfLog[x] = (uint8_t)i;
    x <<= 1;
    if (x & 0x40) x ^= 0x43;
  }
  for (int i = 63; i < 128; i++) gfExp[i] = gfExp[i - 63];
  gfLog[0] = 0;
  gfReady = true;
}
static inline uint8_t gfMul(uint8_t a, uint8_t b) { return (a && b) ? gfExp[gfLog[a] + gfLog[b]] : 0; }
static inline uint8_t gfDiv(uint8_t a, uint8_t b) { return a ? gfExp[gfLog[a] + 63 - gfLog[b]] : 0; }

void p25RsEncode(uint8_t *hex, int n, int k) {
  gfInit();
  const int np = n - k;
  uint8_t g[17];                                    // generator, g[0] = highest power
  memset(g, 0, sizeof(g));
  g[0] = 1;
  for (int r = 1; r <= np; r++) {                   // multiply by (x - a^r)
    uint8_t root = gfExp[r];
    for (int j = r; j > 0; j--) g[j] ^= gfMul(g[j - 1], root);
  }
  uint8_t par[16];
  memset(par, 0, sizeof(par));
  for (int i = 0; i < k; i++) {
    uint8_t fb = (uint8_t)(hex[i] ^ par[0]);
    for (int j = 0; j < np - 1; j++) par[j] = (uint8_t)(par[j + 1] ^ gfMul(fb, g[j + 1]));
    par[np - 1] = gfMul(fb, g[np]);
  }
  for (int j = 0; j < np; j++) hex[k + j] = par[j];
}

int p25RsDecode(uint8_t *hex, int n, int k) {
  gfInit();
  const int np = n - k, t = np / 2;
  uint8_t s[16];
  bool clean = true;
  for (int j = 0; j < np; j++) {                    // S_j = c(a^(j+1)), c(x) = sum hex[i] x^(n-1-i)
    uint8_t v = 0, a = gfExp[j + 1];
    for (int i = 0; i < n; i++) v = (uint8_t)(gfMul(v, a) ^ (hex[i] & 0x3F));
    s[j] = v;
    if (v) clean = false;
  }
  if (clean) return 0;
  // Berlekamp-Massey
  uint8_t lambda[17], prev[17], tmp[17];
  memset(lambda, 0, sizeof(lambda)); memset(prev, 0, sizeof(prev));
  lambda[0] = prev[0] = 1;
  int L = 0, m = 1;
  uint8_t b = 1;
  for (int r = 0; r < np; r++) {
    uint8_t d = s[r];
    for (int i = 1; i <= L; i++) d ^= gfMul(lambda[i], s[r - i]);
    if (!d) { m++; continue; }
    memcpy(tmp, lambda, sizeof(lambda));
    uint8_t coef = gfDiv(d, b);
    for (int i = 0; i + m <= np; i++) lambda[i + m] ^= gfMul(coef, prev[i]);
    if (2 * L <= r) { L = r + 1 - L; memcpy(prev, tmp, sizeof(prev)); b = d; m = 1; }
    else m++;
  }
  if (L > t) return -1;
  // Omega = S(x) * Lambda(x) mod x^np, S(x) = S1 + S2 x + ...
  uint8_t omega[16];
  for (int i = 0; i < np; i++) {
    uint8_t v = 0;
    for (int j = 0; j <= i && j <= L; j++) v ^= gfMul(lambda[j], s[i - j]);
    omega[i] = v;
  }
  int found = 0;
  for (int i = 0; i < n; i++) {                     // Chien search over the n (shortened) positions
    int pw = n - 1 - i;                             // X = a^pw
    uint8_t xinv = gfExp[(63 - pw) % 63];
    uint8_t v = 0, xp = 1;
    for (int j = 0; j <= L; j++) { v ^= gfMul(lambda[j], xp); xp = gfMul(xp, xinv); }
    if (v) continue;
    uint8_t num = 0, den = 0;
    xp = 1;
    for (int j = 0; j < np; j++) { num ^= gfMul(omega[j], xp); xp = gfMul(xp, xinv); }
    xp = 1;                                         // Lambda'(x): odd terms
    for (int j = 1; j <= L; j += 2) {
      uint8_t pwr = 1;
      for (int q = 0; q < j - 1; q++) pwr = gfMul(pwr, xinv);
      den ^= gfMul(lambda[j], pwr);
    }
    if (!den) return -1;
    hex[i] ^= gfDiv(num, den);                      // first consecutive root a^1: e = Omega / Lambda'
    found++;
  }
  if (found != L) return -1;
  return found;
}

// Bytes <-> hex digits (6 bits, MSB first)
static void bytesToHex(const uint8_t *bytes, uint8_t *hex, int count) {
  for (int i = 0; i < count; i++) {
    uint8_t v = 0;
    for (int b = 0; b < 6; b++) v = (uint8_t)((v << 1) | getBit(bytes, i * 6 + b));
    hex[i] = v;
  }
}
static void hexToBytes(const uint8_t *hex, uint8_t *bytes, int count) {
  for (int i = 0; i < count; i++)
    for (int b = 0; b < 6; b++) setBit(bytes, i * 6 + b, (hex[i] >> (5 - b)) & 1);
}

// ---------------------------------------------------------------------------------------------
// Hamming codes
// ---------------------------------------------------------------------------------------------
void p25Hamming1063Encode(bool *d) {
  d[6] = d[0] ^ d[1] ^ d[2] ^ d[5];
  d[7] = d[0] ^ d[1] ^ d[3] ^ d[5];
  d[8] = d[0] ^ d[2] ^ d[3] ^ d[4];
  d[9] = d[1] ^ d[2] ^ d[3] ^ d[4];
}

bool p25Hamming1063Decode(bool *d) {
  bool c0 = d[0] ^ d[1] ^ d[2] ^ d[5] ^ d[6];
  bool c1 = d[0] ^ d[1] ^ d[3] ^ d[5] ^ d[7];
  bool c2 = d[0] ^ d[2] ^ d[3] ^ d[4] ^ d[8];
  bool c3 = d[1] ^ d[2] ^ d[3] ^ d[4] ^ d[9];
  uint8_t s = (uint8_t)((c0 ? 8 : 0) | (c1 ? 4 : 0) | (c2 ? 2 : 0) | (c3 ? 1 : 0));
  switch (s) {                                      // column of each bit in the parity checks
    case 0xE: d[0] = !d[0]; return true;
    case 0xD: d[1] = !d[1]; return true;
    case 0xB: d[2] = !d[2]; return true;
    case 0x7: d[3] = !d[3]; return true;
    case 0x3: d[4] = !d[4]; return true;
    case 0xC: d[5] = !d[5]; return true;
    case 0x8: d[6] = !d[6]; return true;
    case 0x4: d[7] = !d[7]; return true;
    case 0x2: d[8] = !d[8]; return true;
    case 0x1: d[9] = !d[9]; return true;
    default: return false;
  }
}

void p25Hamming15113Encode(bool *d) {
  d[11] = d[0] ^ d[1] ^ d[2] ^ d[3] ^ d[4] ^ d[5] ^ d[6];
  d[12] = d[0] ^ d[1] ^ d[2] ^ d[3] ^ d[7] ^ d[8] ^ d[9];
  d[13] = d[0] ^ d[1] ^ d[4] ^ d[5] ^ d[7] ^ d[8] ^ d[10];
  d[14] = d[0] ^ d[2] ^ d[4] ^ d[6] ^ d[7] ^ d[9] ^ d[10];
}

bool p25Hamming15113Decode(bool *d) {
  bool p[15];
  memcpy(p, d, sizeof(p));
  p25Hamming15113Encode(p);
  uint8_t s = (uint8_t)(((p[11] != d[11]) ? 8 : 0) | ((p[12] != d[12]) ? 4 : 0) | ((p[13] != d[13]) ? 2 : 0) |
                        ((p[14] != d[14]) ? 1 : 0));
  if (!s) return false;
  // syndrome of a single error in data bit i = its column in the parity checks
  static const uint8_t COL[11] = {0xF, 0xE, 0xD, 0xC, 0xB, 0xA, 0x9, 0x7, 0x6, 0x5, 0x3};
  for (int i = 0; i < 11; i++) if (COL[i] == s) { d[i] = !d[i]; return true; }
  // error in a parity bit (single bit set): nothing to fix in the data
  return true;
}

uint8_t p25LsdParity(uint8_t v) {
  static const uint8_t ROW[8] = {0x39, 0x72, 0xE4, 0xF1, 0xDB, 0x8F, 0x27, 0x4E};
  uint8_t p = 0;
  for (int i = 0; i < 8; i++) if (v & (1 << i)) p ^= ROW[i];
  return p;
}

// ---------------------------------------------------------------------------------------------
// LC / ES words of LDU1 and LDU2: 24 hex digits in six blocks of 4 x Hamming(10,6)
// ---------------------------------------------------------------------------------------------
static const int LC_RANGES[6][2] = {{410, 452}, {600, 640}, {788, 830}, {978, 1020}, {1168, 1208}, {1356, 1398}};

static void lcRead(const uint8_t *frame, uint8_t hex[24]) {
  for (int blk = 0; blk < 6; blk++) {
    uint8_t raw[5];
    p25Extract(frame, raw, LC_RANGES[blk][0], LC_RANGES[blk][1]);
    for (int w = 0; w < 4; w++) {
      bool h[10];
      for (int j = 0; j < 10; j++) h[j] = getBit(raw, w * 10 + j);
      p25Hamming1063Decode(h);
      uint8_t v = 0;
      for (int j = 0; j < 6; j++) v = (uint8_t)((v << 1) | h[j]);
      hex[blk * 4 + w] = v;
    }
  }
}

static void lcWrite(uint8_t *frame, const uint8_t hex[24]) {
  for (int blk = 0; blk < 6; blk++) {
    uint8_t raw[5] = {0, 0, 0, 0, 0};
    for (int w = 0; w < 4; w++) {
      bool h[10];
      for (int j = 0; j < 6; j++) h[j] = (hex[blk * 4 + w] >> (5 - j)) & 1;
      p25Hamming1063Encode(h);
      for (int j = 0; j < 10; j++) setBit(raw, w * 10 + j, h[j]);
    }
    p25Insert(raw, frame, LC_RANGES[blk][0], LC_RANGES[blk][1]);
  }
}

bool p25Ldu1Decode(const uint8_t *frame, P25Lc &lc) {
  uint8_t hex[24], rs[18];
  lcRead(frame, hex);
  int ec = p25RsDecode(hex, 24, 12);
  if (ec < 0 || ec >= 6) return false;
  hexToBytes(hex, rs, 12);
  uint32_t src = ((uint32_t)rs[6] << 16) | ((uint32_t)rs[7] << 8) | rs[8];
  switch (rs[0]) {
    case P25_LCF_GROUP:
      lc.emergency = (rs[2] & 0x80) != 0;
      lc.dst = ((uint32_t)rs[4] << 8) | rs[5];
      break;
    case P25_LCF_PRIVATE:
      lc.emergency = false;
      lc.dst = ((uint32_t)rs[3] << 16) | ((uint32_t)rs[4] << 8) | rs[5];
      break;
    default:
      return false;
  }
  lc.src = src;
  lc.lcf = rs[0];
  lc.mfId = rs[1];
  return true;
}

void p25Ldu1Encode(uint8_t *frame, const P25Lc &lc) {
  uint8_t rs[9];
  memset(rs, 0, sizeof(rs));
  rs[0] = lc.lcf;
  rs[1] = lc.mfId;
  if (lc.lcf == P25_LCF_PRIVATE) {
    rs[3] = (uint8_t)(lc.dst >> 16);
  } else {
    rs[2] = lc.emergency ? 0x80 : 0x00;
  }
  rs[4] = (uint8_t)(lc.dst >> 8);
  rs[5] = (uint8_t)lc.dst;
  rs[6] = (uint8_t)(lc.src >> 16);
  rs[7] = (uint8_t)(lc.src >> 8);
  rs[8] = (uint8_t)lc.src;
  uint8_t hex[24];
  bytesToHex(rs, hex, 12);
  p25RsEncode(hex, 24, 12);
  lcWrite(frame, hex);
}

bool p25Ldu2Decode(const uint8_t *frame, P25Es &es) {
  uint8_t hex[24], rs[12];
  lcRead(frame, hex);
  int ec = p25RsDecode(hex, 24, 16);
  if (ec < 0 || ec >= 4) return false;
  hexToBytes(hex, rs, 16);
  memcpy(es.mi, rs, 9);
  es.algId = rs[9];
  es.kId = (uint16_t)((rs[10] << 8) | rs[11]);
  return true;
}

void p25Ldu2Encode(uint8_t *frame, const P25Es &es) {
  uint8_t rs[12];
  memcpy(rs, es.mi, 9);
  rs[9] = es.algId;
  rs[10] = (uint8_t)(es.kId >> 8);
  rs[11] = (uint8_t)es.kId;
  uint8_t hex[24];
  bytesToHex(rs, hex, 16);
  p25RsEncode(hex, 24, 16);
  lcWrite(frame, hex);
}

// ---------------------------------------------------------------------------------------------
// Header: 36 hex digits, each Golay(18,6) (the lower 18 bits of the (24,12) word of a 6-bit value)
// ---------------------------------------------------------------------------------------------
bool p25HdrDecode(const uint8_t *frame, P25Es &es, uint8_t &mfId, uint16_t &tg) {
  uint8_t raw[81];
  memset(raw, 0, sizeof(raw));
  p25Extract(frame, raw, 114, 780);
  uint8_t hex[36];
  for (int i = 0; i < 36; i++) {
    uint32_t g = 0;
    for (int j = 0; j < 18; j++) g = (g << 1) | getBit(raw, i * 18 + j);
    uint16_t d = 0;
    ysfGolay24Decode(g, d);
    hex[i] = (uint8_t)(d & 0x3F);
  }
  int ec = p25RsDecode(hex, 36, 20);
  if (ec < 0) return false;
  uint8_t rs[15];
  hexToBytes(hex, rs, 20);
  memcpy(es.mi, rs, 9);
  mfId = rs[9];
  es.algId = rs[10];
  es.kId = (uint16_t)((rs[11] << 8) | rs[12]);
  tg = (uint16_t)((rs[13] << 8) | rs[14]);
  return true;
}

void p25HdrEncode(uint8_t *frame, const P25Es &es, uint8_t mfId, uint16_t tg) {
  uint8_t rs[15];
  memcpy(rs, es.mi, 9);
  rs[9] = mfId;
  rs[10] = es.algId;
  rs[11] = (uint8_t)(es.kId >> 8);
  rs[12] = (uint8_t)es.kId;
  rs[13] = (uint8_t)(tg >> 8);
  rs[14] = (uint8_t)tg;
  uint8_t hex[36];
  bytesToHex(rs, hex, 20);
  p25RsEncode(hex, 36, 20);
  uint8_t raw[81];
  memset(raw, 0, sizeof(raw));
  for (int i = 0; i < 36; i++) {
    uint32_t g = ysfGolay24Encode(hex[i]);
    for (int j = 0; j < 18; j++) setBit(raw, i * 18 + j, (g >> (17 - j)) & 1);
  }
  p25Insert(raw, frame, 114, 780);
}

// ---------------------------------------------------------------------------------------------
// Low speed data: 2 x (byte + parity byte), a (16,8) code; decoded to the nearest word (< 4 errors)
// ---------------------------------------------------------------------------------------------
static uint8_t lsdNearest(uint8_t v, uint8_t p) {
  for (int a = 0; a < 256; a++) {
    int e = __builtin_popcount((unsigned)(a ^ v)) + __builtin_popcount((unsigned)(p25LsdParity((uint8_t)a) ^ p));
    if (e < 4) return (uint8_t)a;
  }
  return v;
}

void p25LsdDecode(const uint8_t *frame, uint8_t &lsd1, uint8_t &lsd2) {
  uint8_t l[4];
  p25Extract(frame, l, 1546, 1578);
  lsd1 = lsdNearest(l[0], l[1]);
  lsd2 = lsdNearest(l[2], l[3]);
}

void p25LsdEncode(uint8_t *frame, uint8_t lsd1, uint8_t lsd2) {
  uint8_t l[4] = {lsd1, p25LsdParity(lsd1), lsd2, p25LsdParity(lsd2)};
  p25Insert(l, frame, 1546, 1578);
}

// ---------------------------------------------------------------------------------------------
// IMBE
// ---------------------------------------------------------------------------------------------
static const int IMBE_RANGES[9][2] = {{114, 262}, {262, 410}, {452, 600}, {640, 788}, {830, 978},
                                      {1020, 1168}, {1208, 1356}, {1398, 1546}, {1578, 1726}};

// Interleave: bit i of the code word goes to position imbeInterleave(i) of the 144 bits on air
static inline int imbeInterleave(int i) { int r = i / 24, c = i % 24; return 6 * c + (r ^ (c & 1)); }

static void imbeWhiten(bool *bit, uint32_t c0) {
  uint32_t p = 16 * c0;
  for (int i = 0; i < 114; i++) {
    p = (173 * p + 13849) % 65536;
    if (p >= 32768) bit[i + 23] = !bit[i + 23];
  }
}

int p25ImbeDecode(const uint8_t *frame, int n, uint8_t imbe[P25_IMBE_BYTES]) {
  if (n < 0 || n > 8) return 0;
  uint8_t temp[P25_IMBE_RAW_BYTES];
  p25Extract(frame, temp, IMBE_RANGES[n][0], IMBE_RANGES[n][1]);
  return p25ImbeRawDecode(temp, imbe);
}

int p25ImbeRawDecode(const uint8_t temp[P25_IMBE_RAW_BYTES], uint8_t imbe[P25_IMBE_BYTES]) {
  bool bit[144];
  for (int i = 0; i < 144; i++) bit[i] = getBit(temp, imbeInterleave(i));
  int errs = 0;
  // c0 is not whitened: correct it first, it seeds the whitening of the rest
  auto golay = [&](int at) -> uint16_t {
    uint32_t w = 0;
    for (int j = 0; j < 23; j++) w = (w << 1) | bit[at + j];
    uint16_t d = 0;
    ysfGolay24Decode(w << 1, d);
    uint32_t fixed = ysfGolay24Encode(d) >> 1;
    errs += __builtin_popcount((unsigned)((fixed ^ w) & 0x7FFFFF));
    return d;
  };
  uint16_t c0 = golay(0);
  imbeWhiten(bit, c0);
  uint16_t c1 = golay(23), c2 = golay(46), c3 = golay(69);
  memset(imbe, 0, P25_IMBE_BYTES);
  int o = 0;
  for (uint16_t c : {c0, c1, c2, c3})
    for (int j = 11; j >= 0; j--) setBit(imbe, o++, (c >> j) & 1);
  for (int h = 0; h < 3; h++) {
    bool *b = bit + 92 + h * 15;
    if (p25Hamming15113Decode(b)) errs++;
    for (int j = 0; j < 11; j++) setBit(imbe, o++, b[j]);
  }
  for (int j = 0; j < 7; j++) setBit(imbe, o++, bit[137 + j]);
  return errs;
}

void p25ImbeEncode(uint8_t *frame, int n, const uint8_t imbe[P25_IMBE_BYTES]) {
  if (n < 0 || n > 8) return;
  uint8_t temp[P25_IMBE_RAW_BYTES];
  p25ImbeRawEncode(imbe, temp);
  p25Insert(temp, frame, IMBE_RANGES[n][0], IMBE_RANGES[n][1]);
}

void p25ImbeRawEncode(const uint8_t imbe[P25_IMBE_BYTES], uint8_t temp[P25_IMBE_RAW_BYTES]) {
  bool bit[144];
  uint16_t c[4];
  for (int k = 0; k < 4; k++) {
    c[k] = 0;
    for (int j = 0; j < 12; j++) c[k] = (uint16_t)((c[k] << 1) | getBit(imbe, k * 12 + j));
    uint32_t g = ysfGolay24Encode(c[k]) >> 1;        // 23-bit code word
    for (int j = 0; j < 23; j++) bit[k * 23 + j] = (g >> (22 - j)) & 1;
  }
  for (int h = 0; h < 3; h++) {
    bool *b = bit + 92 + h * 15;
    for (int j = 0; j < 11; j++) b[j] = getBit(imbe, 48 + h * 11 + j);
    p25Hamming15113Encode(b);
  }
  for (int j = 0; j < 7; j++) bit[137 + j] = getBit(imbe, 81 + j);
  imbeWhiten(bit, c[0]);
  memset(temp, 0, P25_IMBE_RAW_BYTES);
  for (int i = 0; i < 144; i++) setBit(temp, imbeInterleave(i), bit[i]);
}

// ---------------------------------------------------------------------------------------------
// Network records
// ---------------------------------------------------------------------------------------------
int p25NetRecordLen(uint8_t type) {
  switch (type) {
    case 0x62: case 0x6B: return 22;
    case 0x63: case 0x6C: return 14;
    case 0x6A: case 0x73: return 16;
    case 0x80: return 17;
    default: return (type >= 0x64 && type <= 0x72) ? 17 : 0;
  }
}

// Offset of the IMBE in record i, and of the record in the 225-byte assembly buffer
static const uint8_t REC_IMBE_AT[9] = {10, 1, 5, 5, 5, 5, 5, 5, 4};
static const uint8_t BUF_IMBE_AT[9] = {10, 26, 55, 80, 105, 130, 155, 180, 204};

int p25NetBuildRecord(uint8_t *out, int i, bool ldu2, const uint8_t *frame, const P25Lc &lc, const P25Es &es,
                      uint8_t lsd1, uint8_t lsd2) {
  if (i < 0 || i > 8) return 0;
  uint8_t type = (uint8_t)((ldu2 ? 0x6B : 0x62) + i);
  int len = p25NetRecordLen(type);
  memset(out, 0, len);
  out[0] = type;
  switch (i) {
    case 0: {                                        // fixed header of the first record
      static const uint8_t H[9] = {0x02, 0x02, 0x0C, 0x0B, 0x12, 0x64, 0x00, 0x00, 0x80};
      memcpy(out + 1, H, 9);
      break;
    }
    case 1: out[13] = 0x02; break;
    case 8: out[1] = lsd1; out[2] = lsd2; out[3] = 0x02; break;
    default: out[16] = 0x02; break;
  }
  if (!ldu2) {
    switch (i) {
      case 2: out[1] = lc.lcf; out[2] = lc.mfId; break;
      case 3: out[1] = (uint8_t)(lc.dst >> 16); out[2] = (uint8_t)(lc.dst >> 8); out[3] = (uint8_t)lc.dst; break;
      case 4: out[1] = (uint8_t)(lc.src >> 16); out[2] = (uint8_t)(lc.src >> 8); out[3] = (uint8_t)lc.src; break;
      case 5: out[1] = 0xF0; out[2] = 0x9D; out[3] = 0x6A; break;
      case 6: out[1] = 0x19; out[2] = 0xD4; out[3] = 0x26; break;
      case 7: out[1] = 0xE0; out[2] = 0xEB; out[3] = 0x7B; break;
    }
  } else {
    switch (i) {
      case 2: case 3: case 4: memcpy(out + 1, es.mi + (i - 2) * 3, 3); break;
      case 5: out[1] = es.algId; out[2] = (uint8_t)(es.kId >> 8); out[3] = (uint8_t)es.kId; break;
      case 6: out[1] = 0xAC; out[2] = 0xB8; out[3] = 0xA4; break;
      case 7: out[1] = 0x9B; out[2] = 0xDC; out[3] = 0x75; break;
    }
  }
  uint8_t imbe[P25_IMBE_BYTES];
  p25ImbeDecode(frame, i, imbe);
  memcpy(out + REC_IMBE_AT[i], imbe, P25_IMBE_BYTES);
  return len;
}

int p25NetBuildEnd(uint8_t *out) {
  memset(out, 0, 17);
  out[0] = 0x80;
  return 17;
}

static void buildCtl(uint8_t *out, uint8_t type, const char *callsign) {
  out[0] = type;
  int i = 0;
  for (; i < 10 && callsign && callsign[i]; i++) out[1 + i] = (uint8_t)toupper((unsigned char)callsign[i]);
  for (; i < 10; i++) out[1 + i] = ' ';
}
void p25BuildPoll(uint8_t out[P25_POLL_LEN], const char *callsign) { buildCtl(out, 0xF0, callsign); }
void p25BuildUnlink(uint8_t out[P25_POLL_LEN], const char *callsign) { buildCtl(out, 0xF1, callsign); }

// ---------------------------------------------------------------------------------------------
// Network -> modem
// ---------------------------------------------------------------------------------------------
void P25NetAssembler::reset() {
  memset(m_ldu1, 0, sizeof(m_ldu1));
  memset(m_ldu2, 0, sizeof(m_ldu2));
  memcpy(m_last, P25_NULL_IMBE, sizeof(m_last));
  m_active = false;
  lc = P25Lc();
  es = P25Es();
  lostImbe = 0;
}

bool P25NetAssembler::pending(const uint8_t *buf) const {
  for (int i = 0; i < 9; i++) if (buf[i * 25]) return true;
  return false;
}

uint8_t *P25NetAssembler::next(int len) {
  uint8_t *b = m_buf[m_n];
  memset(b, 0, P25_LDU_BYTES);
  m_out[m_n] = b;
  m_outLen[m_n] = len;
  m_n++;
  return b;
}

void P25NetAssembler::buildLdu(uint8_t *buf, bool ldu2, uint16_t nac) {
  for (int i = 0; i < 9; i++) {                     // missing voice: repeat the last frame
    if (buf[i * 25] == 0) { memcpy(buf + BUF_IMBE_AT[i], m_last, P25_IMBE_BYTES); lostImbe++; }
    else memcpy(m_last, buf + BUF_IMBE_AT[i], P25_IMBE_BYTES);
  }
  uint8_t *out = next(P25_LDU_BYTES);
  p25AddSync(out);
  p25NidEncode(out, nac, ldu2 ? P25_DUID_LDU2 : P25_DUID_LDU1);
  if (ldu2) p25Ldu2Encode(out, es); else p25Ldu1Encode(out, lc);
  for (int i = 0; i < 9; i++) p25ImbeEncode(out, i, buf + BUF_IMBE_AT[i]);
  p25LsdEncode(out, buf[201], buf[202]);
  p25AddStatusBits(out, P25_LDU_BYTES * 8);
  memset(buf, 0, 225);
}

int P25NetAssembler::add(const uint8_t *rec, int len, uint16_t nac) {
  m_n = 0;
  if (len < 1) return 0;
  uint8_t type = rec[0];
  if (type == 0x80) {
    if (!m_active) return 0;
    uint8_t *term = next(P25_TERM_BYTES);
    p25AddSync(term);
    p25NidEncode(term, nac, P25_DUID_TDU);
    p25AddStatusBits(term, P25_TERM_BYTES * 8);
    m_active = false;
    memset(m_ldu1, 0, sizeof(m_ldu1));
    memset(m_ldu2, 0, sizeof(m_ldu2));
    return m_n;
  }
  int want = p25NetRecordLen(type);
  if (!want || len < want) return 0;
  if (type <= 0x6A) {
    int i = type - 0x62;
    if (m_active && pending(m_ldu2)) buildLdu(m_ldu2, true, nac);     // an LDU2 that never finished
    memcpy(m_ldu1 + i * 25, rec, want);
    if (type == 0x64) { lc.lcf = rec[1]; lc.mfId = rec[2]; }
    if (type == 0x65) lc.dst = ((uint32_t)rec[1] << 16) | ((uint32_t)rec[2] << 8) | rec[3];
    if (type == 0x66) lc.src = ((uint32_t)rec[1] << 16) | ((uint32_t)rec[2] << 8) | rec[3];
    if (type == 0x6A && m_active) buildLdu(m_ldu1, false, nac);
  } else {
    int i = type - 0x6B;
    if (m_active && pending(m_ldu1)) buildLdu(m_ldu1, false, nac);
    memcpy(m_ldu2 + i * 25, rec, want);
    if (type >= 0x6D && type <= 0x6F) memcpy(es.mi + (type - 0x6D) * 3, rec + 1, 3);
    if (type == 0x70) { es.algId = rec[1]; es.kId = (uint16_t)((rec[2] << 8) | rec[3]); }
    if (type == 0x73) {
      if (!m_active) {
        // A call starts on its first complete LDU2 (the LC came with the LDU1 before it): header,
        // that LDU1, then the LDU2, as MMDVMHost does
        m_active = true;
        uint8_t *hdr = next(P25_HDR_BYTES);
        p25AddSync(hdr);
        p25NidEncode(hdr, nac, P25_DUID_HDU);
        P25Es clear;
        p25HdrEncode(hdr, clear, lc.mfId, (uint16_t)lc.dst);
        p25AddStatusBits(hdr, P25_HDR_BYTES * 8);
        buildLdu(m_ldu1, false, nac);
      } else if (pending(m_ldu1)) {
        buildLdu(m_ldu1, false, nac);
      }
      buildLdu(m_ldu2, true, nac);
    }
  }
  return m_n;
}
