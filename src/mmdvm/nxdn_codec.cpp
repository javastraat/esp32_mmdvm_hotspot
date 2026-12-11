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
 * nxdn_codec.cpp - NXDN frame fields and reflector packets (see nxdn_codec.h). No Arduino code here.
 * Ported from fernandofatech's Community Edition fork (9a98529), all credit to him.
 */
#include "src/mmdvm/nxdn_codec.h"
#include "src/mmdvm/ysf_codec.h"     // Golay (24,12) / (23,12)
#include <string.h>
#include <ctype.h>

static inline bool getBit(const uint8_t *p, int i) { return (p[i >> 3] >> (7 - (i & 7))) & 1; }
static inline void setBit(uint8_t *p, int i, bool v) {
  uint8_t m = (uint8_t)(0x80 >> (i & 7));
  if (v) p[i >> 3] |= m; else p[i >> 3] &= (uint8_t)~m;
}

// Scrambling sequence of the air interface (one bit per symbol, the first bit of each dibit)
static const uint8_t SCRAMBLER[NXDN_FRAME_BYTES] = {
  0x00, 0x00, 0x00, 0x82, 0xA0, 0x88, 0x8A, 0x00, 0xA2, 0xA8, 0x82, 0x8A, 0x82, 0x02, 0x20, 0x08,
  0x8A, 0x20, 0xAA, 0xA2, 0x82, 0x08, 0x22, 0x8A, 0xAA, 0x08, 0x28, 0x88, 0x28, 0x28, 0x00, 0x0A,
  0x02, 0x82, 0x20, 0x28, 0x82, 0x2A, 0xAA, 0x20, 0x22, 0x80, 0xA8, 0x8A, 0x08, 0xA0, 0xAA, 0x02};

void nxdnAddSync(uint8_t *frame) {
  frame[0] = 0xCD;
  frame[1] = 0xF5;
  frame[2] = (uint8_t)((frame[2] & 0x0F) | 0x90);
}

bool nxdnHasSync(const uint8_t *frame, int maxErrs) {
  int e = __builtin_popcount((unsigned)(frame[0] ^ 0xCD)) + __builtin_popcount((unsigned)(frame[1] ^ 0xF5)) +
          __builtin_popcount((unsigned)((frame[2] ^ 0x90) & 0xF0));
  return e <= maxErrs;
}

void nxdnScramble(uint8_t *frame) {
  for (int i = 0; i < NXDN_FRAME_BYTES; i++) frame[i] ^= SCRAMBLER[i];
}

uint8_t nxdnCrc6(const uint8_t *in, int bits) {
  uint8_t crc = 0x3F;
  for (int i = 0; i < bits; i++) {
    bool fb = getBit(in, i) ^ ((crc & 0x20) != 0);
    crc = (uint8_t)(crc << 1);
    if (fb) crc ^= 0x27;
  }
  return crc & 0x3F;
}

uint16_t nxdnCrc12(const uint8_t *in, int bits) {
  uint16_t crc = 0xFFF;
  for (int i = 0; i < bits; i++) {
    bool fb = getBit(in, i) ^ ((crc & 0x800) != 0);
    crc = (uint16_t)(crc << 1);
    if (fb) crc ^= 0x80F;
  }
  return crc & 0xFFF;
}

static void putField(uint8_t *p, int at, uint32_t v, int bits) {
  for (int i = 0; i < bits; i++) setBit(p, at + i, (v >> (bits - 1 - i)) & 1);
}
static uint32_t getField(const uint8_t *p, int at, int bits) {
  uint32_t v = 0;
  for (int i = 0; i < bits; i++) v = (v << 1) | getBit(p, at + i);
  return v;
}

// ---------------------------------------------------------------------------------------------
// Convolutional code K=5: g1 = 1 + D^3 + D^4, g2 = 1 + D + D^2 + D^4
// ---------------------------------------------------------------------------------------------
void nxdnConvEncode(const uint8_t *in, uint8_t *out, int bits) {
  uint8_t s = 0;                                    // bit 0 = previous input (D), bit 3 = D^4
  for (int i = 0; i < bits; i++) {
    uint8_t d = getBit(in, i);
    uint8_t d1 = s & 1, d2 = (s >> 1) & 1, d3 = (s >> 2) & 1, d4 = (s >> 3) & 1;
    setBit(out, 2 * i, d ^ d3 ^ d4);
    setBit(out, 2 * i + 1, d ^ d1 ^ d2 ^ d4);
    s = (uint8_t)(((s << 1) | d) & 0xF);
  }
}

