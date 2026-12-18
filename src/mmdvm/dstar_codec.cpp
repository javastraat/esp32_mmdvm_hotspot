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
 * dstar_codec.cpp - D-Star header, slow data, UR commands, DExtra and DCS packets (see dstar_codec.h)
 * D-Star mode ported from fernandofatech's Community Edition fork
 * (github.com/fernandofatech/esp32-mmdvm-hotspot-ce), all credit to him.
 */
#include "src/mmdvm/dstar_codec.h"
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <stdio.h>

const uint8_t DSTAR_SYNC[3] = {0x55, 0x2D, 0x16};
const uint8_t DSTAR_SCRAMBLER[3] = {0x70, 0x4F, 0x93};
const uint8_t DSTAR_NULL_AMBE[9] = {0x9E, 0x8D, 0x32, 0x88, 0x26, 0x1A, 0x3F, 0x61, 0xE8};
const uint8_t DSTAR_NULL_SLOW[3] = {0x16, 0x29, 0xF5};
const uint8_t DSTAR_END_FRAME[12] = {0x55, 0xC8, 0x7A, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x25, 0x1A, 0xC6};

static const uint8_t DSVT_HEADER_TAG[12] = {'D', 'S', 'V', 'T', 0x10, 0x00, 0x00, 0x00, 0x20, 0x00, 0x01, 0x02};
static const uint8_t DSVT_FRAME_TAG[12] = {'D', 'S', 'V', 'T', 0x20, 0x00, 0x00, 0x00, 0x20, 0x00, 0x01, 0x02};

// ---------------------------------------------------------------------------------------------
// CRC
// ---------------------------------------------------------------------------------------------
uint16_t dstarCrc(const uint8_t *data, int len) {
  uint16_t crc = 0xFFFF;
  for (int i = 0; i < len; i++) {
    crc ^= data[i];
    for (int b = 0; b < 8; b++) crc = (crc & 1) ? (uint16_t)((crc >> 1) ^ 0x8408) : (uint16_t)(crc >> 1);
  }
  return (uint16_t)~crc;
}

void dstarHeaderAddCrc(uint8_t hdr[DSTAR_HEADER_LEN]) {
  uint16_t c = dstarCrc(hdr, DSH_CRC);
  hdr[DSH_CRC] = (uint8_t)(c & 0xFF);
  hdr[DSH_CRC + 1] = (uint8_t)(c >> 8);
}

bool dstarHeaderCrcOk(const uint8_t hdr[DSTAR_HEADER_LEN]) {
  uint16_t c = dstarCrc(hdr, DSH_CRC);
  return hdr[DSH_CRC] == (uint8_t)(c & 0xFF) && hdr[DSH_CRC + 1] == (uint8_t)(c >> 8);
}

// ---------------------------------------------------------------------------------------------
// Fields
// ---------------------------------------------------------------------------------------------
void dstarSetField(uint8_t *hdr, int off, const char *text, int len) {
  int i = 0;
  for (; text && text[i] && i < len; i++) hdr[off + i] = (uint8_t)toupper((unsigned char)text[i]);
  for (; i < len; i++) hdr[off + i] = ' ';
}

int dstarGetField(const uint8_t *hdr, int off, int len, char *out) {
  int n = 0;
  for (int i = 0; i < len; i++) {
    uint8_t c = hdr[off + i];
    out[n++] = (c >= 0x20 && c < 0x7F) ? (char)c : '?';
  }
  while (n > 0 && out[n - 1] == ' ') n--;
  out[n] = 0;
  return n;
}

void dstarRepeaterCall(const char *callsign, char module, char out9[9]) {
  memset(out9, ' ', 8);
  for (int i = 0; callsign && callsign[i] && i < 7; i++) out9[i] = (char)toupper((unsigned char)callsign[i]);
  out9[7] = module ? (char)toupper((unsigned char)module) : ' ';
  out9[8] = 0;
}

