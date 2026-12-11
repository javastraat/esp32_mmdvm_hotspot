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
 * fcs_codec.cpp - FCS reflector packets and room numbers (see fcs_codec.h)
 * Ported from fernandofatech's Community Edition fork (9a98529), all credit to him.
 */
#include "src/mmdvm/fcs_codec.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>

const uint16_t FCS_KNOWN_SERVERS[] = {1,   2,   3,   4,   202, 208, 222, 224, 226, 232, 235, 240, 259, 260, 262,
                                      268, 284, 302, 310, 311, 312, 313, 314, 334, 450, 505, 530, 701, 722, 724};
const int FCS_KNOWN_SERVER_COUNT = sizeof(FCS_KNOWN_SERVERS) / sizeof(FCS_KNOWN_SERVERS[0]);

// ---------------------------------------------------------------------------------------------
// Room numbers
// ---------------------------------------------------------------------------------------------
static bool allDigits(const char *s, int n) {
  for (int i = 0; i < n; i++) if (!isdigit((unsigned char)s[i])) return false;
  return true;
}

bool fcsParseRoom(const char *text, uint32_t &room) {
  if (!text) return false;
  char t[16];
  while (*text == ' ') text++;
  int n = 0;
  for (; *text && n < (int)sizeof(t) - 1; text++) t[n++] = (char)toupper((unsigned char)*text);
  if (*text) return false;                           // too long
  while (n && (t[n - 1] == ' ' || t[n - 1] == '\r' || t[n - 1] == '\n')) n--;
  t[n] = 0;
  const char *s = t;
  if (n >= 3 && !strncmp(s, "FCS", 3)) { s += 3; n -= 3; }
  char digits[6];
  if (n == 6 && s[3] == '-' && allDigits(s, 3) && allDigits(s + 4, 2)) {          // 002-90
    memcpy(digits, s, 3);
    memcpy(digits + 3, s + 4, 2);
  } else if (n == 5 && allDigits(s, 5)) {                                         // 00290
    memcpy(digits, s, 5);
  } else if (n == 3 && allDigits(s, 3) && s == t) {                               // 290 (not "FCS290")
    digits[0] = '0'; digits[1] = '0';
    memcpy(digits + 2, s, 3);
  } else {
    return false;
  }
  digits[5] = 0;
  long v = atol(digits);
  if (v < (long)FCS_ROOM_MIN || v > (long)FCS_ROOM_MAX) return false;
  room = (uint32_t)v;
  return true;
}

void fcsRoomId(uint32_t room, char out9[9]) {
  snprintf(out9, 9, "FCS%05lu", (unsigned long)(room % 100000));
}

void fcsRoomName(uint32_t room, char out10[10]) {
  room %= 100000;
  snprintf(out10, 10, "FCS%03lu-%02lu", (unsigned long)(room / 100), (unsigned long)(room % 100));
}

void fcsServerName(uint16_t server, char out7[7]) {
  snprintf(out7, 7, "FCS%03u", (unsigned)(server % 1000));
}

void fcsServerHost(uint16_t server, char *out, int size) {
  snprintf(out, size, "fcs%03u.xreflector.net", (unsigned)(server % 1000));
}

// ---------------------------------------------------------------------------------------------
// Packets
// ---------------------------------------------------------------------------------------------
void fcsBuildPing(uint8_t out[FCS_PING_LEN], const char *callsign, uint32_t room) {
  memcpy(out, "PING", 4);
  memset(out + 4, ' ', 6);
  for (int i = 0; i < 6 && callsign && callsign[i]; i++) out[4 + i] = (uint8_t)toupper((unsigned char)callsign[i]);
  char id[9];
  fcsRoomId(room, id);
  memcpy(out + 10, id, 8);
  memset(out + 18, 0x00, 7);
}

void fcsBuildInfo(uint8_t out[FCS_INFO_LEN], uint32_t rxHz, uint32_t txHz, const char *locator, uint32_t id) {
  char t[96];
  snprintf(t, sizeof(t), "%9lu%9lu%-6.6s%-12.12s%7lu", (unsigned long)rxHz, (unsigned long)txHz,
           locator ? locator : "", "MMDVM", (unsigned long)id);
  memset(out, ' ', FCS_INFO_LEN);
  size_t n = strlen(t);
  memcpy(out, t, n < 43 ? n : 43);                   // FCSNetwork: bytes 43-99 are spaces
}

void fcsBuildUnlink(uint8_t out[FCS_UNLINK_LEN]) { memcpy(out, "CLOSE      ", FCS_UNLINK_LEN); }

void fcsBuildData(uint8_t out[FCS_DATA_LEN], const uint8_t frame[YSF_FRAME_BYTES], uint8_t counter, bool end,
                  uint32_t room) {
  memset(out, ' ', FCS_DATA_LEN);
  memcpy(out, frame, YSF_FRAME_BYTES);
  out[120] = (uint8_t)(((counter & 0x7F) << 1) | (end ? 1 : 0));   // YSFD byte 34
  char id[9];
  fcsRoomId(room, id);
  memcpy(out + 121, id, 8);
}

