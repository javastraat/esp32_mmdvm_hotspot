/*
 * ESP32 MMDVM Hotspot
 * Copyright (c) 2025-2026 PD2EMC and PD8JO
 *
 * Amateur Radio Non-Commercial License: free for licensed radio amateurs,
 * no commercial use without the written consent of the authors.
 * See LICENSE in the project root:
 * https://github.com/javastraat/esp32_mmdvm_hotspot
 */

// Builds NXDN voice test calls from AMBE+2 frames
//
// The NXDN overs in test-audio/nxdn are the AMBE+2 frames of the DMR test calls (9 bytes = 72 bits with the FEC per
// 20 ms, coded with VA3BPF's dmr-vocoder encoder, see test-audio/README.md) in the network form an NXDN reflector
// sends (NXDNReflector "NXDND" packets, 33 bytes of data each, 80 ms), built with the hotspot's own NXDN code
// (src/mmdvm/nxdn_codec.cpp):
//   header: LICH (RDCH, SACCH non-superframe, FACCH steals all), SACCH idle, the VCALL (group call, 4800 EHR,
//   clear) as FACCH1 in both halves;
//   voice: LICH (SACCH superframe, no steal), the SACCH carrying the VCALL in 4 pieces of 18 bits over 4 frames,
//   two halves with two 49-bit AMBE+2 frames each (the last one padded with silence);
//   trailer: like the header, with TX_REL.
// One file per over: 33-byte records, 80 ms each: header first, trailer last (qso_reflector.py nxdn sends them).
// check: reads a .nxdn file back the way the web player tap does (voice_tap.cpp) and writes the AMBE+2 frames.
//
// Build (from the project root):
//   c++ -std=c++17 -O2 -I. -o /tmp/make_nxdn_voice tools/test-reflector/make_nxdn_voice.cpp \
//       src/mmdvm/nxdn_codec.cpp src/mmdvm/ysf_codec.cpp
// Use:  make_nxdn_voice make <in.ambe> <NXDN ID> <talkgroup> <out.nxdn>    make_nxdn_voice check <in.nxdn> <out.ambe>
#include "src/mmdvm/nxdn_codec.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

static std::vector<uint8_t> readAll(const char *path) {
  std::vector<uint8_t> v;
  FILE *f = fopen(path, "rb");
  if (!f) return v;
  uint8_t buf[4096];
  size_t n;
  while ((n = fread(buf, 1, sizeof buf, f)) > 0) v.insert(v.end(), buf, buf + n);
  fclose(f);
  return v;
}

static const uint8_t RAN = 1;
static const uint8_t AMBE2_SILENCE[9] = {0xB9, 0xE8, 0x81, 0x52, 0x61, 0x73, 0x00, 0x2A, 0x6B};

static int getBit(const uint8_t *b, int i) { return (b[i >> 3] >> (7 - (i & 7))) & 1; }
static void setBit(uint8_t *b, int i, int v) {
  if (v) b[i >> 3] |= 0x80 >> (i & 7);
  else b[i >> 3] &= ~(0x80 >> (i & 7));
}

// layer 3: VCALL or TX_REL, group call, voice call option 0 (4800 EHR), cipher type 0 (clear)
static void layer3(uint8_t d[10], uint8_t type, uint16_t src, uint16_t tg) {
  memset(d, 0, 10);
  d[0] = type;
  d[3] = (uint8_t)(src >> 8); d[4] = (uint8_t)src;
  d[5] = (uint8_t)(tg >> 8);  d[6] = (uint8_t)tg;
}

// header / trailer: the layer 3 message (+ CRC12) as FACCH1 in both halves
static void controlRecord(uint8_t net[NXDN_NET_DATA], uint8_t type, uint16_t src, uint16_t tg) {
  memset(net, 0, NXDN_NET_DATA);
  net[0] = nxdnLichMake(NXDN_RFCT_RDCH, NXDN_USC_SACCH_NS, NXDN_STEAL_FACCH, false);
  static const uint8_t IDLE[3] = {NXDN_MSG_IDLE, 0, 0};
  nxdnSacchMake(net + 1, NXDN_SR_SINGLE, RAN, IDLE);
  uint8_t raw[12] = {0};
  layer3(raw, type, src, tg);
  uint16_t crc = nxdnCrc12(raw, 80);
  raw[10] = (uint8_t)(crc >> 4);
  raw[11] = (uint8_t)((crc & 0x0F) << 4);
  memcpy(net + 5, raw, 12);
  memcpy(net + 19, raw, 12);
}

