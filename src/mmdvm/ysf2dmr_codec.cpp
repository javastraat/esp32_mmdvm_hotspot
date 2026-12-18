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
 * ysf2dmr_codec.cpp - C4FM V/D mode 2 <-> DMR voice re-encoding (see ysf2dmr_codec.h). No Arduino code.
 * By Fernando (fernandofatech), from his CE fork (commit 5637ebf).
 */
#include "src/mmdvm/ysf2dmr_codec.h"
#include "src/mmdvm/ysf_codec.h"
#include "src/mmdvm/dmr_encode.h"
#include <string.h>

// ---- bits, MSB first --------------------------------------------------------------------------
static inline bool getBit(const uint8_t *p, int i) { return (p[i >> 3] >> (7 - (i & 7))) & 1; }
static inline void setBit(uint8_t *p, int i, bool v) {
  uint8_t m = (uint8_t)(0x80 >> (i & 7));
  if (v) p[i >> 3] |= m; else p[i >> 3] &= (uint8_t)~m;
}
static inline int parity32(uint32_t v) { int p = 0; while (v) { p ^= 1; v &= v - 1; } return p; }

// ---- AMBE 3600x2450 scrambling of b ---------------------------------------------------------------
// Linear congruential sequence seeded with 16 * a: x = (173 x + 13849) mod 65536, one bit per step
// (the top bit of x). The 23 steps after the seed scramble the 23 bits of b.
uint32_t ambePrng23(uint16_t a12) {
  uint32_t x = 16u * (a12 & 0xFFF), out = 0;
  for (int i = 0; i < 23; i++) {
    x = (173u * x + 13849u) & 0xFFFFu;
    out = (out << 1) | (x >> 15);
  }
  return out;
}

// ---- DMR 72-bit frame: where each code bit goes --------------------------------------------------
// The 72 bits are read in 18 groups of 4; a's 24 code bits fill the first position of every group and
// then the second position of the first 6 groups, b and c continue the same way (ETSI TS 102 361-1,
// AMBE+2 interleave). Position of bit i (MSB first) of each part:
static inline int dmrPosA(int i) { return i < 18 ? 4 * i : 1 + 4 * (i - 18); }        // 24 bits
static inline int dmrPosB(int i) { return i < 12 ? 25 + 4 * i : 2 + 4 * (i - 12); }   // 23 bits
static inline int dmrPosC(int i) { return i < 7 ? 46 + 4 * i : 3 + 4 * (i - 7); }     // 25 bits

void dmrAmbeEncode(const Ambe49 &f, uint8_t out[DMR_AMBE_BYTES]) {
  memset(out, 0, DMR_AMBE_BYTES);
  uint32_t a24 = ysfGolay24Encode(f.a & 0xFFF);                      // Golay(24,12)
  uint32_t b23 = (ysfGolay24Encode(f.b & 0xFFF) >> 1) ^ ambePrng23(f.a);   // Golay(23,12) + PRNG
  for (int i = 0; i < 24; i++) setBit(out, dmrPosA(i), (a24 >> (23 - i)) & 1);
  for (int i = 0; i < 23; i++) setBit(out, dmrPosB(i), (b23 >> (22 - i)) & 1);
  for (int i = 0; i < 25; i++) setBit(out, dmrPosC(i), (f.c >> (24 - i)) & 1);
}

bool dmrAmbeDecode(const uint8_t in[DMR_AMBE_BYTES], Ambe49 &f) {
  uint32_t a24 = 0, b23 = 0, c25 = 0;
  for (int i = 0; i < 24; i++) a24 = (a24 << 1) | getBit(in, dmrPosA(i));
  for (int i = 0; i < 23; i++) b23 = (b23 << 1) | getBit(in, dmrPosB(i));
  for (int i = 0; i < 25; i++) c25 = (c25 << 1) | getBit(in, dmrPosC(i));
  uint16_t a = 0, b = 0;
  bool ok = ysfGolay24Decode(a24, a);
  b23 ^= ambePrng23(a);
  // Golay(23,12): the (24,12) decoder with a made-up parity bit corrects the same 3 errors in the 23
  ysfGolay24Decode((b23 << 1) | (uint32_t)parity32(b23), b);
  f.a = a & 0xFFF;
  f.b = b & 0xFFF;
  f.c = c25 & 0x1FFFFFF;
  return ok;
}

// ---- YSF V/D mode 2 VCH -----------------------------------------------------------------------------
// Same PN sequence as the data channel whitening (ysf_codec.cpp), first 13 bytes
static const uint8_t VCH_WHITENING[YSF_VCH_BYTES] = {0x93, 0xD7, 0x51, 0x21, 0x9C, 0x2F, 0x6C, 0xD0,
                                                     0xEF, 0x0F, 0xF8, 0x3D, 0xF1};
// 26 x 4 interleave: bit i of the de-interleaved word is sent at position (i mod 26) * 4 + i / 26
static inline int vchPos(int i) { return (i % 26) * 4 + i / 26; }