void nxdnConvDecode(const uint8_t *soft, int bits, uint8_t *out) {
  // Viterbi over 16 states, the code word ends in state 0 (four tail bits). Soft value 0 / 2 = a
  // received bit, 1 = punctured (no information).
  static const uint16_t INF = 0x3FFF;
  uint16_t pm[16], nm[16];
  uint16_t dec[100];
  for (int s = 0; s < 16; s++) pm[s] = s ? INF : 0;
  for (int i = 0; i < bits && i < 100; i++) {
    uint8_t s0 = soft[2 * i], s1 = soft[2 * i + 1];
    uint16_t d = 0;
    for (int ns = 0; ns < 16; ns++) {
      uint8_t in = ns & 1;
      uint16_t best = INF;
      uint8_t pick = 0;
      for (uint8_t x = 0; x < 2; x++) {
        uint8_t s = (uint8_t)((ns >> 1) | (x << 3));
        if (pm[s] >= INF) continue;
        uint8_t d1 = s & 1, d2 = (s >> 1) & 1, d3 = (s >> 2) & 1, d4 = (s >> 3) & 1;
        uint8_t g1 = (uint8_t)((in ^ d3 ^ d4) * 2), g2 = (uint8_t)((in ^ d1 ^ d2 ^ d4) * 2);
        uint16_t m = (uint16_t)(pm[s] + (g1 > s0 ? g1 - s0 : s0 - g1) + (g2 > s1 ? g2 - s1 : s1 - g2));
        if (m < best) { best = m; pick = x; }
      }
      nm[ns] = best;
      if (pick) d |= (uint16_t)(1u << ns);
    }
    dec[i] = d;
    memcpy(pm, nm, sizeof(pm));
  }
  uint8_t s = 0;
  for (int i = bits - 1; i >= 0; i--) {
    setBit(out, i, s & 1);
    uint8_t x = (dec[i] >> s) & 1;
    s = (uint8_t)((s >> 1) | (x << 3));
  }
}

// ---------------------------------------------------------------------------------------------
// LICH
// ---------------------------------------------------------------------------------------------
static bool lichParity(uint8_t l) { uint8_t t = l & 0xF0; return t == 0x80 || t == 0xB0; }

uint8_t nxdnLichMake(uint8_t rfct, uint8_t usc, uint8_t option, bool outbound) {
  uint8_t l = (uint8_t)(((rfct & 3) << 6) | ((usc & 3) << 4) | ((option & 3) << 2) | (outbound ? 2 : 0));
  return (uint8_t)(l | (lichParity(l) ? 1 : 0));
}

bool nxdnLichDecode(const uint8_t *frame, uint8_t &lich) {
  uint8_t l = 0;
  for (int i = 0; i < 8; i++) l = (uint8_t)((l << 1) | getBit(frame, 20 + 2 * i));
  lich = l;
  return (bool)(l & 1) == lichParity(l);
}

void nxdnLichEncode(uint8_t *frame, uint8_t lich) {
  lich = (uint8_t)((lich & 0xFE) | (lichParity(lich) ? 1 : 0));
  for (int i = 0; i < 8; i++) {
    setBit(frame, 20 + 2 * i, (lich >> (7 - i)) & 1);
    setBit(frame, 21 + 2 * i, true);
  }
}

// ---------------------------------------------------------------------------------------------
// SACCH and FACCH1
// ---------------------------------------------------------------------------------------------
static inline int sacchPos(int i) { return 36 + (i % 12) * 5 + i / 12; }
static inline int facchPos(int i) { return (i % 16) * 9 + i / 16; }
static inline bool sacchPunctured(int n) { return n % 6 == 5; }   // 5, 11, ... 71
static inline bool facchPunctured(int n) { return n % 4 == 1; }   // 1, 5, ... 189