FcsPacketType fcsPacketType(int len) {
  switch (len) {
    case 7:            return FCS_PKT_KEEPALIVE;
    case 10:           return FCS_PKT_LINKED;
    case FCS_DATA_LEN: return FCS_PKT_DATA;
    default:           return FCS_PKT_UNKNOWN;
  }
}

bool fcsParseData(const uint8_t *pkt, int len, FcsDataPacket &p) {
  if (!pkt || len != FCS_DATA_LEN) return false;
  p.frame = pkt;
  p.counter = (uint8_t)(pkt[120] >> 1);
  p.end = (pkt[120] & 1) != 0;
  bool printable = true;
  for (int i = 0; i < 8; i++) if (pkt[121 + i] < 0x20 || pkt[121 + i] > 0x7E) printable = false;
  if (printable) { memcpy(p.room, pkt + 121, 8); p.room[8] = 0; }
  else p.room[0] = 0;
  return true;
}

bool fcsFrameSource(const uint8_t frame[YSF_FRAME_BYTES], char src11[11]) {
  src11[0] = 0;
  YsfFich f;
  if (!ysfFichDecode(frame, f)) return false;
  if (f.fi() == YSF_FI_HEADER || f.fi() == YSF_FI_TERMINATOR) {
    char dst[11];
    if (!ysfHeaderCallsigns(frame, src11, dst)) { src11[0] = 0; return false; }
  } else if (f.fi() == YSF_FI_COMMS && f.dt() == YSF_DT_VD2 && f.fn() == 1) {
    uint8_t cs[10];
    if (!ysfVd2Decode(frame, cs)) return false;
    ysfFieldToString(cs, src11);
  } else if (f.fi() == YSF_FI_COMMS && (f.dt() == YSF_DT_VD1 || f.dt() == YSF_DT_DATA_FR) && f.fn() == 0) {
    uint8_t csd[20];
    if (!ysfCsdDecode(frame, 0, csd)) return false;
    ysfFieldToString(csd + YSF_CALLSIGN_LEN, src11);
  } else {
    return false;
  }
  char base[11];
  if (!ysfBaseCallsign(src11, base, sizeof(base))) { src11[0] = 0; return false; }   // "*****", spaces
  return true;
}

bool fcsLocator(double lat, double lon, char out7[7]) {
  out7[0] = 0;
  if (!(lat >= -90.0 && lat <= 90.0 && lon >= -180.0 && lon <= 180.0)) return false;
  double x = lon + 180.0, y = lat + 90.0;
  if (x >= 360.0) x = 359.999999;
  if (y >= 180.0) y = 179.999999;
  int fx = (int)(x / 20), fy = (int)(y / 10);
  x -= fx * 20; y -= fy * 10;
  int sx = (int)(x / 2), sy = (int)y;
  x -= sx * 2; y -= sy;
  int ssx = (int)(x * 12), ssy = (int)(y * 24);
  if (ssx > 23) ssx = 23;
  if (ssy > 23) ssy = 23;
  out7[0] = (char)('A' + fx); out7[1] = (char)('A' + fy);
  out7[2] = (char)('0' + sx); out7[3] = (char)('0' + sy);
  out7[4] = (char)('a' + ssx); out7[5] = (char)('a' + ssy);
  out7[6] = 0;
  return true;
}

// ---------------------------------------------------------------------------------------------
// Room list
// ---------------------------------------------------------------------------------------------
bool fcsParseHostLine(const char *line, FcsRoom &r) {
  if (!line || line[0] == '#' || line[0] == 0) return false;
  const char *semi = strchr(line, ';');
  if (!semi || semi - line != 8 || strncmp(line, "FCS", 3) || !allDigits(line + 3, 5)) return false;
  char num[6];
  memcpy(num, line + 3, 5);
  num[5] = 0;
  long id = atol(num);
  if (id < (long)FCS_ROOM_MIN || id > (long)FCS_ROOM_MAX) return false;
  const char *from = semi + 1;
  const char *to = strchr(from, ';');
  if (!to) to = from + strlen(from);
  while (from < to && *from == ' ') from++;
  while (to > from && (to[-1] == ' ' || to[-1] == '\r' || to[-1] == '\n')) to--;
  int n = (int)(to - from);
  if (n > (int)sizeof(r.name) - 1) n = sizeof(r.name) - 1;
  memcpy(r.name, from, n);
  r.name[n] = 0;
  r.id = (uint32_t)id;
  return true;
}

bool fcsRoomHasName(const char *name) {
  if (!name || !name[0]) return false;
  return !((name[0] == 'n' || name[0] == 'N') && (name[1] == 'n' || name[1] == 'N') && name[2] == 0);
}