void ysfVchEncode(const Ambe49 &f, uint8_t vch[YSF_VCH_BYTES]) {
  uint8_t w[YSF_VCH_BYTES];
  memset(w, 0, sizeof(w));
  // 27 protected bits, three copies each: a (12), b (12), the top 3 bits of c
  for (int i = 0; i < 27; i++) {
    bool v = i < 12 ? (f.a >> (11 - i)) & 1 : i < 24 ? (f.b >> (23 - i)) & 1 : (f.c >> (24 - (i - 24))) & 1;
    setBit(w, 3 * i, v); setBit(w, 3 * i + 1, v); setBit(w, 3 * i + 2, v);
  }
  for (int i = 0; i < 22; i++) setBit(w, 81 + i, (f.c >> (21 - i)) & 1);   // the other 22 bits of c
  // bit 103 stays 0
  for (int i = 0; i < YSF_VCH_BYTES; i++) w[i] ^= VCH_WHITENING[i];
  memset(vch, 0, YSF_VCH_BYTES);
  for (int i = 0; i < 104; i++) setBit(vch, vchPos(i), getBit(w, i));
}

int ysfVchDecode(const uint8_t vch[YSF_VCH_BYTES], Ambe49 &f) {
  uint8_t w[YSF_VCH_BYTES];
  memset(w, 0, sizeof(w));
  for (int i = 0; i < 104; i++) setBit(w, i, getBit(vch, vchPos(i)));
  for (int i = 0; i < YSF_VCH_BYTES; i++) w[i] ^= VCH_WHITENING[i];
  int votes = 0;
  uint32_t bits27 = 0;
  for (int i = 0; i < 27; i++) {
    int n = getBit(w, 3 * i) + getBit(w, 3 * i + 1) + getBit(w, 3 * i + 2);
    if (n == 1 || n == 2) votes++;
    bits27 = (bits27 << 1) | (n >= 2 ? 1u : 0u);
  }
  uint32_t low22 = 0;
  for (int i = 0; i < 22; i++) low22 = (low22 << 1) | getBit(w, 81 + i);
  f.a = (uint16_t)((bits27 >> 15) & 0xFFF);
  f.b = (uint16_t)((bits27 >> 3) & 0xFFF);
  f.c = ((bits27 & 0x7u) << 22) | low22;
  return votes;
}

// ---- Whole frames --------------------------------------------------------------------------------------
// YSF payload: 5 blocks of 18 bytes from byte 30 (after sync + FICH); in V/D mode 2 each block is
// 5 bytes of data channel then the 13-byte VCH, so every VCH is byte aligned.
static inline int vchOffset(int j) { return YSF_PAYLOAD_OFFSET + 18 * j + 5; }

void ysfDnGetVoice(const uint8_t frame[120], uint8_t vch[YSF_DN_VOICE_PER_FRAME][YSF_VCH_BYTES]) {
  for (int j = 0; j < YSF_DN_VOICE_PER_FRAME; j++) memcpy(vch[j], frame + vchOffset(j), YSF_VCH_BYTES);
}

void ysfDnPutVoice(uint8_t frame[120], const uint8_t vch[YSF_DN_VOICE_PER_FRAME][YSF_VCH_BYTES]) {
  for (int j = 0; j < YSF_DN_VOICE_PER_FRAME; j++) memcpy(frame + vchOffset(j), vch[j], YSF_VCH_BYTES);
}

// DMR burst: the 216 voice bits are bits 0-107 and 156-263 (the sync / EMB + embedded data sit between)
static inline int burstVoicePos(int k) { return k < 108 ? k : k + 48; }

void dmrBurstGetVoice(const uint8_t burst[33], uint8_t ambe[DMR_VOICE_PER_BURST][DMR_AMBE_BYTES]) {
  for (int f = 0; f < DMR_VOICE_PER_BURST; f++) {
    memset(ambe[f], 0, DMR_AMBE_BYTES);
    for (int i = 0; i < 72; i++) setBit(ambe[f], i, getBit(burst, burstVoicePos(f * 72 + i)));
  }
}

void dmrBurstPutVoice(uint8_t burst[33], const uint8_t ambe[DMR_VOICE_PER_BURST][DMR_AMBE_BYTES]) {
  for (int f = 0; f < DMR_VOICE_PER_BURST; f++)
    for (int i = 0; i < 72; i++) setBit(burst, burstVoicePos(f * 72 + i), getBit(ambe[f], i));
}

// ---- Silence ------------------------------------------------------------------------------------------
const uint8_t DMR_AMBE_SILENCE[DMR_AMBE_BYTES] = {0xB9, 0xE8, 0x81, 0x52, 0x61, 0x73, 0x00, 0x2A, 0x6B};

Ambe49 ambeSilence() {
  static Ambe49 s;
  static bool done = false;
  if (!done) { dmrAmbeDecode(DMR_AMBE_SILENCE, s); done = true; }
  return s;
}

void ysfVchSilence(uint8_t vch[YSF_VCH_BYTES]) { ysfVchEncode(ambeSilence(), vch); }