bool nxdnSacchDecode(const uint8_t *frame, uint8_t raw[4]) {
  uint8_t soft[72];
  int k = 0;
  for (int n = 0; n < 72; n++) soft[n] = sacchPunctured(n) ? 1 : (getBit(frame, sacchPos(k++)) ? 2 : 0);
  uint8_t data[5] = {0, 0, 0, 0, 0};
  nxdnConvDecode(soft, 36, data);
  memcpy(raw, data, 4);
  return nxdnCrc6(raw, 26) == getField(raw, 26, 6);
}

void nxdnSacchEncode(uint8_t *frame, const uint8_t raw[4]) {
  uint8_t t[5] = {0, 0, 0, 0, 0};
  memcpy(t, raw, 4);
  putField(t, 26, nxdnCrc6(t, 26), 6);
  putField(t, 32, 0, 8);                            // tail
  uint8_t enc[9];
  memset(enc, 0, sizeof(enc));
  nxdnConvEncode(t, enc, 36);
  int k = 0;
  for (int n = 0; n < 72; n++) if (!sacchPunctured(n)) setBit(frame, sacchPos(k++), getBit(enc, n));
}

void nxdnSacchMake(uint8_t raw[4], uint8_t structure, uint8_t ran, const uint8_t data3[3]) {
  memset(raw, 0, 4);
  raw[0] = (uint8_t)(((structure & 3) << 6) | (ran & 0x3F));
  for (int i = 0; i < 18; i++) setBit(raw, 8 + i, getBit(data3, i));
  putField(raw, 26, nxdnCrc6(raw, 26), 6);
}

void nxdnSacchSetRan(uint8_t raw[4], uint8_t ran) {
  raw[0] = (uint8_t)((raw[0] & 0xC0) | (ran & 0x3F));
  putField(raw, 26, nxdnCrc6(raw, 26), 6);
}

bool nxdnFacch1Decode(const uint8_t *frame, int offset, uint8_t raw[12]) {
  uint8_t soft[192];
  int k = 0;
  for (int n = 0; n < 192; n++) soft[n] = facchPunctured(n) ? 1 : (getBit(frame, offset + facchPos(k++)) ? 2 : 0);
  uint8_t data[12];
  memset(data, 0, sizeof(data));
  nxdnConvDecode(soft, 96, data);
  memcpy(raw, data, 12);
  putField(raw, 92, 0, 4);
  return nxdnCrc12(raw, 80) == getField(raw, 80, 12);
}

void nxdnFacch1Encode(uint8_t *frame, int offset, const uint8_t raw[12]) {
  uint8_t t[12];
  memset(t, 0, sizeof(t));
  memcpy(t, raw, 10);
  putField(t, 80, nxdnCrc12(t, 80), 12);
  uint8_t enc[24];
  memset(enc, 0, sizeof(enc));
  nxdnConvEncode(t, enc, 96);
  int k = 0;
  for (int n = 0; n < 192; n++) if (!facchPunctured(n)) setBit(frame, offset + facchPos(k++), getBit(enc, n));
}

void NxdnLayer3::put(const uint8_t *in, int bits, int at) {
  for (int i = 0; i < bits; i++) setBit(d, at + i, getBit(in, i));
}

// ---------------------------------------------------------------------------------------------
// AMBE
// ---------------------------------------------------------------------------------------------
static inline int aPos(int i) { return i < 18 ? 4 * i : 4 * (i - 18) + 1; }
static inline int bPos(int i) { return i < 12 ? 25 + 4 * i : 4 * (i - 12) + 2; }
static inline int cPos(int i) { return i < 7 ? 46 + 4 * i : 4 * (i - 7) + 3; }

static uint32_t ambePrng(uint32_t a12) {             // 24 bits of the whitening of b, seeded by a
  uint32_t p = 16 * a12, r = 0;
  for (int i = 0; i < 24; i++) {
    p = (173 * p + 13849) % 65536;
    r = (r << 1) | (p >= 32768 ? 1u : 0u);
  }
  return r;
}

