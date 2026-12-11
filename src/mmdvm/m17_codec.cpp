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
 * m17_codec.cpp - M17 air frames and mrefd packets (see m17_codec.h)
 *
 * Ported from fernandofatech's (Fernando) Community Edition fork
 * (github.com/fernandofatech/esp32-mmdvm-hotspot-ce, commits 082e0e7..c89eb91): all credit to him.
 */
#include "src/mmdvm/m17_codec.h"
#include "src/mmdvm/ysf_codec.h"     // Golay(24,12): the same code as the YSF FICH
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <stdlib.h>

const uint8_t M17_SYNC_LSF[2] = {0x55, 0xF7};
const uint8_t M17_SYNC_STREAM[2] = {0xFF, 0x5D};
const uint8_t M17_SYNC_EOT[2] = {0x55, 0x5D};
const uint8_t M17_SILENCE_3200[8] = {0x01, 0x00, 0x09, 0x43, 0x9C, 0xE4, 0x21, 0x08};

// Randomizer sequence (spec, "Randomizer"), applied to the 46 bytes after the sync
static const uint8_t RAND[46] = {
  0xD6, 0xB5, 0xE2, 0x30, 0x82, 0xFF, 0x84, 0x62, 0xBA, 0x4E, 0x96, 0x90, 0xD8, 0x98, 0xDD, 0x5D,
  0x0C, 0xC8, 0x52, 0x43, 0x91, 0x1D, 0xF8, 0x6E, 0x68, 0x2F, 0x35, 0xDA, 0x14, 0xEA, 0xCD, 0x76,
  0x19, 0x8D, 0xD5, 0x80, 0xD1, 0x33, 0x87, 0x13, 0x57, 0x18, 0x2D, 0x29, 0x78, 0xC3};

static inline int getBit(const uint8_t *p, int i) { return (p[i >> 3] >> (7 - (i & 7))) & 1; }
static inline void setBit(uint8_t *p, int i, int b) {
  if (b) p[i >> 3] |= (uint8_t)(0x80 >> (i & 7));
  else p[i >> 3] &= (uint8_t)~(0x80 >> (i & 7));
}

// ---------------------------------------------------------------------------------------------
// CRC
// ---------------------------------------------------------------------------------------------
uint16_t m17Crc(const uint8_t *data, size_t len) {
  uint16_t crc = 0xFFFF;
  for (size_t i = 0; i < len; i++) {
    crc ^= (uint16_t)data[i] << 8;
    for (int b = 0; b < 8; b++) crc = (crc & 0x8000) ? (uint16_t)((crc << 1) ^ 0x5935) : (uint16_t)(crc << 1);
  }
  return crc;
}

void m17LsfAddCrc(uint8_t lsf[M17_LSF_LEN]) {
  uint16_t c = m17Crc(lsf, M17_LSD_LEN);
  lsf[28] = (uint8_t)(c >> 8);
  lsf[29] = (uint8_t)c;
}

bool m17LsfCrcOk(const uint8_t lsf[M17_LSF_LEN]) { return m17Crc(lsf, M17_LSF_LEN) == 0; }