void dstarHeaderInfo(const uint8_t hdr[DSTAR_HEADER_LEN], DStarHeaderInfo &h) {
  h.flag1 = hdr[DSH_FLAG1];
  dstarGetField(hdr, DSH_RPT2, 8, h.rpt2);
  dstarGetField(hdr, DSH_RPT1, 8, h.rpt1);
  dstarGetField(hdr, DSH_UR, 8, h.ur);
  dstarGetField(hdr, DSH_MY, 8, h.my);
  dstarGetField(hdr, DSH_SUFFIX, 4, h.suffix);
  h.crcOk = dstarHeaderCrcOk(hdr);
}

void dstarHeaderBuild(uint8_t hdr[DSTAR_HEADER_LEN], const char *rpt2, const char *rpt1, const char *ur,
                      const char *my, const char *suffix, uint8_t flag1) {
  hdr[DSH_FLAG1] = flag1;
  hdr[DSH_FLAG2] = 0;
  hdr[DSH_FLAG3] = 0;
  dstarSetField(hdr, DSH_RPT2, rpt2, 8);
  dstarSetField(hdr, DSH_RPT1, rpt1, 8);
  dstarSetField(hdr, DSH_UR, ur, 8);
  dstarSetField(hdr, DSH_MY, my, 8);
  dstarSetField(hdr, DSH_SUFFIX, suffix, 4);
  dstarHeaderAddCrc(hdr);
}

// ---------------------------------------------------------------------------------------------
// Voice frames
// ---------------------------------------------------------------------------------------------
bool dstarIsSyncFrame(const uint8_t frame[DSTAR_FRAME_LEN]) {
  return memcmp(frame + DSTAR_AMBE_LEN, DSTAR_SYNC, 3) == 0;
}

bool dstarIsEndPattern(const uint8_t frame[DSTAR_FRAME_LEN]) {
  static const uint8_t AIR[6] = {0x55, 0x55, 0x55, 0x55, 0xC8, 0x7A};
  return memcmp(frame, DSTAR_END_FRAME, 3) == 0 || memcmp(frame, AIR, 6) == 0;
}

void dstarNullFrame(uint8_t frame[DSTAR_FRAME_LEN], uint8_t seq) {
  memcpy(frame, DSTAR_NULL_AMBE, DSTAR_AMBE_LEN);
  memcpy(frame + DSTAR_AMBE_LEN, seq == 0 ? DSTAR_SYNC : DSTAR_NULL_SLOW, 3);
}

// ---------------------------------------------------------------------------------------------
// Slow data text
// ---------------------------------------------------------------------------------------------
void DStarSlowText::reset() {
  memset(text, ' ', DSTAR_TEXT_LEN);
  text[DSTAR_TEXT_LEN] = 0;
  mask = 0;
  haveHalf = false;
}

bool DStarSlowText::add(uint8_t seq, const uint8_t sd[3]) {
  if (seq == 0 || seq > 20) { haveHalf = false; return false; }
  uint8_t d[3];
  for (int i = 0; i < 3; i++) d[i] = sd[i] ^ DSTAR_SCRAMBLER[i];
  if (seq & 1) {                                   // frames 1, 3, 5 ... start a 6-byte block
    memcpy(half, d, 3);
    haveHalf = true;
    return false;
  }
  if (!haveHalf) return false;
  haveHalf = false;
  uint8_t block[6] = {half[0], half[1], half[2], d[0], d[1], d[2]};
  if ((block[0] & 0xF0) != 0x40) return false;     // not a text block (GPS, header, filler ...)
  uint8_t idx = block[0] & 0x0F;
  if (idx > 3) return false;
  bool was = complete();
  for (int i = 0; i < 5; i++) {
    uint8_t c = block[1 + i];
    text[idx * 5 + i] = (c >= 0x20 && c < 0x7F) ? (char)c : ' ';
  }
  mask |= (uint8_t)(1 << idx);
  return !was && complete();
}

void dstarSlowTextEncode(const char *text, uint8_t seq, uint8_t out[3]) {
  if (seq == 0) { memcpy(out, DSTAR_SYNC, 3); return; }
  uint8_t d[3] = {0x66, 0x66, 0x66};               // filler
  if (seq <= 8) {
    int blk = (seq - 1) / 2;
    uint8_t block[6];
    block[0] = (uint8_t)(0x40 | blk);
    int n = text ? (int)strlen(text) : 0;
    for (int i = 0; i < 5; i++) {
      int k = blk * 5 + i;
      block[1 + i] = (uint8_t)(k < n && (uint8_t)text[k] >= 0x20 && (uint8_t)text[k] < 0x7F ? text[k] : ' ');
    }
    memcpy(d, block + ((seq - 1) % 2) * 3, 3);
  }
  for (int i = 0; i < 3; i++) out[i] = d[i] ^ DSTAR_SCRAMBLER[i];
}