static int ambeDecodeOne(const uint8_t *in, uint8_t *out, int at) {
  uint32_t a = 0, b = 0, c = 0;
  for (int i = 0; i < 24; i++) a = (a << 1) | getBit(in, aPos(i));
  for (int i = 0; i < 23; i++) b = (b << 1) | getBit(in, bPos(i));
  for (int i = 0; i < 25; i++) c = (c << 1) | getBit(in, cPos(i));
  uint16_t a12 = 0, b12 = 0;
  ysfGolay24Decode(a, a12);
  int errs = __builtin_popcount((unsigned)((ysfGolay24Encode(a12) ^ a) & 0xFFFFFF));
  b ^= ambePrng(a12) >> 1;
  ysfGolay24Decode(b << 1, b12);
  errs += __builtin_popcount((unsigned)(((ysfGolay24Encode(b12) >> 1) ^ b) & 0x7FFFFF));
  putField(out, at, a12, 12);
  putField(out, at + 12, b12, 12);
  putField(out, at + 24, c, 25);
  return errs;
}

static void ambeEncodeOne(const uint8_t *in, int at, uint8_t *out) {
  uint32_t a12 = getField(in, at, 12), b12 = getField(in, at + 12, 12), c = getField(in, at + 24, 25);
  uint32_t a = ysfGolay24Encode((uint16_t)a12);
  uint32_t b = (ysfGolay24Encode((uint16_t)b12) >> 1) ^ (ambePrng(a12) >> 1);
  for (int i = 0; i < 24; i++) setBit(out, aPos(i), (a >> (23 - i)) & 1);
  for (int i = 0; i < 23; i++) setBit(out, bPos(i), (b >> (22 - i)) & 1);
  for (int i = 0; i < 25; i++) setBit(out, cPos(i), (c >> (24 - i)) & 1);
}

int nxdnAmbeDecode(const uint8_t *air18, uint8_t net14[14]) {
  memset(net14, 0, 14);
  return ambeDecodeOne(air18, net14, 0) + ambeDecodeOne(air18 + 9, net14, 49);
}

void nxdnAmbeEncode(const uint8_t *net14, uint8_t *air18) {
  ambeEncodeOne(net14, 0, air18);
  ambeEncodeOne(net14, 49, air18 + 9);
}

// ---------------------------------------------------------------------------------------------
// Radio -> network
// ---------------------------------------------------------------------------------------------
static const uint8_t SACCH_IDLE[3] = {NXDN_MSG_IDLE, 0x00, 0x00};
static const int VOICE_AT = 12;                      // byte of the first AMBE frame

static void facchRawFromL3(const NxdnLayer3 &l3, uint8_t raw[12]) {
  memset(raw, 0, 12);
  memcpy(raw, l3.d, 10);
  putField(raw, 80, nxdnCrc12(raw, 80), 12);
}

void NxdnRfCall::headerNet(uint8_t *net, uint8_t ran, uint8_t lich) {
  memset(net, 0, NXDN_NET_DATA);
  net[0] = lich;
  nxdnSacchMake(net + 1, NXDN_SR_SINGLE, ran, SACCH_IDLE);
  facchRawFromL3(m_l3, net + 5);
  memcpy(net + 19, net + 5, 12);
}

void NxdnRfCall::trailerNet(uint8_t net[NXDN_NET_DATA], uint8_t ran, uint16_t dst) {
  NxdnLayer3 keep = m_l3;
  m_l3.d[0] = (uint8_t)((m_l3.d[0] & 0xC0) | NXDN_MSG_TX_REL);
  m_l3.d[5] = (uint8_t)(dst >> 8);
  m_l3.d[6] = (uint8_t)dst;
  headerNet(net, ran, nxdnLichMake(NXDN_RFCT_RDCH, NXDN_USC_SACCH_NS, NXDN_STEAL_FACCH, false));
  m_l3 = keep;
}

