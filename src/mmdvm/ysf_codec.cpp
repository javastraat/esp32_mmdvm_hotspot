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
 * ysf_codec.cpp - YSF frame fields and network packets (see ysf_codec.h). No Arduino code here.
 * Written by Fernando (fernandofatech) for this project (multi-mode core and YSF reflectors, PR #12),
 * all credit to him.
 */
#include "src/mmdvm/ysf_codec.h"
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#if defined(ARDUINO) && __has_include(<esp_heap_caps.h>)
#include <esp_heap_caps.h>
#define YSF_TABLE_ALLOC(n) heap_caps_malloc_prefer((n), 2, MALLOC_CAP_SPIRAM, MALLOC_CAP_DEFAULT)
#else
#define YSF_TABLE_ALLOC(n) malloc(n)
#endif

const uint8_t YSF_SYNC[YSF_SYNC_LEN] = {0xD4, 0x71, 0xC9, 0x63, 0x4D};

// Whitening of the data channel (fixed sequence of the air interface)
static const uint8_t WHITENING[20] = {0x93, 0xD7, 0x51, 0x21, 0x9C, 0x2F, 0x6C, 0xD0, 0xEF, 0x0F,
                                      0xF8, 0x3D, 0xF1, 0x73, 0x20, 0x94, 0xED, 0x1E, 0x7C, 0xD8};

static inline bool getBit(const uint8_t *p, int i) { return (p[i >> 3] >> (7 - (i & 7))) & 1; }
static inline void setBit(uint8_t *p, int i, bool v) {
  uint8_t m = (uint8_t)(0x80 >> (i & 7));
  if (v) p[i >> 3] |= m; else p[i >> 3] &= (uint8_t)~m;
}

// ---------------------------------------------------------------------------------------------
// Golay (24,12): the (23,12) cyclic code with g(x) = x^11 + x^10 + x^6 + x^5 + x^4 + x^2 + 1 plus an
// overall parity bit. Code word = data(12) | check(11) | parity(1).
// ---------------------------------------------------------------------------------------------
static const uint32_t GOLAY_GEN = 0xC75;

static uint32_t golayRemainder(uint32_t v23) {          // v23 mod g(x), v23 < 2^23
  for (int bit = 22; bit >= 11; bit--)
    if (v23 & (1UL << bit)) v23 ^= GOLAY_GEN << (bit - 11);
  return v23 & 0x7FF;
}

static int popcount32(uint32_t v) { int n = 0; while (v) { v &= v - 1; n++; } return n; }

uint32_t ysfGolay24Encode(uint16_t data12) {
  uint32_t d = data12 & 0xFFF;
  uint32_t cw23 = (d << 11) | golayRemainder(d << 11);
  uint32_t cw24 = cw23 << 1;
  if (popcount32(cw23) & 1) cw24 |= 1;
  return cw24;
}

// Syndrome -> error pattern for all errors of weight 0-3 (the code is perfect: every syndrome has one)
static uint32_t *golayTable = nullptr;

static void golayBuildTable() {
  uint32_t *t = (uint32_t *)YSF_TABLE_ALLOC(2048 * sizeof(uint32_t));   // 8 KB, PSRAM when there is some
  if (!t) return;
  memset(t, 0, 2048 * sizeof(uint32_t));
  for (int i = 0; i < 23; i++) {
    uint32_t a = 1UL << i;
    t[golayRemainder(a)] = a;
    for (int j = i + 1; j < 23; j++) {
      uint32_t b = a | (1UL << j);
      t[golayRemainder(b)] = b;
      for (int k = j + 1; k < 23; k++) {
        uint32_t c = b | (1UL << k);
        t[golayRemainder(c)] = c;
      }
    }
  }
  golayTable = t;
}

bool ysfGolay24Decode(uint32_t code24, uint16_t &data12) {
  if (!golayTable) golayBuildTable();
  uint32_t cw23 = (code24 >> 1) & 0x7FFFFF;
  uint32_t syndrome = golayRemainder(cw23);
  uint32_t pattern = golayTable ? golayTable[syndrome] : 0;
  uint32_t fixed24 = (code24 ^ (pattern << 1)) & 0xFFFFFF;
  data12 = (uint16_t)(fixed24 >> 12);
  // Same acceptance rule as MMDVMHost: a light syndrome, or even parity after the correction
  // (four errors are detected by the overall parity bit)
  return popcount32(syndrome) < 3 || !(popcount32(fixed24) & 1);
}

// ---------------------------------------------------------------------------------------------
// CRC-CCITT (polynomial 0x1021, start 0, inverted), high byte first in the last two bytes
// ---------------------------------------------------------------------------------------------
static uint16_t crcCompute(const uint8_t *buf, int n) {
  uint16_t crc = 0;
  for (int i = 0; i < n; i++) {
    crc ^= (uint16_t)buf[i] << 8;
    for (int b = 0; b < 8; b++) crc = (crc & 0x8000) ? (uint16_t)((crc << 1) ^ 0x1021) : (uint16_t)(crc << 1);
  }
  return (uint16_t)~crc;
}

void ysfCrcAdd(uint8_t *buf, int len) {
  uint16_t c = crcCompute(buf, len - 2);
  buf[len - 2] = (uint8_t)(c >> 8);
  buf[len - 1] = (uint8_t)c;
}

bool ysfCrcCheck(const uint8_t *buf, int len) {
  uint16_t c = crcCompute(buf, len - 2);
  return buf[len - 2] == (uint8_t)(c >> 8) && buf[len - 1] == (uint8_t)c;
}

// ---------------------------------------------------------------------------------------------
// Convolutional code, rate 1/2, constraint length 5:
//   g1 = d + d(-3) + d(-4),  g2 = d + d(-1) + d(-2) + d(-4)
// State = the last four input bits, newest in bit 3. The encoder starts in state 0 and the sender
// appends four zero bits, so the decoder ends in state 0 as well.
// ---------------------------------------------------------------------------------------------
static inline void convOut(uint8_t state, uint8_t in, uint8_t &g1, uint8_t &g2) {
  uint8_t d1 = (state >> 3) & 1, d2 = (state >> 2) & 1, d3 = (state >> 1) & 1, d4 = state & 1;
  g1 = in ^ d3 ^ d4;
  g2 = in ^ d1 ^ d2 ^ d4;
}

// nBits input bits from `in` -> 2*nBits output bits in `out` (out must be zeroed or fully written)
static void convEncode(const uint8_t *in, int nBits, uint8_t *out) {
  uint8_t state = 0;
  for (int i = 0; i < nBits; i++) {
    uint8_t b = getBit(in, i) ? 1 : 0, g1, g2;
    convOut(state, b, g1, g2);
    setBit(out, 2 * i, g1);
    setBit(out, 2 * i + 1, g2);
    state = (uint8_t)((b << 3) | (state >> 1));
  }
}

// Hard-decision Viterbi: `pairs` received bit pairs (s0[i], s1[i]) -> the first nBits input bits
static const int CONV_MAX_STEPS = 180;
static void convDecode(const uint8_t *s0, const uint8_t *s1, int pairs, uint8_t *out, int nBits) {
  uint16_t metric[16], next[16];
  uint16_t choice[CONV_MAX_STEPS];                  // bit s = which predecessor won for state s
  for (int s = 0; s < 16; s++) metric[s] = s ? 1000 : 0;
  if (pairs > CONV_MAX_STEPS) pairs = CONV_MAX_STEPS;
  for (int t = 0; t < pairs; t++) {
    choice[t] = 0;
    for (int ns = 0; ns < 16; ns++) {
      uint8_t in = (uint8_t)(ns >> 3);
      uint16_t best = 0xFFFF; int bestX = 0;
      for (int x = 0; x < 2; x++) {
        uint8_t ps = (uint8_t)(((ns & 7) << 1) | x);
        uint8_t g1, g2;
        convOut(ps, in, g1, g2);
        uint16_t m = (uint16_t)(metric[ps] + (g1 != s0[t]) + (g2 != s1[t]));
        if (m < best) { best = m; bestX = x; }
      }
      next[ns] = best;
      if (bestX) choice[t] |= (uint16_t)(1U << ns);
    }
    memcpy(metric, next, sizeof(metric));
  }
  uint8_t state = 0;                                 // the tail bits bring the encoder back to 0
  int nOut = (nBits + 7) / 8;
  memset(out, 0, nOut);
  for (int t = pairs - 1; t >= 0; t--) {
    uint8_t in = (uint8_t)(state >> 3);
    if (t < nBits) setBit(out, t, in);
    state = (uint8_t)(((state & 7) << 1) | ((choice[t] >> state) & 1));
  }
}

// Interleave: dibit i sits at bit position ((i % rows) * 40 + (i / rows) * 2)
static inline int ilvPos(int i, int rows) { return (i % rows) * 40 + (i / rows) * 2; }

// ---------------------------------------------------------------------------------------------
// FICH
// ---------------------------------------------------------------------------------------------
void ysfAddSync(uint8_t *frame) { memcpy(frame, YSF_SYNC, YSF_SYNC_LEN); }

bool ysfFichDecode(const uint8_t *frame, YsfFich &fich) {
  const uint8_t *p = frame + YSF_SYNC_LEN;
  uint8_t s0[100], s1[100];
  for (int i = 0; i < 100; i++) {
    int n = ilvPos(i, 5);
    s0[i] = getBit(p, n);
    s1[i] = getBit(p, n + 1);
  }
  uint8_t dec[13];
  convDecode(s0, s1, 100, dec, 96);
  uint16_t w[4];
  for (int k = 0; k < 4; k++) {
    uint32_t cw = ((uint32_t)dec[3 * k] << 16) | ((uint32_t)dec[3 * k + 1] << 8) | dec[3 * k + 2];
    if (!ysfGolay24Decode(cw, w[k])) return false;
  }
  uint8_t f[6];
  f[0] = (uint8_t)(w[0] >> 4);
  f[1] = (uint8_t)(((w[0] << 4) & 0xF0) | ((w[1] >> 8) & 0x0F));
  f[2] = (uint8_t)w[1];
  f[3] = (uint8_t)(w[2] >> 4);
  f[4] = (uint8_t)(((w[2] << 4) & 0xF0) | ((w[3] >> 8) & 0x0F));
  f[5] = (uint8_t)w[3];
  if (!ysfCrcCheck(f, 6)) return false;
  memcpy(fich.b, f, 4);
  return true;
}

void ysfFichEncode(const YsfFich &fich, uint8_t *frame) {
  uint8_t f[6];
  memcpy(f, fich.b, 4);
  ysfCrcAdd(f, 6);
  uint16_t w[4] = {(uint16_t)((f[0] << 4) | (f[1] >> 4)), (uint16_t)(((f[1] & 0x0F) << 8) | f[2]),
                   (uint16_t)((f[3] << 4) | (f[4] >> 4)), (uint16_t)(((f[4] & 0x0F) << 8) | f[5])};
  uint8_t bits[13] = {0};
  for (int k = 0; k < 4; k++) {
    uint32_t cw = ysfGolay24Encode(w[k]);
    bits[3 * k] = (uint8_t)(cw >> 16);
    bits[3 * k + 1] = (uint8_t)(cw >> 8);
    bits[3 * k + 2] = (uint8_t)cw;
  }
  uint8_t conv[25] = {0};
  convEncode(bits, 100, conv);                       // 96 bits + 4 zero tail bits
  uint8_t *p = frame + YSF_SYNC_LEN;
  for (int i = 0; i < 100; i++) {
    int n = ilvPos(i, 5);
    setBit(p, n, getBit(conv, 2 * i));
    setBit(p, n + 1, getBit(conv, 2 * i + 1));
  }
}

// ---------------------------------------------------------------------------------------------
// Data channel. blockBytes = 9 (CSD, 20 data bytes) or 5 (V/D mode 2, 10 data bytes); `offset` =
// where the first block starts inside the payload (0, or 9 for CSD2). Blocks repeat every 18 bytes.
// ---------------------------------------------------------------------------------------------
// stride: where the five blocks of the data channel sit (18 = between the voice parts, as in V/D mode;
// blockBytes = in one piece, as in voice FR mode)
static bool dchDecode(const uint8_t *frame, int offset, int blockBytes, uint8_t *out, int dataBytes, int stride = 18) {
  const uint8_t *p = frame + YSF_PAYLOAD_OFFSET + offset;
  uint8_t dch[45];
  for (int i = 0; i < 5; i++) memcpy(dch + i * blockBytes, p + i * stride, blockBytes);
  int pairs = blockBytes * 20;                       // 9 -> 180, 5 -> 100 dibits
  uint8_t s0[CONV_MAX_STEPS], s1[CONV_MAX_STEPS];
  for (int i = 0; i < pairs; i++) {
    int n = ilvPos(i, blockBytes);
    s0[i] = getBit(dch, n);
    s1[i] = getBit(dch, n + 1);
  }
  uint8_t dec[23];
  convDecode(s0, s1, pairs, dec, (dataBytes + 2) * 8);
  if (!ysfCrcCheck(dec, dataBytes + 2)) return false;
  for (int i = 0; i < dataBytes; i++) out[i] = dec[i] ^ WHITENING[i];
  return true;
}

static void dchEncode(uint8_t *frame, int offset, int blockBytes, const uint8_t *in, int dataBytes, int stride = 18) {
  uint8_t raw[23] = {0};
  for (int i = 0; i < dataBytes; i++) raw[i] = in[i] ^ WHITENING[i];
  ysfCrcAdd(raw, dataBytes + 2);                     // + one zero byte: tail bits for the encoder
  int pairs = blockBytes * 20;
  uint8_t conv[45] = {0};
  convEncode(raw, pairs, conv);
  uint8_t dch[45] = {0};
  for (int i = 0; i < pairs; i++) {
    int n = ilvPos(i, blockBytes);
    setBit(dch, n, getBit(conv, 2 * i));
    setBit(dch, n + 1, getBit(conv, 2 * i + 1));
  }
  uint8_t *p = frame + YSF_PAYLOAD_OFFSET + offset;
  for (int i = 0; i < 5; i++) memcpy(p + i * stride, dch + i * blockBytes, blockBytes);
}

bool ysfCsdDecode(const uint8_t *frame, int half, uint8_t out20[20]) { return dchDecode(frame, half ? 9 : 0, 9, out20, 20); }
void ysfCsdEncode(uint8_t *frame, int half, const uint8_t in20[20]) { dchEncode(frame, half ? 9 : 0, 9, in20, 20); }
bool ysfVd2Decode(const uint8_t *frame, uint8_t out10[10]) { return dchDecode(frame, 0, 5, out10, 10); }
void ysfVd2Encode(uint8_t *frame, const uint8_t in10[10]) { dchEncode(frame, 0, 5, in10, 10); }
bool ysfVwDchDecode(const uint8_t *frame, uint8_t out20[20]) { return dchDecode(frame, 0, 9, out20, 20, 9); }
void ysfVwDchEncode(uint8_t *frame, const uint8_t in20[20]) { dchEncode(frame, 0, 9, in20, 20, 9); }

int ysfVoiceFrSlots(const YsfFich &fich, int offsets[5]) {
  if (fich.fn() == 0 && fich.ft() == 1) {          // YSFPayload::processVoiceFRModeAudio2
    offsets[0] = YSF_PAYLOAD_OFFSET + 54;
    offsets[1] = YSF_PAYLOAD_OFFSET + 72;
    return 2;
  }
  for (int i = 0; i < 5; i++) offsets[i] = YSF_PAYLOAD_OFFSET + 18 * i;   // processVoiceFRModeAudio5
  return 5;
}

// ---------------------------------------------------------------------------------------------
// Callsigns
// ---------------------------------------------------------------------------------------------
void ysfPadCallsign(const char *in, char out10[10]) {
  int i = 0;
  for (; in && in[i] && i < YSF_CALLSIGN_LEN; i++) out10[i] = (char)toupper((unsigned char)in[i]);
  for (; i < YSF_CALLSIGN_LEN; i++) out10[i] = ' ';
}

int ysfFieldToString(const uint8_t *in10, char *out11) {
  int n = 0;
  for (int i = 0; i < YSF_CALLSIGN_LEN; i++) {
    uint8_t c = in10[i];
    out11[n++] = (c >= 0x20 && c < 0x7F) ? (char)c : '?';
  }
  while (n > 0 && (out11[n - 1] == ' ' || out11[n - 1] == 0)) n--;
  int start = 0;
  while (start < n && out11[start] == ' ') start++;
  if (start) { memmove(out11, out11 + start, n - start); n -= start; }
  out11[n] = 0;
  return n;
}

int ysfBaseCallsign(const char *in, char *out, int outSize) {
  int n = 0;
  if (outSize <= 0) return 0;
  while (*in == ' ') in++;
  for (; *in && n < outSize - 1; in++) {
    char c = *in;
    if (c == '/' || c == '-' || c == ' ' || c == '_' || c == '.') break;
    out[n++] = (char)toupper((unsigned char)c);
  }
  out[n] = 0;
  bool digit = false, letter = false;
  for (int i = 0; i < n; i++) {
    if (isdigit((unsigned char)out[i])) digit = true;
    else if (isalpha((unsigned char)out[i])) letter = true;
    else { n = 0; break; }                           // "*****" and the like
  }
  if (n < 3 || !digit || !letter) { out[0] = 0; return 0; }
  return n;
}

bool ysfHeaderCallsigns(const uint8_t *frame, char src11[11], char dst11[11]) {
  uint8_t csd[20];
  if (!ysfCsdDecode(frame, 0, csd)) return false;
  ysfFieldToString(csd, dst11);
  ysfFieldToString(csd + YSF_CALLSIGN_LEN, src11);
  return true;
}

// ---------------------------------------------------------------------------------------------
// Network packets
// ---------------------------------------------------------------------------------------------
YsfPacketType ysfPacketType(const uint8_t *pkt, int len) {
  if (len < 4 || pkt[0] != 'Y' || pkt[1] != 'S' || pkt[2] != 'F') return YSF_PKT_UNKNOWN;
  switch (pkt[3]) {
    case 'P': return YSF_PKT_POLL;
    case 'U': return YSF_PKT_UNLINK;
    case 'D': return len >= YSF_DATA_PACKET_LEN ? YSF_PKT_DATA : YSF_PKT_UNKNOWN;
    case 'S': return YSF_PKT_STATUS;
    case 'O': return YSF_PKT_OPTIONS;
    case 'I': return YSF_PKT_INFO;
    default:  return YSF_PKT_UNKNOWN;
  }
}

static void buildShort(uint8_t out[YSF_POLL_LEN], char kind, const char *callsign) {
  out[0] = 'Y'; out[1] = 'S'; out[2] = 'F'; out[3] = (uint8_t)kind;
  ysfPadCallsign(callsign, (char *)out + 4);
}

void ysfBuildPoll(uint8_t out[YSF_POLL_LEN], const char *callsign) { buildShort(out, 'P', callsign); }
void ysfBuildUnlink(uint8_t out[YSF_POLL_LEN], const char *callsign) { buildShort(out, 'U', callsign); }

void ysfBuildData(uint8_t out[YSF_DATA_PACKET_LEN], const char *gateway, const char *source, const char *dest,
                  const uint8_t frame[YSF_FRAME_BYTES], uint8_t counter, bool end) {
  memcpy(out, "YSFD", 4);
  ysfPadCallsign(gateway, (char *)out + 4);
  ysfPadCallsign(source, (char *)out + 14);
  ysfPadCallsign(dest, (char *)out + 24);
  out[34] = (uint8_t)(((counter & 0x7F) << 1) | (end ? 1 : 0));
  memcpy(out + 35, frame, YSF_FRAME_BYTES);
}

bool ysfParseData(const uint8_t *pkt, int len, YsfDataPacket &p) {
  if (ysfPacketType(pkt, len) != YSF_PKT_DATA) return false;
  ysfFieldToString(pkt + 4, p.gateway);
  ysfFieldToString(pkt + 14, p.source);
  ysfFieldToString(pkt + 24, p.dest);
  p.counter = (uint8_t)(pkt[34] >> 1);
  p.end = (pkt[34] & 1) != 0;
  p.frame = pkt + 35;
  return true;
}

bool ysfPrepareNetFrame(uint8_t *frame, bool lowDeviation) {
  ysfAddSync(frame);
  YsfFich f;
  if (!ysfFichDecode(frame, f)) return false;
  f.setVoip(true);
  f.setMr(YSF_MR_BUSY);
  f.setDev(lowDeviation);
  ysfFichEncode(f, frame);
  return true;
}

// ---------------------------------------------------------------------------------------------
// Reflector list
// ---------------------------------------------------------------------------------------------
static void copyField(char *dst, int size, const char *from, const char *to) {
  while (from < to && *from == ' ') from++;
  while (to > from && (to[-1] == ' ' || to[-1] == '\r')) to--;
  int n = (int)(to - from);
  if (n > size - 1) n = size - 1;
  memcpy(dst, from, n);
  dst[n] = 0;
}

bool ysfParseHostLine(const char *line, YsfReflector &r) {
  if (!line || line[0] == '#' || line[0] == 0) return false;
  const char *f[6];
  int nf = 0;
  f[nf++] = line;
  for (const char *p = line; *p && nf < 6; p++)
    if (*p == ';') f[nf++] = p + 1;
  if (nf < 6) {                                      // need id;name;desc;host;port; (5 separators)
    if (nf < 5) return false;
  }
  const char *end[5];
  for (int i = 0; i < 5; i++) {
    const char *e = strchr(f[i], ';');
    end[i] = e ? e : f[i] + strlen(f[i]);
  }
  char num[12];
  copyField(num, sizeof(num), f[0], end[0]);
  if (!num[0]) return false;
  for (char *c = num; *c; c++) if (!isdigit((unsigned char)*c)) return false;
  long id = atol(num);
  if (id <= 0 || id > 99999) return false;
  copyField(r.name, sizeof(r.name), f[1], end[1]);
  copyField(r.desc, sizeof(r.desc), f[2], end[2]);
  copyField(r.host, sizeof(r.host), f[3], end[3]);
  copyField(num, sizeof(num), f[4], end[4]);
  long port = atol(num);
  if (!r.name[0] || !r.host[0] || port <= 0 || port > 65535) return false;
  r.id = (uint32_t)id;
  r.port = (uint16_t)port;
  return true;
}

int ysfCountryPrefix(const char *name, char out[4]) {
  out[0] = 0;
  if (!name || !isalpha((unsigned char)name[0]) || !isalpha((unsigned char)name[1]) || name[2] != '-') return 0;
  out[0] = (char)toupper((unsigned char)name[0]);
  out[1] = (char)toupper((unsigned char)name[1]);
  out[2] = 0;
  return 2;
}
