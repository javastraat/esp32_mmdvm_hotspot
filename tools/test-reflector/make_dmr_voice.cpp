/*
 * ESP32 MMDVM Hotspot
 * Copyright (c) 2025-2026 PD2EMC and PD8JO
 *
 * Amateur Radio Non-Commercial License: free for licensed radio amateurs,
 * no commercial use without the written consent of the authors.
 * See LICENSE in the project root:
 * https://github.com/javastraat/esp32_mmdvm_hotspot
 */

// Builds DMR voice test calls from AMBE+2 frames
//
// The DMR overs in test-audio/dmr are the podcast overs coded as AMBE+2 (9 bytes = the 72 channel bits per 20 ms,
// as a DMR voice burst carries three of them), put into DMR bursts with the hotspot's own code
// (src/mmdvm/dmr_encode.cpp), as a radio sends them (MS sourced, direct mode):
//   voice LC header (Full LC: group call, source ID, talkgroup), then superframes of 6 voice bursts:
//   A with the voice sync, B..E with the EMB and the embedded LC, F with the EMB and a null fragment;
//   the last superframe is padded with AMBE+2 silence; then the terminator with LC.
// One file per over: 33-byte bursts, 60 ms each: the header first, the terminator last, the voice bursts in
// between in the order A..F (qso_reflector.py dmr sends them like that).
// check: reads a .dmr file back the way the web player tap does (voice_tap.cpp) and writes the AMBE+2 frames.
//
// The AMBE+2 frames come from VA3BPF's dmr-vocoder (github.com/va3bpf/dmr-vocoder, its command-line encoder
// c/test/ambe_cli.c, used with his permission for amateur radio): see test-audio/README.md.
//
// Build (from the project root):
//   c++ -std=c++17 -O2 -I. -o /tmp/make_dmr_voice tools/test-reflector/make_dmr_voice.cpp \
//       src/mmdvm/dmr_encode.cpp src/mmdvm/dmr_lc.cpp
// Use:  make_dmr_voice make <in.ambe> <DMR ID> <talkgroup> <out.dmr>     make_dmr_voice check <in.dmr> <out.ambe>
#include "src/mmdvm/dmr_encode.h"
#include "src/mmdvm/dmr_lc.h"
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

static const uint8_t COLOR_CODE = 1;
static const uint8_t AMBE2_SILENCE[9] = {0xB9, 0xE8, 0x81, 0x52, 0x61, 0x73, 0x00, 0x2A, 0x6B};

static int voicePos(int k) { return k < 108 ? k : k + 48; }   // voice bit k -> burst bit (48 sync/EMB bits in between)
static int getBit(const uint8_t *b, int i) { return (b[i >> 3] >> (7 - (i & 7))) & 1; }
static void setBit(uint8_t *b, int i, int v) {
  if (v) b[i >> 3] |= 0x80 >> (i & 7);
  else b[i >> 3] &= ~(0x80 >> (i & 7));
}

static int make(const char *in, uint32_t src, uint32_t tg, const char *out) {
  std::vector<uint8_t> ambe = readAll(in);
  if (ambe.size() < 27) { fprintf(stderr, "%s: no AMBE+2 frames\n", in); return 1; }
  size_t frames = ambe.size() / 9;
  size_t bursts = (frames + 2) / 3;
  bursts = (bursts + 5) / 6 * 6;                       // whole superframes
  ambe.resize(bursts * 27);
  for (size_t f = frames; f < bursts * 3; f++) memcpy(&ambe[f * 9], AMBE2_SILENCE, 9);

  FILE *fo = fopen(out, "wb");
  if (!fo) { fprintf(stderr, "cannot write %s\n", out); return 1; }
  uint8_t lc[12], burst[33];
  dmrBuildFullLc(DMR_DT_VOICE_LC_HEADER, src, tg, true, lc);
  dmrBuildDataBurst(DMR_DT_VOICE_LC_HEADER, COLOR_CODE, lc, burst);
  fwrite(burst, 1, 33, fo);
  bool emb[128];
  dmrBuildEmbeddedLc(src, tg, true, emb);
  for (size_t b = 0; b < bursts; b++) {
    dmrBuildVoiceBurst((uint8_t)(b % 6), COLOR_CODE, emb, burst);
    for (int k = 0; k < 216; k++) setBit(burst, voicePos(k), getBit(&ambe[b * 27], k));
    fwrite(burst, 1, 33, fo);
  }
  dmrBuildFullLc(DMR_DT_TERMINATOR_WITH_LC, src, tg, true, lc);
  dmrBuildDataBurst(DMR_DT_TERMINATOR_WITH_LC, COLOR_CODE, lc, burst);
  fwrite(burst, 1, 33, fo);
  fclose(fo);
  printf("%s: %zu frames -> %zu voice bursts (%.1f s), ID %u, TG %u\n", out, frames, bursts, bursts * 0.06,
         (unsigned)src, (unsigned)tg);
  return 0;
}

static int check(const char *in, const char *out) {
  std::vector<uint8_t> d = readAll(in);
  size_t n = d.size() / 33;
  if (n < 3) { fprintf(stderr, "%s: too short\n", in); return 1; }
  DmrFullLc lc;
  bool hdr = dmrDecodeFullLc(&d[0], DMR_DT_VOICE_LC_HEADER, lc);
  printf("header %s: %u -> %s%u\n", hdr ? "ok" : "BAD", (unsigned)lc.src, lc.groupCall ? "TG " : "", (unsigned)lc.dst);
  bool end = dmrDecodeFullLc(&d[(n - 1) * 33], DMR_DT_TERMINATOR_WITH_LC, lc);
  printf("terminator %s: %u -> %s%u\n", end ? "ok" : "BAD", (unsigned)lc.src, lc.groupCall ? "TG " : "", (unsigned)lc.dst);
  FILE *fo = fopen(out, "wb");
  if (!fo) return 1;
  for (size_t b = 1; b + 1 < n; b++) {
    uint8_t ambe[27] = {0};
    for (int k = 0; k < 216; k++) setBit(ambe, k, getBit(&d[b * 33], voicePos(k)));
    fwrite(ambe, 1, 27, fo);
  }
  fclose(fo);
  printf("%zu voice bursts\n", n - 2);
  return hdr && end ? 0 : 1;
}

int main(int argc, char **argv) {
  if (argc == 6 && !strcmp(argv[1], "make"))
    return make(argv[2], (uint32_t)strtoul(argv[3], nullptr, 10), (uint32_t)strtoul(argv[4], nullptr, 10), argv[5]);
  if (argc == 4 && !strcmp(argv[1], "check")) return check(argv[2], argv[3]);
  fprintf(stderr, "use: make_dmr_voice make <in.ambe> <DMR ID> <talkgroup> <out.dmr>\n"
                  "     make_dmr_voice check <in.dmr> <out.ambe>\n");
  return 2;
}