// ---------------------------------------------------------------------------------------------
// UR commands and reflector names
// ---------------------------------------------------------------------------------------------
static bool knownPrefix(const char *s) {
  return !strncmp(s, "REF", 3) || !strncmp(s, "XRF", 3) || !strncmp(s, "XLX", 3) || !strncmp(s, "DCS", 3);
}

DStarUrParsed dstarParseUr(const char *ur8) {
  DStarUrParsed r;
  r.cmd = DSU_NONE;
  r.reflector[0] = 0;
  r.module = 0;
  if (!ur8) return r;
  char u[9];
  for (int i = 0; i < 8; i++) u[i] = (char)toupper((unsigned char)(ur8[i] ? ur8[i] : ' '));
  u[8] = 0;
  bool blank7 = true;
  for (int i = 0; i < 7; i++) if (u[i] != ' ') blank7 = false;
  if (blank7) {
    if (u[7] == 'U') r.cmd = DSU_UNLINK;
    else if (u[7] == 'I') r.cmd = DSU_INFO;
    else if (u[7] == 'E') r.cmd = DSU_ECHO;
    return r;
  }
  if (u[7] != 'L' || u[6] < 'A' || u[6] > 'Z' || !knownPrefix(u)) return r;
  for (int i = 3; i < 6; i++) if (!isalnum((unsigned char)u[i])) return r;
  r.cmd = DSU_LINK;
  memcpy(r.reflector, u, 6);
  r.reflector[6] = 0;
  r.module = u[6];
  return r;
}

DStarProto dstarReflectorProto(const char *name) {
  if (!name) return DSP_NONE;
  if (!strncasecmp(name, "XRF", 3)) return DSP_DEXTRA;
  if (!strncasecmp(name, "DCS", 3) || !strncasecmp(name, "XLX", 3)) return DSP_DCS;
  if (!strncasecmp(name, "REF", 3)) return DSP_DPLUS;
  return DSP_NONE;
}

uint16_t dstarProtoPort(DStarProto p) {
  return p == DSP_DEXTRA ? DEXTRA_PORT : p == DSP_DCS ? DCS_PORT : p == DSP_DPLUS ? 20001 : 0;
}

const char *dstarProtoName(DStarProto p) {
  return p == DSP_DEXTRA ? "DExtra" : p == DSP_DCS ? "DCS" : p == DSP_DPLUS ? "DPlus" : "?";
}

bool dstarNormaliseReflector(const char *in, char out7[7]) {
  if (!in) return false;
  char s[16];
  int n = 0;
  for (; *in && n < 15; in++)
    if (!isspace((unsigned char)*in) && *in != '-') s[n++] = (char)toupper((unsigned char)*in);
  s[n] = 0;
  if (n < 4 || n > 6 || !knownPrefix(s)) return false;
  const char *rest = s + 3;
  int rl = n - 3;
  bool digits = true;
  for (int i = 0; i < rl; i++) {
    if (!isalnum((unsigned char)rest[i])) return false;
    if (!isdigit((unsigned char)rest[i])) digits = false;
  }
  if (rl < 3 && !digits) return false;
  memcpy(out7, s, 3);
  int pad = 3 - rl;
  for (int i = 0; i < 3; i++) out7[3 + i] = i < pad ? '0' : rest[i - pad];
  out7[6] = 0;
  return true;
}

// ---------------------------------------------------------------------------------------------
// DExtra
// ---------------------------------------------------------------------------------------------
static void callField(uint8_t *out, const char *callsign, char module) {
  char c[9];
  dstarRepeaterCall(callsign, module, c);
  memcpy(out, c, 8);
}

void dextraBuildConnect(uint8_t out[DEXTRA_CONNECT_LEN], const char *callsign, char module, char reflModule) {
  callField(out, callsign, ' ');                   // callsign(7) + ' '
  out[8] = (uint8_t)module;
  out[9] = (uint8_t)(reflModule ? reflModule : ' ');
  out[10] = 0x00;
}