void NxdnRfCall::voiceToNet(const uint8_t *frame, uint8_t lich, const uint8_t sacch[4], bool sacchOk, uint8_t *net) {
  (void)sacchOk;
  memset(net, 0, NXDN_NET_DATA);
  uint8_t option = nxdnLichOption(lich);
  net[0] = nxdnLichMake(NXDN_RFCT_RDCH, NXDN_USC_SACCH_SS, option, false);
  memcpy(net + 1, sacch, 4);
  uint8_t raw[12];
  switch (option) {
    case NXDN_STEAL_NONE:
      ambeErrors += nxdnAmbeDecode(frame + VOICE_AT, net + 5);
      ambeErrors += nxdnAmbeDecode(frame + VOICE_AT + 18, net + 19);
      break;
    case NXDN_STEAL_FACCH1_1:
      nxdnFacch1Decode(frame, NXDN_FACCH1_AT1, raw);
      putField(raw, 80, nxdnCrc12(raw, 80), 12);
      memcpy(net + 5, raw, 12);
      ambeErrors += nxdnAmbeDecode(frame + VOICE_AT + 18, net + 19);
      break;
    case NXDN_STEAL_FACCH1_2:
      ambeErrors += nxdnAmbeDecode(frame + VOICE_AT, net + 5);
      nxdnFacch1Decode(frame, NXDN_FACCH1_AT2, raw);
      putField(raw, 80, nxdnCrc12(raw, 80), 12);
      memcpy(net + 19, raw, 12);
      break;
    default:
      nxdnFacch1Decode(frame, NXDN_FACCH1_AT1, raw);
      putField(raw, 80, nxdnCrc12(raw, 80), 12);
      memcpy(net + 5, raw, 12);
      nxdnFacch1Decode(frame, NXDN_FACCH1_AT2, raw);
      putField(raw, 80, nxdnCrc12(raw, 80), 12);
      memcpy(net + 19, raw, 12);
      break;
  }
}

NxdnRfCall::Result NxdnRfCall::process(const uint8_t *frame, uint8_t ran, uint8_t net[NXDN_NET_DATA],
                                       uint8_t net2[NXDN_NET_DATA]) {
  uint8_t lich;
  if (!nxdnLichDecode(frame, lich)) return NONE;
  uint8_t usc = nxdnLichUsc(lich), option = nxdnLichOption(lich);
  if (usc == NXDN_USC_UDCH || nxdnLichRfct(lich) != NXDN_RFCT_RDCH) return NONE;   // data / control: not handled
  uint8_t sacch[4];
  bool sacchOk = nxdnSacchDecode(frame, sacch);
  if (sacchOk) {
    uint8_t r = nxdnSacchRan(sacch);
    if (r != ran && r != 0) return WRONG_RAN;
  } else if (!m_active) {
    return NONE;
  }

  if (usc == NXDN_USC_SACCH_NS) {
    // Header or trailer: the FACCH1 (sent twice) carries VCALL or TX_REL
    uint8_t raw[12];
    if (!nxdnFacch1Decode(frame, NXDN_FACCH1_AT1, raw) && !nxdnFacch1Decode(frame, NXDN_FACCH1_AT2, raw)) return NONE;
    NxdnLayer3 l3;
    memcpy(l3.d, raw, 10);
    uint8_t type = l3.type();
    if (type == NXDN_MSG_TX_REL) {
      if (!m_active) { reset(); return NONE; }
    } else if (type != NXDN_MSG_VCALL) {
      return NONE;
    }
    m_l3 = l3;
    headerNet(net, ran, nxdnLichMake(NXDN_RFCT_RDCH, NXDN_USC_SACCH_NS, NXDN_STEAL_FACCH, false));
    if (type == NXDN_MSG_TX_REL) { m_active = false; m_mask = 0; return TRAILER; }
    m_active = true;
    return HEADER;
  }

  bool late = false;
  if (!m_active) {
    // Late entry: the caller comes from a FACCH1 in the frame or from a full SACCH superframe
    uint8_t raw[12];
    bool valid = false;
    if (option == NXDN_STEAL_FACCH) valid = nxdnFacch1Decode(frame, NXDN_FACCH1_AT1, raw) || nxdnFacch1Decode(frame, NXDN_FACCH1_AT2, raw);
    else if (option == NXDN_STEAL_FACCH1_1) valid = nxdnFacch1Decode(frame, NXDN_FACCH1_AT1, raw);
    else if (option == NXDN_STEAL_FACCH1_2) valid = nxdnFacch1Decode(frame, NXDN_FACCH1_AT2, raw);
    if (valid) {
      NxdnLayer3 l3;
      memcpy(l3.d, raw, 10);
      if (l3.type() != NXDN_MSG_VCALL) return NONE;
      m_l3 = l3;
    } else {
      if (!sacchOk) return NONE;
      uint8_t data[3] = {0, 0, 0};
      for (int i = 0; i < 18; i++) setBit(data, i, getBit(sacch, 8 + i));
      switch (nxdnSacchStructure(sacch)) {
        case NXDN_SR_1_4: m_l3 = NxdnLayer3(); m_l3.put(data, 18, 0); m_mask = m_l3.type() == NXDN_MSG_VCALL ? 1 : 0; break;
        case NXDN_SR_2_4: m_mask |= 2; m_l3.put(data, 18, 18); break;
        case NXDN_SR_3_4: m_mask |= 4; m_l3.put(data, 18, 36); break;
        default:          m_mask |= 8; m_l3.put(data, 18, 54); break;
      }
      if (m_mask != 0x0F || m_l3.type() != NXDN_MSG_VCALL) return NONE;
    }
    m_active = true;
    late = true;
    headerNet(net, ran, nxdnLichMake(NXDN_RFCT_RDCH, NXDN_USC_SACCH_NS, NXDN_STEAL_FACCH, false));
  }
  if (sacchOk) nxdnSacchSetRan(sacch, ran);
  voiceToNet(frame, lich, sacch, sacchOk, late ? net2 : net);
  return late ? LATE_HEADER : VOICE;
}

