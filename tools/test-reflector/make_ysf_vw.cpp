/*
 * ESP32 MMDVM Hotspot
 * Copyright (c) 2025-2026 PD2EMC and PD8JO
 *
 * Amateur Radio Non-Commercial License: free for licensed radio amateurs,
 * no commercial use without the written consent of the authors.
 * See LICENSE in the project root:
 * https://github.com/javastraat/esp32_mmdvm_hotspot
 */

// Builds YSF wide mode (VW, voice FR) test calls from IMBE frames
//
// The YSF overs in test-audio/ysf are the P25 overs (test-audio/p25/*.imbe, 11 bytes = 88 IMBE bits per 20 ms)
// put into YSF frames with the hotspot's own code (src/mmdvm/ysf_codec.cpp, p25_codec.cpp), built the way a
// Yaesu radio sends VW (copied from a real call, 2026-12-15; a radio ignored frames built differently):
//   FICH: CS 2, CM 1 (radio ID), DG-ID 0, DT voice FR.
//   header FT 0, CSD1 = "*****" + radio ID + source, CSD2 = spaces; the terminator the same.
//   1st voice frame FN 0 FT 1: data channel (45 bytes in one piece: 15 spaces + radio ID), 9 zero bytes, 2 IMBE;
//   2nd FN 1 FT 1 and all the rest FN 0 FT 0: 5 IMBE each.
//   The radio ID is made up ("ESP32"). One file per over: 120-byte frames, 100 ms each (qso_reflector.py ysf).
// check: reads a .ysf file back the way the web player tap does (voice_tap.cpp) and writes the IMBE frames.
//
// Build (from the project root):
//   c++ -std=c++17 -O2 -I. -o /tmp/make_ysf_vw tools/test-reflector/make_ysf_vw.cpp src/mmdvm/ysf_codec.cpp \
//       src/mmdvm/p25_codec.cpp
// Use:  make_ysf_vw make <in.imbe> <SOURCE> <out.ysf>     make_ysf_vw check <in.ysf> <out.imbe>
#include "src/mmdvm/p25_codec.h"
#include "src/mmdvm/ysf_codec.h"
#include <stdio.h>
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

static const char RADIO_ID[] = "ESP32";              // 5 characters, as a Yaesu's own ID

static YsfFich vwFich(uint8_t fi, uint8_t fn, uint8_t ft) {
  YsfFich f;
  f.setFi(fi);
  f.b[0] = (uint8_t)((f.b[0] & 0xCF) | (2 << 4));  // CS 2
  f.setCm(1);                                       // radio ID
  f.setFn(fn);
  f.setFt(ft);
  f.setDt(YSF_DT_VOICE_FR);
  return f;
}

static void headerOrEnd(uint8_t *fr, uint8_t fi, const char *src) {
  memset(fr, 0, YSF_FRAME_BYTES);
  ysfAddSync(fr);
  ysfFichEncode(vwFich(fi, 0, 0), fr);
  uint8_t csd1[20], csd2[20];
  char s[10];
  ysfPadCallsign(src, s);
  memset(csd1, '*', 5);
  memcpy(csd1 + 5, RADIO_ID, 5);
  memcpy(csd1 + 10, s, 10);
  memset(csd2, ' ', 20);
  ysfCsdEncode(fr, 0, csd1);
  ysfCsdEncode(fr, 1, csd2);
}

static int make(const char *in, const char *src, const char *out) {
  std::vector<uint8_t> imbe = readAll(in);
  if (imbe.size() < P25_IMBE_BYTES) { fprintf(stderr, "no IMBE frames in %s\n", in); return 1; }
  size_t frames = imbe.size() / P25_IMBE_BYTES, k = 0;
  FILE *o = fopen(out, "wb");
  uint8_t fr[YSF_FRAME_BYTES];
  headerOrEnd(fr, YSF_FI_HEADER, src);
  fwrite(fr, 1, sizeof fr, o);
  int written = 0;
  for (int n = 0; k < frames; n++) {
    memset(fr, 0, sizeof fr);
    ysfAddSync(fr);
    YsfFich f = vwFich(YSF_FI_COMMS, n == 1 ? 1 : 0, n <= 1 ? 1 : 0);
    ysfFichEncode(f, fr);
    if (n == 0) {                                   // the data channel in front of the first two IMBE frames
      uint8_t dch[20];
      memset(dch, ' ', 15);
      memcpy(dch + 15, RADIO_ID, 5);
      ysfVwDchEncode(fr, dch);
    }
    int at[5];
    int slots = ysfVoiceFrSlots(f, at);
    for (int i = 0; i < slots; i++) {
      const uint8_t *v = k < frames ? &imbe[k * P25_IMBE_BYTES] : P25_NULL_IMBE;   // the last frame: silence
      p25ImbeRawEncode(v, fr + at[i]);
      k++;
    }
    fwrite(fr, 1, sizeof fr, o);
    written++;
  }
  headerOrEnd(fr, YSF_FI_TERMINATOR, src);
  fwrite(fr, 1, sizeof fr, o);
  fclose(o);
  fprintf(stderr, "%zu IMBE frames -> %d voice frames + header + terminator\n", frames, written);
  return 0;
}

static int check(const char *in, const char *out) {
  std::vector<uint8_t> y = readAll(in);
  FILE *o = fopen(out, "wb");
  int imbeN = 0, errs = 0, bad = 0;
  for (size_t p = 0; p + YSF_FRAME_BYTES <= y.size(); p += YSF_FRAME_BYTES) {
    const uint8_t *fr = &y[p];
    YsfFich f;
    if (!ysfFichDecode(fr, f)) { bad++; continue; }
    if (f.fi() != YSF_FI_COMMS || f.dt() != YSF_DT_VOICE_FR) continue;
    int at[5];
    int n = ysfVoiceFrSlots(f, at);
    for (int i = 0; i < n; i++) {
      uint8_t imbe[P25_IMBE_BYTES];
      errs += p25ImbeRawDecode(fr + at[i], imbe);
      fwrite(imbe, 1, sizeof imbe, o);
      imbeN++;
    }
  }
  fclose(o);
  fprintf(stderr, "%d IMBE frames, %d bits corrected, %d bad FICH\n", imbeN, errs, bad);
  return 0;
}

int main(int argc, char **argv) {
  if (argc == 5 && !strcmp(argv[1], "make")) return make(argv[2], argv[3], argv[4]);
  if (argc == 4 && !strcmp(argv[1], "check")) return check(argv[2], argv[3]);
  fprintf(stderr, "make_ysf_vw make <in.imbe> <SOURCE> <out.ysf> | check <in.ysf> <out.imbe>\n");
  return 2;
}