void dextraBuildPoll(uint8_t out[DEXTRA_POLL_LEN], const char *callsign, char module) {
  callField(out, callsign, module);
  out[8] = 0x00;
}

void dextraBuildHeader(uint8_t out[DEXTRA_HEADER_LEN], uint16_t streamId, const uint8_t hdr[DSTAR_HEADER_LEN]) {
  memcpy(out, DSVT_HEADER_TAG, 12);
  out[12] = (uint8_t)(streamId & 0xFF);
  out[13] = (uint8_t)(streamId >> 8);
  out[14] = 0x80;
  memcpy(out + 15, hdr, DSTAR_HEADER_LEN);
  dstarHeaderAddCrc(out + 15);
}

void dextraBuildFrame(uint8_t out[DEXTRA_FRAME_LEN], uint16_t streamId, uint8_t seq,
                      const uint8_t frame[DSTAR_FRAME_LEN], bool last) {
  memcpy(out, DSVT_FRAME_TAG, 12);
  out[12] = (uint8_t)(streamId & 0xFF);
  out[13] = (uint8_t)(streamId >> 8);
  out[14] = (uint8_t)((seq % 21) | (last ? 0x40 : 0));
  memcpy(out + 15, last ? DSTAR_END_FRAME : frame, DSTAR_FRAME_LEN);
}

static bool isAckNak(const uint8_t *p, int len, const char *tag) {
  return len == 14 && memcmp(p + 10, tag, 3) == 0;
}

DStarPktType dextraPacketType(const uint8_t *pkt, int len) {
  if (!pkt || len <= 0) return DPK_UNKNOWN;
  if (len >= 15 && memcmp(pkt, "DSVT", 4) == 0) {
    if (len == DEXTRA_HEADER_LEN && pkt[4] == 0x10) return DPK_HEADER;
    if (len == DEXTRA_FRAME_LEN && pkt[4] == 0x20) return DPK_FRAME;
    return DPK_UNKNOWN;
  }
  if (isAckNak(pkt, len, "ACK")) return DPK_ACK;
  if (isAckNak(pkt, len, "NAK")) return DPK_NAK;
  if (len == 9) return DPK_POLL;
  if (len == 12 && memcmp(pkt, "DISCONNECTED", 12) == 0) return DPK_DISCONNECT;
  if (len == 11 && pkt[9] == ' ') return DPK_DISCONNECT;
  return DPK_UNKNOWN;
}

bool dextraParse(const uint8_t *pkt, int len, DStarNetFrame &f) {
  DStarPktType t = dextraPacketType(pkt, len);
  if (t != DPK_HEADER && t != DPK_FRAME) return false;
  f.streamId = (uint16_t)(pkt[12] | (pkt[13] << 8));
  if (t == DPK_HEADER) {
    f.seq = 0;
    f.last = false;
    f.frame = nullptr;
    f.header = pkt + 15;
    return true;
  }
  f.seq = pkt[14] & 0x1F;
  f.last = (pkt[14] & 0x40) != 0;
  f.frame = pkt + 15;
  f.header = nullptr;
  return f.seq <= 20;
}

// ---------------------------------------------------------------------------------------------
// DCS
// ---------------------------------------------------------------------------------------------
void dcsBuildConnect(uint8_t out[DCS_CONNECT_LEN], const char *callsign, char module, const char *reflector,
                     char reflModule, const char *html) {
  memset(out, 0, DCS_CONNECT_LEN);
  callField(out, callsign, ' ');
  out[8] = (uint8_t)module;
  out[9] = (uint8_t)reflModule;
  out[10] = 0x00;
  callField(out + 11, reflector, ' ');
  if (html) {
    size_t n = strlen(html);
    if (n > 500) n = 500;
    memcpy(out + 19, html, n);
  }
}

void dcsBuildUnlink(uint8_t out[DCS_UNLINK_LEN], const char *callsign, char module, const char *reflector) {
  callField(out, callsign, ' ');
  out[8] = (uint8_t)module;
  out[9] = ' ';
  out[10] = 0x00;
  callField(out + 11, reflector, ' ');
}