// ---------------------------------------------------------------------------------------------
// Network -> radio
// ---------------------------------------------------------------------------------------------
static void startFrame(uint8_t *frame, uint8_t lich) {
  memset(frame, 0, NXDN_FRAME_BYTES);
  nxdnAddSync(frame);
  nxdnLichEncode(frame, (uint8_t)(lich & 0xFD));     // simplex hotspot: inbound direction
}

bool NxdnNetCall::process(const uint8_t net[NXDN_NET_DATA], uint8_t ran, uint8_t frame[NXDN_FRAME_BYTES],
                          uint8_t hdr[NXDN_FRAME_BYTES], bool &hdrMade, bool &end) {
  hdrMade = false;
  end = false;
  uint8_t lich = net[0];
  uint8_t usc = nxdnLichUsc(lich), option = nxdnLichOption(lich);
  if (usc == NXDN_USC_UDCH) return false;
  uint8_t sacch[4];
  if (usc == NXDN_USC_SACCH_NS) {
    NxdnLayer3 l3;
    memcpy(l3.d, net + 5, 10);
    uint8_t type = l3.type();
    if (type == NXDN_MSG_TX_REL && !m_active) return false;
    if (type == NXDN_MSG_VCALL && m_active) return false;
    if (type != NXDN_MSG_TX_REL && type != NXDN_MSG_VCALL) return false;
    startFrame(frame, lich);
    nxdnSacchMake(sacch, NXDN_SR_SINGLE, ran, SACCH_IDLE);
    nxdnSacchEncode(frame, sacch);
    nxdnFacch1Encode(frame, NXDN_FACCH1_AT1, net + 5);
    nxdnFacch1Encode(frame, NXDN_FACCH1_AT2, net + 5);
    nxdnScramble(frame);
    if (type == NXDN_MSG_TX_REL) { m_active = false; m_mask = 0; end = true; }
    else { m_active = true; m_l3 = l3; }
    return true;
  }
  if (!m_active) {
    switch ((net[1] >> 6) & 3) {
      case NXDN_SR_1_4: m_l3 = NxdnLayer3(); m_l3.put(net + 2, 18, 0); m_mask = m_l3.type() == NXDN_MSG_VCALL ? 1 : 0; break;
      case NXDN_SR_2_4: m_mask |= 2; m_l3.put(net + 2, 18, 18); break;
      case NXDN_SR_3_4: m_mask |= 4; m_l3.put(net + 2, 18, 36); break;
      default:          m_mask |= 8; m_l3.put(net + 2, 18, 54); break;
    }
    if (m_mask != 0x0F || m_l3.type() != NXDN_MSG_VCALL) return false;
    m_active = true;
    // made-up header so the radio opens the call
    startFrame(hdr, nxdnLichMake(NXDN_RFCT_RDCH, NXDN_USC_SACCH_NS, NXDN_STEAL_FACCH, false));
    nxdnSacchMake(sacch, NXDN_SR_SINGLE, ran, SACCH_IDLE);
    nxdnSacchEncode(hdr, sacch);
    uint8_t raw[12];
    facchRawFromL3(m_l3, raw);
    nxdnFacch1Encode(hdr, NXDN_FACCH1_AT1, raw);
    nxdnFacch1Encode(hdr, NXDN_FACCH1_AT2, raw);
    nxdnScramble(hdr);
    hdrMade = true;
  }
  startFrame(frame, lich);
  memcpy(sacch, net + 1, 4);
  nxdnSacchSetRan(sacch, ran);
  nxdnSacchEncode(frame, sacch);
  switch (option) {
    case NXDN_STEAL_NONE:
      nxdnAmbeEncode(net + 5, frame + VOICE_AT);
      nxdnAmbeEncode(net + 19, frame + VOICE_AT + 18);
      break;
    case NXDN_STEAL_FACCH1_1:
      nxdnFacch1Encode(frame, NXDN_FACCH1_AT1, net + 5);
      nxdnAmbeEncode(net + 19, frame + VOICE_AT + 18);
      break;
    case NXDN_STEAL_FACCH1_2:
      nxdnAmbeEncode(net + 5, frame + VOICE_AT);
      nxdnFacch1Encode(frame, NXDN_FACCH1_AT2, net + 19);
      break;
    default:
      nxdnFacch1Encode(frame, NXDN_FACCH1_AT1, net + 5);
      nxdnFacch1Encode(frame, NXDN_FACCH1_AT2, net + 19);
      break;
  }
  nxdnScramble(frame);
  return true;
}

