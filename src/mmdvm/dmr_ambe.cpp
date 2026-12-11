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
 * dmr_ambe.cpp - see dmr_ambe.h. No Arduino code.
 * ambePrng23, the dmrPos* bit positions and the burst voice layout are from fernandofatech's CE fork
 * (src/mmdvm/ysf2dmr_codec.cpp, https://github.com/fernandofatech); the error count follows MMDVMHost.
 */
#include "src/mmdvm/dmr_ambe.h"
#include "src/mmdvm/ysf_codec.h"     // ysfGolay24Encode / ysfGolay24Decode

static inline bool getBit(const uint8_t *p, int i) { return (p[i >> 3] >> (7 - (i & 7))) & 1; }
static inline int popcount32(uint32_t v) { int n = 0; while (v) { n++; v &= v - 1; } return n; }

// AMBE 3600x2450 scrambling of b: x = 16 * a, then x = (173 x + 13849) mod 65536, top bit per step
static uint32_t ambePrng23(uint16_t a12) {
  uint32_t x = 16u * (a12 & 0xFFF), out = 0;
  for (int i = 0; i < 23; i++) {
    x = (173u * x + 13849u) & 0xFFFFu;
    out = (out << 1) | (x >> 15);
  }
  return out;
}

// 72-bit AMBE frame, read in 18 groups of 4 (ETSI TS 102 361-1 AMBE+2 interleave)
static inline int dmrPosA(int i) { return i < 18 ? 4 * i : 1 + 4 * (i - 18); }        // 24 bits
static inline int dmrPosB(int i) { return i < 12 ? 25 + 4 * i : 2 + 4 * (i - 12); }   // 23 bits

// The 216 voice bits of a burst are bits 0-107 and 156-263 (sync / EMB in between)
static inline int burstVoicePos(int k) { return k < 108 ? k : k + 48; }

uint8_t dmrVoiceBurstErrors(const uint8_t burst[33]) {
  int errors = 0;
  for (int f = 0; f < 3; f++) {
    uint32_t a24 = 0, b23 = 0;
    for (int i = 0; i < 24; i++) a24 = (a24 << 1) | getBit(burst, burstVoicePos(f * 72 + dmrPosA(i)));
    for (int i = 0; i < 23; i++) b23 = (b23 << 1) | getBit(burst, burstVoicePos(f * 72 + dmrPosB(i)));
    uint16_t a = 0, b = 0;
    ysfGolay24Decode(a24, a);
    errors += popcount32((ysfGolay24Encode(a & 0xFFF) ^ a24) & 0xFFFFFFu);
    b23 ^= ambePrng23(a);
    // Golay(23,12): the (24,12) decoder with a made-up parity bit corrects the same 3 errors
    ysfGolay24Decode((b23 << 1) | (uint32_t)(popcount32(b23) & 1), b);
    errors += popcount32(((ysfGolay24Encode(b & 0xFFF) >> 1) ^ b23) & 0x7FFFFFu);
  }
  return (uint8_t)errors;
}