void dcsBuildPoll(uint8_t out[DCS_POLL_LEN], const char *callsign, char module, const char *reflector, char reflModule) {
  callField(out, callsign, module);
  out[8] = 0x00;
  callField(out + 9, reflector, reflModule);
}

void dcsBuildVoice(uint8_t out[DCS_VOICE_LEN], const uint8_t hdr[DSTAR_HEADER_LEN], uint16_t streamId, uint8_t seq,
                   const uint8_t frame[DSTAR_FRAME_LEN], uint32_t counter, const char *text, bool last) {
  memset(out, 0, DCS_VOICE_LEN);
  memcpy(out, "0001", 4);
  memcpy(out + 4, hdr, 39);
  out[43] = (uint8_t)(streamId & 0xFF);
  out[44] = (uint8_t)(streamId >> 8);
  out[45] = (uint8_t)((seq % 21) | (last ? 0x40 : 0));
  memcpy(out + 46, last ? DSTAR_END_FRAME : frame, DSTAR_FRAME_LEN);
  out[58] = (uint8_t)(counter & 0xFF);
  out[59] = (uint8_t)((counter >> 8) & 0xFF);
  out[60] = (uint8_t)((counter >> 16) & 0xFF);
  out[61] = 0x01;
  out[62] = 0x00;
  out[63] = 0x21;
  for (int i = 0; i < DSTAR_TEXT_LEN; i++) {
    char c = (text && i < (int)strlen(text)) ? text[i] : ' ';
    out[64 + i] = (uint8_t)((uint8_t)c >= 0x20 && (uint8_t)c < 0x7F ? c : ' ');
  }
}

DStarPktType dcsPacketType(const uint8_t *pkt, int len) {
  if (!pkt || len <= 0) return DPK_UNKNOWN;
  if (len >= DCS_VOICE_LEN && memcmp(pkt, "0001", 4) == 0) return DPK_DCS_VOICE;
  if (isAckNak(pkt, len, "ACK")) return DPK_ACK;
  if (isAckNak(pkt, len, "NAK")) return DPK_NAK;
  if (len == 22 || len == 17 || len == 9) return DPK_POLL;
  if ((len == 11 || len == 19) && pkt[9] == ' ') return DPK_DISCONNECT;
  return DPK_UNKNOWN;
}

bool dcsParseVoice(const uint8_t *pkt, int len, DStarNetFrame &f) {
  if (dcsPacketType(pkt, len) != DPK_DCS_VOICE) return false;
  f.header = pkt + 4;
  f.streamId = (uint16_t)(pkt[43] | (pkt[44] << 8));
  f.seq = pkt[45] & 0x1F;
  f.last = (pkt[45] & 0x40) != 0;
  f.frame = pkt + 46;
  return f.seq <= 20;
}

void dcsHeaderToRadio(const uint8_t *hdr39, uint8_t out[DSTAR_HEADER_LEN]) {
  memcpy(out, hdr39, 39);
  dstarHeaderAddCrc(out);
}

// ---------------------------------------------------------------------------------------------
// Host lists
// ---------------------------------------------------------------------------------------------
bool dstarParseHostLine(const char *line, DStarReflector &r) {
  if (!line) return false;
  while (*line == ' ' || *line == '\t') line++;
  if (!*line || *line == '#') return false;
  char name[16], host[64];
  int n = 0;
  while (*line && !isspace((unsigned char)*line) && n < 15) name[n++] = *line++;
  name[n] = 0;
  while (*line == ' ' || *line == '\t') line++;
  int h = 0;
  while (*line && !isspace((unsigned char)*line) && h < 63) host[h++] = *line++;
  host[h] = 0;
  char norm[7];
  if (!dstarNormaliseReflector(name, norm) || strlen(name) != 6) return false;
  if (h < 3 || h >= (int)sizeof(r.host)) return false;
  DStarProto p = dstarReflectorProto(norm);
  if (p == DSP_NONE) return false;
  memset(&r, 0, sizeof(r));
  memcpy(r.name, norm, 7);
  memcpy(r.host, host, h + 1);
  r.proto = (uint8_t)p;
  return true;
}
