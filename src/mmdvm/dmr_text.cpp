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
 * dmr_text.cpp - A DMR text message, see dmr_text.h
 */
#include "src/mmdvm/dmr_text.h"
#include <string.h>
#include "src/mmdvm/dmr_lc.h"

static const int      HEADERS = 28;              // IPv4 (20) + UDP (8)
static const uint8_t  RADIO_NET = 12;            // a radio's IP address is 12.x.y.z, with its ID
static const uint16_t TEXT_PORT = 5016;

static void put16(uint8_t *p, uint16_t v) { p[0] = v >> 8; p[1] = (uint8_t)v; }
static void put24(uint8_t *p, uint32_t v) { p[0] = v >> 16; p[1] = v >> 8; p[2] = (uint8_t)v; }

// The checksum of IPv4 and UDP: 16-bit ones' complement sum, continued from an earlier one
static uint32_t sum16(const uint8_t *p, int len, uint32_t sum = 0) {
  for (int i = 0; i < len; i++) sum += i & 1 ? p[i] : (uint32_t)p[i] << 8;
  while (sum >> 16) sum = (sum & 0xFFFF) + (sum >> 16);
  return sum;
}

uint32_t dmrCrc32(const uint8_t *data, int len) {
  uint32_t crc = 0;
  for (int i = 0; i < len; i++) {
    crc ^= (uint32_t)data[i ^ 1] << 24;          // the bytes of each pair change places
    for (int b = 0; b < 8; b++) crc = crc & 0x80000000UL ? (crc << 1) ^ 0x04C11DB7UL : crc << 1;
  }
  return crc;
}

static void addCrc16(uint8_t unit[12], uint16_t mask) { put16(unit + 10, dmrCrcCcitt(unit, 10) ^ mask); }

int dmrBuildText(const char *ascii, uint32_t src, uint32_t dst, uint8_t id, DmrTextUnit *out) {
  int chars = 0;
  while (chars < DMR_TEXT_MAX && ascii[chars]) chars++;
  if (!chars) return 0;

  // The datagram, filled up so that the CRC-32 is at the end of the last block
  const int len = HEADERS + 2 * chars, blocks = (len + 4 + 11) / 12, pad = blocks * 12 - 4 - len;
  uint8_t pkt[DMR_TEXT_BLOCKS * 12];
  memset(pkt, 0, sizeof(pkt));
  uint8_t *ip = pkt, *udp = pkt + 20;
  ip[0] = 0x45;                                  // IPv4, a header of 20 bytes
  put16(ip + 2, len);
  ip[5] = id;
  ip[8] = 64;                                    // time to live
  ip[9] = 17;                                    // UDP
  ip[12] = ip[16] = RADIO_NET;
  put24(ip + 13, src);
  put24(ip + 17, dst);
  put16(ip + 10, ~sum16(ip, 20));
  put16(udp, TEXT_PORT);
  put16(udp + 2, TEXT_PORT);
  put16(udp + 4, len - 20);
  for (int i = 0; i < chars; i++) pkt[HEADERS + 2 * i + 1] = (uint8_t)ascii[i];
  const uint8_t pseudo[4] = {0, 17, udp[4], udp[5]};   // with both addresses: the pseudo header of UDP
  uint16_t check = ~sum16(udp, len - 20, sum16(pseudo, 4, sum16(ip + 12, 8)));
  put16(udp + 6, check ? check : 0xFFFF);        // 0 = no checksum
  uint32_t crc = dmrCrc32(pkt, blocks * 12 - 4);
  for (int i = 0; i < 4; i++) pkt[blocks * 12 - 4 + i] = crc >> (8 * i);

  memset(out, 0, sizeof(DmrTextUnit) * DMR_TEXT_UNITS);
  int n = 0;
  for (int left = DMR_TEXT_PREAMBLES; left > 0; left--) {
    DmrTextUnit &u = out[n++];
    u.dataType = DMR_DT_CSBK;
    u.data[0] = 0x80 | DMR_CSBKO_PREAMBLE;
    u.data[2] = 0x80;                            // data follows, to one radio
    u.data[3] = left + blocks;                   // what comes after this one: preambles, header, blocks
    put24(u.data + 4, dst);
    put24(u.data + 7, src);
    addCrc16(u.data, 0xA5A5);
  }
  DmrTextUnit &h = out[n++];
  h.dataType = DMR_DT_DATA_HEADER;
  h.data[0] = (pad & 0x10) | 0x02;               // unconfirmed data to one radio
  h.data[1] = 4 << 4 | (pad & 0x0F);             // IP data
  put24(h.data + 2, dst);
  put24(h.data + 5, src);
  h.data[8] = 0x80 | blocks;                     // the whole message
  addCrc16(h.data, 0xCCCC);
  for (int i = 0; i < blocks; i++) {
    DmrTextUnit &u = out[n++];
    u.dataType = DMR_DT_RATE_12;
    memcpy(u.data, pkt + 12 * i, 12);
  }
  return n;
}