// ---------------------------------------------------------------------------------------------
// Addresses
// ---------------------------------------------------------------------------------------------
static const char ALPHABET[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-/.";
static const uint64_t BASE40_MAX = 262144000000000ULL;          // 40^9
static const uint64_t BROADCAST = 0xFFFFFFFFFFFFULL;

static int charValue(char c) {
  c = (char)toupper((unsigned char)c);
  const char *p = strchr(ALPHABET, c);
  return (p && c) ? (int)(p - ALPHABET) : -1;
}

static bool base40(const char *s, size_t max, uint64_t &v) {
  size_t n = strlen(s);
  if (n > max) return false;
  v = 0;
  for (size_t i = n; i-- > 0;) {
    int c = charValue(s[i]);
    if (c < 0) return false;
    v = v * 40 + (uint64_t)c;
  }
  return v != 0;
}

static void put48(uint64_t v, uint8_t out[6]) {
  for (int i = 0; i < 6; i++) out[i] = (uint8_t)(v >> (40 - 8 * i));
}

bool m17EncodeCallsign(const char *cs, uint8_t out[6]) {
  if (!cs) return false;
  uint64_t v;
  if (!strcasecmp(cs, "@ALL") || !strcasecmp(cs, "ALL")) {
    put48(BROADCAST, out);
    return true;
  }
  if (cs[0] == '#') {
    if (!base40(cs + 1, 8, v)) return false;
    put48(v + BASE40_MAX, out);
    return true;
  }
  if (!base40(cs, 9, v)) return false;
  put48(v, out);
  return true;
}

void m17DecodeCallsign(const uint8_t in[6], char out[11]) {
  uint64_t v = 0;
  for (int i = 0; i < 6; i++) v = (v << 8) | in[i];
  int n = 0;
  out[0] = 0;
  if (v == BROADCAST) { strcpy(out, "@ALL"); return; }
  if (v == 0 || v == BASE40_MAX) return;
  if (v > BASE40_MAX) {
    if (v >= BASE40_MAX + 6553600000000ULL) return;   // other extended addresses: no text form
    out[n++] = '#';
    v -= BASE40_MAX;
  }
  while (v && n < 10) {
    out[n++] = ALPHABET[v % 40];
    v /= 40;
  }
  out[n] = 0;
}

bool m17ClientCallsign(const char *callsign, char suffix, char out[10]) {
  int n = 0;
  for (const char *p = callsign; p && *p && n < 8; p++) {
    if (*p == ' ' || *p == '-' || *p == '/') break;          // "PU2TQF-1" / "PU2TQF RPT": the base call
    if (!isalnum((unsigned char)*p)) return false;
    out[n++] = (char)toupper((unsigned char)*p);
  }
  if (n < 3 || !strncmp(out, "N0CALL", n)) return false;
  while (n < 8) out[n++] = ' ';
  suffix = (char)toupper((unsigned char)suffix);
  out[8] = isalnum((unsigned char)suffix) ? suffix : ' ';
  out[9] = 0;
  return true;
}

// ---------------------------------------------------------------------------------------------
// LSF
// ---------------------------------------------------------------------------------------------
void m17LsfBuild(uint8_t lsf[M17_LSF_LEN], const uint8_t dst[6], const uint8_t src[6], uint16_t type,
                 const uint8_t *meta) {
  memcpy(lsf, dst, 6);
  memcpy(lsf + 6, src, 6);
  lsf[12] = (uint8_t)(type >> 8);
  lsf[13] = (uint8_t)type;
  if (meta) memcpy(lsf + 14, meta, M17_META_LEN);
  else memset(lsf + 14, 0, M17_META_LEN);
  m17LsfAddCrc(lsf);
}

uint16_t m17LsfType(const uint8_t *lsd) { return (uint16_t)((lsd[12] << 8) | lsd[13]); }

bool m17TypeIsStream(uint16_t type) {
  if (type & 0xF000) return (type >> 12) != 15;   // mrefd "v3" layout: 15 = packet mode
  return type & 1;
}

bool m17TypeIsEncrypted(uint16_t type) { return !(type & 0xF000) && ((type >> 3) & 3) != 0; }

// ---------------------------------------------------------------------------------------------
// Convolutional code K=5, G1 = 1 + D^3 + D^4, G2 = 1 + D + D^2 + D^4, and its Viterbi decoder
// ---------------------------------------------------------------------------------------------
void m17ConvEncode(const uint8_t *in, int nBits, uint8_t *out) {
  uint8_t s = 0;                                   // bit 0 = previous input (D), bit 3 = D^4
  int k = 0;
  for (int i = 0; i < nBits + 4; i++) {
    int d = i < nBits ? getBit(in, i) : 0;
    int g1 = d ^ ((s >> 2) & 1) ^ ((s >> 3) & 1);
    int g2 = d ^ (s & 1) ^ ((s >> 1) & 1) ^ ((s >> 3) & 1);
    setBit(out, k++, g1);
    setBit(out, k++, g2);
    s = (uint8_t)(((s << 1) | d) & 0x0F);
  }
}

// sym: 2 symbols per input bit, each 0 or 1, or 2 = erased (punctured). nIn input bits including the
// 4 flush bits; the first nOutBits decoded bits go to out. Returns the corrected bit errors.
int m17Viterbi(const uint8_t *sym, int nIn, uint8_t *out, int nOutBits, int erased) {
  static uint16_t decisions[260];                  // one bit per state per step (LSF: 244 steps)
  uint16_t metric[16], next[16];
  if (nIn > 260) return -1;
  for (int s = 0; s < 16; s++) metric[s] = s ? 0x3FFF : 0;
  for (int t = 0; t < nIn; t++) {
    int r1 = sym[2 * t], r2 = sym[2 * t + 1];
    uint16_t dec = 0;
    for (int ns = 0; ns < 16; ns++) {
      int d = ns & 1;
      uint16_t best = 0xFFFF;
      int bestB = 0;
      for (int b = 0; b < 2; b++) {
        int s = (ns >> 1) | (b << 3);
        int g1 = d ^ ((s >> 2) & 1) ^ ((s >> 3) & 1);
        int g2 = d ^ (s & 1) ^ ((s >> 1) & 1) ^ ((s >> 3) & 1);
        // costs in half bits: a wrong symbol 2, an erased one 1 whatever it was
        int c = (r1 == 2 ? 1 : (r1 != g1) * 2) + (r2 == 2 ? 1 : (r2 != g2) * 2);
        uint16_t m = (uint16_t)(metric[s] + c);
        if (m < best) { best = m; bestB = b; }
      }
      next[ns] = best;
      if (bestB) dec |= (uint16_t)(1u << ns);
    }
    decisions[t] = dec;
    memcpy(metric, next, sizeof(metric));
  }
  int state = 0;                                   // the flush bits bring the encoder back to 0
  for (int t = nIn - 1; t >= 0; t--) {
    int d = state & 1;
    if (t < nOutBits) setBit(out, t, d);
    int b = (decisions[t] >> state) & 1;
    state = (state >> 1) | (b << 3);
  }
  int cost = metric[0] - erased;
  return cost > 0 ? cost / 2 : 0;
}

// Puncturing: P1 (LSF) drops one bit in four at positions 2, 6 ... 58 of every 61; P2 (stream) drops
// the 12th bit of every 12
static inline bool punctP1(int i) { return (i % 61) % 4 == 2; }
static inline bool punctP2(int i) { return i % 12 == 11; }

// ---------------------------------------------------------------------------------------------
// Interleaver and randomizer
// ---------------------------------------------------------------------------------------------
uint16_t m17Interleave(uint16_t i) { return (uint16_t)((45UL * i + 92UL * i * i) % 368); }

void m17InterleaveBits(const uint8_t in[46], uint8_t out[46]) {
  memset(out, 0, 46);
  for (int i = 0; i < 368; i++) setBit(out, m17Interleave((uint16_t)i), getBit(in, i));
}

void m17Randomize(uint8_t d[46]) {
  for (int i = 0; i < 46; i++) d[i] ^= RAND[i];
}

// coded (46 bytes) -> air frame
static void toAir(const uint8_t sync[2], const uint8_t coded[46], uint8_t frame[M17_FRAME_LEN]) {
  frame[0] = sync[0];
  frame[1] = sync[1];
  m17InterleaveBits(coded, frame + 2);
  m17Randomize(frame + 2);
}

// air frame -> coded (46 bytes); the interleaver is its own inverse
static void fromAir(const uint8_t frame[M17_FRAME_LEN], uint8_t coded[46]) {
  uint8_t t[46];
  memcpy(t, frame + 2, 46);
  m17Randomize(t);
  m17InterleaveBits(t, coded);
}

// ---------------------------------------------------------------------------------------------
// LSF frame
// ---------------------------------------------------------------------------------------------
void m17EncodeLsfFrame(const uint8_t lsf[M17_LSF_LEN], uint8_t frame[M17_FRAME_LEN]) {
  uint8_t enc[61];                                 // 244 bits in -> 488 out
  memset(enc, 0, sizeof(enc));
  m17ConvEncode(lsf, 240, enc);
  uint8_t coded[46];
  memset(coded, 0, sizeof(coded));
  int n = 0;
  for (int i = 0; i < 488; i++)
    if (!punctP1(i)) setBit(coded, n++, getBit(enc, i));
  toAir(M17_SYNC_LSF, coded, frame);
}

int m17DecodeLsfFrame(const uint8_t frame[M17_FRAME_LEN], uint8_t lsf[M17_LSF_LEN]) {
  uint8_t coded[46];
  fromAir(frame, coded);
  static uint8_t sym[488];
  int n = 0, erased = 0;
  for (int i = 0; i < 488; i++) {
    if (punctP1(i)) { sym[i] = 2; erased++; }
    else sym[i] = (uint8_t)getBit(coded, n++);
  }
  memset(lsf, 0, M17_LSF_LEN);
  int errs = m17Viterbi(sym, 244, lsf, 240, erased);
  return m17LsfCrcOk(lsf) ? errs : -1;
}

// ---------------------------------------------------------------------------------------------
// Stream frame
// ---------------------------------------------------------------------------------------------
void m17EncodeStreamFrame(const uint8_t lsf[M17_LSF_LEN], uint8_t lichCount, uint16_t fn,
                          const uint8_t payload[M17_PAYLOAD_LEN], uint8_t frame[M17_FRAME_LEN]) {
  uint8_t coded[46];
  memset(coded, 0, sizeof(coded));
  lichCount %= 6;
  uint8_t lich[6];
  memcpy(lich, lsf + lichCount * 5, 5);
  lich[5] = (uint8_t)(lichCount << 5);
  for (int w = 0; w < 4; w++) {                    // 48 bits -> four 12 bit words -> four 24 bit code words
    int bit = w * 12;
    uint16_t d = 0;
    for (int i = 0; i < 12; i++) d = (uint16_t)((d << 1) | getBit(lich, bit + i));
    uint32_t c = ysfGolay24Encode(d);
    coded[w * 3] = (uint8_t)(c >> 16);
    coded[w * 3 + 1] = (uint8_t)(c >> 8);
    coded[w * 3 + 2] = (uint8_t)c;
  }
  uint8_t in[18], enc[37];
  in[0] = (uint8_t)(fn >> 8);
  in[1] = (uint8_t)fn;
  memcpy(in + 2, payload, M17_PAYLOAD_LEN);
  memset(enc, 0, sizeof(enc));
  m17ConvEncode(in, 144, enc);                     // 148 bits -> 296
  int n = 96;
  for (int i = 0; i < 296; i++)
    if (!punctP2(i)) setBit(coded, n++, getBit(enc, i));
  toAir(M17_SYNC_STREAM, coded, frame);
}

void m17DecodeStreamFrame(const uint8_t frame[M17_FRAME_LEN], M17StreamFrame &out) {
  uint8_t coded[46];
  fromAir(frame, coded);
  out.lichOk = true;
  memset(out.lich, 0, sizeof(out.lich));
  for (int w = 0; w < 4; w++) {
    uint32_t c = ((uint32_t)coded[w * 3] << 16) | ((uint32_t)coded[w * 3 + 1] << 8) | coded[w * 3 + 2];
    uint16_t d = 0;
    if (!ysfGolay24Decode(c, d)) out.lichOk = false;
    for (int i = 0; i < 12; i++) setBit(out.lich, w * 12 + i, (d >> (11 - i)) & 1);
  }
  out.lichCount = out.lichOk ? (uint8_t)(out.lich[5] >> 5) : 7;
  if (out.lichCount > 5) out.lichOk = false;
  uint8_t sym[296];
  int n = 96, erased = 0;
  for (int i = 0; i < 296; i++) {
    if (punctP2(i)) { sym[i] = 2; erased++; }
    else sym[i] = (uint8_t)getBit(coded, n++);
  }
  uint8_t dec[18];
  memset(dec, 0, sizeof(dec));
  out.errors = m17Viterbi(sym, 148, dec, 144, erased);
  out.fn = (uint16_t)((dec[0] << 8) | dec[1]);
  memcpy(out.payload, dec + 2, M17_PAYLOAD_LEN);
}

void m17EotFrame(uint8_t frame[M17_FRAME_LEN]) {
  for (int i = 0; i < M17_FRAME_LEN; i += 2) memcpy(frame + i, M17_SYNC_EOT, 2);
}

bool M17LichCollector::add(const uint8_t lich[6]) {
  uint8_t n = lich[5] >> 5;
  if (n > 5) return false;
  memcpy(lsf + n * 5, lich, 5);
  have |= (uint8_t)(1 << n);
  return have == 0x3F && m17LsfCrcOk(lsf);
}

// ---------------------------------------------------------------------------------------------
// Network
// ---------------------------------------------------------------------------------------------
static void magic(uint8_t *out, const char *m) { memcpy(out, m, 4); }

void m17BuildConn(uint8_t out[M17_CONN_LEN], const uint8_t me[6], char module) {
  magic(out, "CONN");
  memcpy(out + 4, me, 6);
  out[10] = (uint8_t)module;
}

void m17BuildPong(uint8_t out[M17_PONG_LEN], const uint8_t me[6]) {
  magic(out, "PONG");
  memcpy(out + 4, me, 6);
}

void m17BuildDisc(uint8_t out[M17_DISC_LEN], const uint8_t me[6]) {
  magic(out, "DISC");
  memcpy(out + 4, me, 6);
}

void m17BuildStream(uint8_t out[M17_NET_LEN], uint16_t streamId, const uint8_t lsd[M17_LSD_LEN], uint16_t fn,
                    const uint8_t payload[M17_PAYLOAD_LEN]) {
  magic(out, "M17 ");
  out[4] = (uint8_t)(streamId >> 8);
  out[5] = (uint8_t)streamId;
  memcpy(out + 6, lsd, M17_LSD_LEN);
  out[34] = (uint8_t)(fn >> 8);
  out[35] = (uint8_t)fn;
  memcpy(out + 36, payload, M17_PAYLOAD_LEN);
  uint16_t c = m17Crc(out, 52);
  out[52] = (uint8_t)(c >> 8);
  out[53] = (uint8_t)c;
}

M17PktType m17PacketType(const uint8_t *buf, int len) {
  if (len < 4) return M17K_NONE;
  if (len >= M17_NET_LEN && !memcmp(buf, "M17 ", 4)) return M17K_STREAM;
  if (!memcmp(buf, "ACKN", 4)) return M17K_ACKN;
  if (!memcmp(buf, "NACK", 4)) return M17K_NACK;
  if (!memcmp(buf, "PING", 4) || !memcmp(buf, "PONG", 4)) return len >= 10 ? M17K_PING : M17K_NONE;
  if (!memcmp(buf, "DISC", 4)) return len >= 10 ? M17K_DISC : M17K_DISC_ACK;
  return M17K_NONE;
}

bool m17ParseStream(const uint8_t *buf, int len, M17NetStream &s) {
  if (m17PacketType(buf, len) != M17K_STREAM) return false;
  s.streamId = (uint16_t)((buf[4] << 8) | buf[5]);
  s.lsd = buf + 6;
  s.fn = (uint16_t)((buf[34] << 8) | buf[35]);
  s.payload = buf + 36;
  s.crcOk = m17Crc(buf, 52) == (uint16_t)((buf[52] << 8) | buf[53]);
  return true;
}

// ---------------------------------------------------------------------------------------------
// Reflector list
// ---------------------------------------------------------------------------------------------
bool m17NormaliseReflector(const char *in, char out[8]) {
  if (!in) return false;
  while (*in == ' ') in++;
  char t[4];
  int n = 0;
  const char *p = in;
  if (!strncasecmp(p, "M17", 3) && strlen(p) > 3) { p += 3; if (*p == '-') p++; }
  for (; *p && *p != ' ' && n < 4; p++) {
    if (!isalnum((unsigned char)*p)) return false;
    t[n++] = (char)toupper((unsigned char)*p);
  }
  if (n != 3) return false;
  while (*p == ' ') p++;
  if (*p) return false;
  memcpy(out, "M17-", 4);
  memcpy(out + 4, t, 3);
  out[7] = 0;
  return true;
}

bool m17ParseHostLine(const char *line, M17Reflector &r) {
  if (!line || line[0] == '#') return false;
  char name[16], host[64];
  int port = 0;
  const char *p = line;
  int k = 0;
  while (*p && isspace((unsigned char)*p)) p++;
  while (*p && !isspace((unsigned char)*p) && k < (int)sizeof(name) - 1) name[k++] = *p++;
  name[k] = 0;
  while (*p && isspace((unsigned char)*p)) p++;
  k = 0;
  while (*p && !isspace((unsigned char)*p) && k < (int)sizeof(host) - 1) host[k++] = *p++;
  host[k] = 0;
  if (!k || (*p && !isspace((unsigned char)*p))) return false;
  port = atoi(p);
  if (!m17NormaliseReflector(name, r.name)) return false;
  if (strlen(host) >= sizeof(r.host)) return false;
  strcpy(r.host, host);
  r.port = (uint16_t)(port > 0 && port < 65536 ? port : M17_DEFAULT_PORT);
  return true;
}