// ---------------------------------------------------------------------------------------------
// Network packets
// ---------------------------------------------------------------------------------------------
static void buildCtl(uint8_t *out, const char *tag, const char *callsign, uint16_t tg) {
  memcpy(out, tag, 5);
  int i = 0;
  for (; i < 10 && callsign && callsign[i]; i++) out[5 + i] = (uint8_t)toupper((unsigned char)callsign[i]);
  for (; i < 10; i++) out[5 + i] = ' ';
  out[15] = (uint8_t)(tg >> 8);
  out[16] = (uint8_t)tg;
}
void nxdnBuildPoll(uint8_t out[NXDN_POLL_LEN], const char *callsign, uint16_t tg) { buildCtl(out, "NXDNP", callsign, tg); }
void nxdnBuildUnlink(uint8_t out[NXDN_POLL_LEN], const char *callsign, uint16_t tg) { buildCtl(out, "NXDNU", callsign, tg); }

void nxdnBuildData(uint8_t out[NXDN_PACKET_LEN], uint16_t src, uint16_t dst, bool group, const uint8_t data[NXDN_NET_DATA]) {
  memcpy(out, "NXDND", 5);
  out[5] = (uint8_t)(src >> 8);
  out[6] = (uint8_t)src;
  out[7] = (uint8_t)(dst >> 8);
  out[8] = (uint8_t)dst;
  uint8_t f = group ? 0x01 : 0x00;
  if (data[0] == 0x81 || data[0] == 0x83) {          // voice header / trailer
    if (data[5] == NXDN_MSG_VCALL) f |= 0x04;
    if (data[5] == NXDN_MSG_TX_REL) f |= 0x08;
  }
  out[9] = f;
  memcpy(out + 10, data, NXDN_NET_DATA);
}

bool nxdnParseData(const uint8_t *pkt, int len, NxdnPacket &p) {
  if (len != NXDN_PACKET_LEN || memcmp(pkt, "NXDND", 5) != 0) return false;
  p.src = (uint16_t)((pkt[5] << 8) | pkt[6]);
  p.dst = (uint16_t)((pkt[7] << 8) | pkt[8]);
  p.group = (pkt[9] & 0x01) != 0;
  p.data = pkt + 10;
  return true;
}

bool nxdnIsPoll(const uint8_t *pkt, int len) { return len == NXDN_POLL_LEN && memcmp(pkt, "NXDNP", 5) == 0; }