static int make(const char *in, uint16_t src, uint16_t tg, const char *out) {
  std::vector<uint8_t> ambe = readAll(in);
  size_t frames = ambe.size() / 9;
  if (!frames) { fprintf(stderr, "%s: no AMBE+2 frames\n", in); return 1; }
  size_t records = (frames + 3) / 4;
  ambe.resize(records * 36);
  for (size_t f = frames; f < records * 4; f++) memcpy(&ambe[f * 9], AMBE2_SILENCE, 9);

  FILE *fo = fopen(out, "wb");
  if (!fo) { fprintf(stderr, "cannot write %s\n", out); return 1; }
  uint8_t net[NXDN_NET_DATA], vcall[10];
  controlRecord(net, NXDN_MSG_VCALL, src, tg);
  fwrite(net, 1, NXDN_NET_DATA, fo);
  layer3(vcall, NXDN_MSG_VCALL, src, tg);
  static const uint8_t SR[4] = {NXDN_SR_1_4, NXDN_SR_2_4, NXDN_SR_3_4, NXDN_SR_4_4};
  int fixed = 0;
  for (size_t r = 0; r < records; r++) {
    memset(net, 0, NXDN_NET_DATA);
    net[0] = nxdnLichMake(NXDN_RFCT_RDCH, NXDN_USC_SACCH_SS, NXDN_STEAL_NONE, false);
    uint8_t piece[3] = {0};
    for (int i = 0; i < 18; i++) setBit(piece, i, getBit(vcall, (int)(r % 4) * 18 + i));
    nxdnSacchMake(net + 1, SR[r % 4], RAN, piece);
    fixed += nxdnAmbeDecode(&ambe[r * 36], net + 5);         // 72-bit frames -> 49-bit network frames
    fixed += nxdnAmbeDecode(&ambe[r * 36 + 18], net + 19);
    fwrite(net, 1, NXDN_NET_DATA, fo);
  }
  controlRecord(net, NXDN_MSG_TX_REL, src, tg);
  fwrite(net, 1, NXDN_NET_DATA, fo);
  fclose(fo);
  printf("%s: %zu AMBE+2 frames -> %zu voice records (%.2f s), ID %u, TG %u%s\n", out, frames, records,
         records * 0.08, (unsigned)src, (unsigned)tg, fixed ? " (FEC corrected some bits)" : "");
  return 0;
}

static int check(const char *in, const char *out) {
  std::vector<uint8_t> d = readAll(in);
  size_t n = d.size() / NXDN_NET_DATA;
  FILE *fo = fopen(out, "wb");
  if (!fo) return 1;
  int heads = 0, ends = 0, voice = 0, other = 0;
  for (size_t i = 0; i < n; i++) {
    const uint8_t *net = &d[i * NXDN_NET_DATA];
    uint8_t usc = nxdnLichUsc(net[0]), option = nxdnLichOption(net[0]);
    if (usc == NXDN_USC_SACCH_NS) {
      uint8_t type = net[5] & 0x3F;
      uint16_t src = (uint16_t)((net[8] << 8) | net[9]), dst = (uint16_t)((net[10] << 8) | net[11]);
      if (type == NXDN_MSG_VCALL) { heads++; printf("VCALL %u -> TG %u, cipher %d\n", src, dst, net[12] >> 6); }
      else if (type == NXDN_MSG_TX_REL) { ends++; printf("TX_REL %u -> TG %u\n", src, dst); }
      else other++;
    } else if (usc == NXDN_USC_SACCH_SS && option == NXDN_STEAL_NONE) {   // as voiceTapNxdn
      uint8_t air[18];
      nxdnAmbeEncode(net + 5, air);
      fwrite(air, 1, 18, fo);
      nxdnAmbeEncode(net + 19, air);
      fwrite(air, 1, 18, fo);
      voice++;
    } else other++;
  }
  fclose(fo);
  printf("%d header, %d voice records, %d trailer, %d other\n", heads, voice, ends, other);
  return heads == 1 && ends == 1 && !other ? 0 : 1;
}

int main(int argc, char **argv) {
  if (argc == 6 && !strcmp(argv[1], "make"))
    return make(argv[2], (uint16_t)strtoul(argv[3], nullptr, 10), (uint16_t)strtoul(argv[4], nullptr, 10), argv[5]);
  if (argc == 4 && !strcmp(argv[1], "check")) return check(argv[2], argv[3]);
  fprintf(stderr, "use: make_nxdn_voice make <in.ambe> <NXDN ID> <talkgroup> <out.nxdn>\n"
                  "     make_nxdn_voice check <in.nxdn> <out.ambe>\n");
  return 2;
}