// ---- YSF frames for the radio ----------------------------------------------------------------------------
void ysf2dmrFich(uint8_t fi, uint8_t fn, bool lowDeviation, uint8_t *frame) {
  YsfFich f;
  f.setFi(fi);
  f.b[0] = (uint8_t)((f.b[0] & 0xCF) | (2 << 4));   // CS 2: callsign field type 2 (what MMDVM sends for network audio)
  f.setCm(YSF_CM_GROUP1);
  f.setBn(0);
  f.setBt(0);
  f.setFn(fn);
  f.setFt(YSF2DMR_FRAME_TOTAL);
  f.setDt(YSF_DT_VD2);
  f.setVoip(true);
  f.setMr(YSF_MR_BUSY);
  f.setDev(lowDeviation);
  ysfAddSync(frame);
  ysfFichEncode(f, frame);
}

static void field10(const char *s, uint8_t out[10]) {
  char tmp[10];
  ysfPadCallsign(s ? s : "", tmp);
  memcpy(out, tmp, 10);
}

void ysf2dmrBuildHeader(uint8_t frame[120], bool terminator, const char *src, const char *dst, bool lowDeviation) {
  memset(frame, 0, 120);
  ysf2dmrFich(terminator ? YSF_FI_TERMINATOR : YSF_FI_HEADER, 0, lowDeviation, frame);
  uint8_t csd1[20], csd2[20];
  if (dst && dst[0]) field10(dst, csd1); else memset(csd1, '*', 10);
  field10(src, csd1 + 10);
  memset(csd2, ' ', sizeof(csd2));
  ysfCsdEncode(frame, 0, csd1);
  ysfCsdEncode(frame, 1, csd2);
}

void ysf2dmrBuildVoice(uint8_t frame[120], uint8_t fn, const char *src, const char *dst, const char *down,
                       const uint8_t vch[YSF_DN_VOICE_PER_FRAME][YSF_VCH_BYTES], bool lowDeviation) {
  memset(frame, 0, 120);
  ysf2dmrFich(YSF_FI_COMMS, fn, lowDeviation, frame);
  uint8_t dch[10];
  switch (fn) {
    case 0:  if (dst && dst[0]) field10(dst, dch); else memset(dch, '*', 10); break;
    case 1:  field10(src, dch); break;
    case 2:  field10(down, dch); break;
    default: memset(dch, ' ', 10); break;
  }
  ysfVd2Encode(frame, dch);
  ysfDnPutVoice(frame, vch);
}

// ---- Streams -----------------------------------------------------------------------------------------------
void Ysf2DmrUp::start(uint32_t src, uint32_t dst, uint8_t cc) {
  fifo.clear();
  n = 0;
  colorCode = cc;
  dmrBuildEmbeddedLc(src, dst, true, emb);
}

int Ysf2DmrUp::putFrame(const uint8_t frame[120]) {
  uint8_t vch[YSF_DN_VOICE_PER_FRAME][YSF_VCH_BYTES];
  ysfDnGetVoice(frame, vch);
  int votes = 0;
  for (int j = 0; j < YSF_DN_VOICE_PER_FRAME; j++) {
    Ambe49 f;
    votes += ysfVchDecode(vch[j], f);
    fifo.push(f);                                   // full = 0.6 s behind: the frame is lost
  }
  return votes;
}

bool Ysf2DmrUp::nextBurst(uint8_t burst[33], uint8_t &flags, bool flush) {
  if (fifo.count < DMR_VOICE_PER_BURST && !(flush && (fifo.count > 0 || n != 0))) return false;
  uint8_t voice[DMR_VOICE_PER_BURST * DMR_AMBE_BYTES];
  Ambe49 silence = ambeSilence();
  for (int k = 0; k < DMR_VOICE_PER_BURST; k++) {
    Ambe49 f;
    if (!fifo.pop(f)) f = silence;
    dmrAmbeEncode(f, voice + k * DMR_AMBE_BYTES);
  }
  dmrBuildVoiceBurstWith(n, colorCode, emb, voice, burst);
  flags = n == 0 ? 0x10 : n;
  n = (uint8_t)((n + 1) % 6);
  return true;
}

int Dmr2YsfDown::putBurst(const uint8_t burst[33]) {
  uint8_t ambe[DMR_VOICE_PER_BURST][DMR_AMBE_BYTES];
  dmrBurstGetVoice(burst, ambe);
  int bad = 0;
  for (int k = 0; k < DMR_VOICE_PER_BURST; k++) {
    Ambe49 f;
    if (!dmrAmbeDecode(ambe[k], f)) bad++;
    fifo.push(f);
  }
  return bad;
}

bool Dmr2YsfDown::nextFrame(uint8_t vch[YSF_DN_VOICE_PER_FRAME][YSF_VCH_BYTES], uint8_t &fnOut, bool flush) {
  if (fifo.count < YSF_DN_VOICE_PER_FRAME && !(flush && fifo.count > 0)) return false;
  Ambe49 silence = ambeSilence();
  for (int j = 0; j < YSF_DN_VOICE_PER_FRAME; j++) {
    Ambe49 f;
    if (!fifo.pop(f)) f = silence;
    ysfVchEncode(f, vch[j]);
  }
  fnOut = fn;
  fn = (uint8_t)((fn + 1) % (YSF2DMR_FRAME_TOTAL + 1));
  return true;
}
