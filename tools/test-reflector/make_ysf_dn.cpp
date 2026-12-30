/*
 * ESP32 MMDVM Hotspot
 * Copyright (c) 2025-2026 PD2EMC and PD8JO
 *
 * Amateur Radio Non-Commercial License: free for licensed radio amateurs,
 * no commercial use without the written consent of the authors.
 * See LICENSE in the project root:
 * https://github.com/javastraat/esp32_mmdvm_hotspot
 */

// Builds YSF normal mode (DN, V/D mode 2) test calls from AMBE+2 frames
//
// The DN overs in test-audio/ysf-dn are the AMBE+2 frames of the DMR test calls (9 bytes = 72 bits with the DMR FEC
// per 20 ms, coded with VA3BPF's dmr-vocoder encoder, see test-audio/README.md), put into YSF V/D mode 2 frames with
// fernandofatech's ysf2dmr_codec (src/mmdvm/ysf2dmr_codec.cpp, from his CE fork):
//   header (CSD1 = "**********" + source), then voice frames FN 0..6 (5 AMBE+2 frames each, the data channel
//   carries the destination, the source and blanks), the last one padded with silence, then the terminator.
// One file per over: 120-byte frames, 100 ms each (qso_reflector.py ysf sends them).
// check: reads a .ysf file back the way the web player tap does (voice_tap.cpp) and writes the AMBE+2 frames.
//
// Build (from the project root):
//   c++ -std=c++17 -O2 -I. -o /tmp/make_ysf_dn tools/test-reflector/make_ysf_dn.cpp src/mmdvm/ysf2dmr_codec.cpp \
//       src/mmdvm/ysf_codec.cpp
// Use:  make_ysf_dn make <in.ambe> <SOURCE> <out.ysf>     make_ysf_dn check <in.ysf> <out.ambe>
#include "src/mmdvm/ysf2dmr_codec.h"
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

static int make(const char *in, const char *src, const char *out) {
  std::vector<uint8_t> ambe = readAll(in);
  size_t frames = ambe.size() / DMR_AMBE_BYTES;
  if (!frames) { fprintf(stderr, "%s: no AMBE+2 frames\n", in); return 1; }
  size_t ysfFrames = (frames + YSF_DN_VOICE_PER_FRAME - 1) / YSF_DN_VOICE_PER_FRAME;
  FILE *fo = fopen(out, "wb");
  if (!fo) { fprintf(stderr, "cannot write %s\n", out); return 1; }
  uint8_t fr[120];
  ysf2dmrBuildHeader(fr, false, src, "", false);
  fwrite(fr, 1, 120, fo);
  int bad = 0;
  for (size_t y = 0; y < ysfFrames; y++) {
    uint8_t vch[YSF_DN_VOICE_PER_FRAME][YSF_VCH_BYTES];
    for (int j = 0; j < YSF_DN_VOICE_PER_FRAME; j++) {
      size_t k = y * YSF_DN_VOICE_PER_FRAME + j;
      if (k >= frames) { ysfVchSilence(vch[j]); continue; }
      Ambe49 a;
      if (!dmrAmbeDecode(&ambe[k * DMR_AMBE_BYTES], a)) bad++;
      ysfVchEncode(a, vch[j]);
    }
    ysf2dmrBuildVoice(fr, (uint8_t)(y % (YSF2DMR_FRAME_TOTAL + 1)), src, "", "", vch, false);
    fwrite(fr, 1, 120, fo);
  }
  ysf2dmrBuildHeader(fr, true, src, "", false);
  fwrite(fr, 1, 120, fo);
  fclose(fo);
  printf("%s: %zu AMBE+2 frames -> %zu DN frames (%.1f s)%s\n", out, frames, ysfFrames, ysfFrames * 0.1,
         bad ? " (some frames did not decode)" : "");
  return 0;
}

static int check(const char *in, const char *out) {
  std::vector<uint8_t> d = readAll(in);
  size_t n = d.size() / 120;
  FILE *fo = fopen(out, "wb");
  if (!fo) return 1;
  int heads = 0, ends = 0, voice = 0, other = 0;
  for (size_t i = 0; i < n; i++) {
    const uint8_t *fr = &d[i * 120];
    YsfFich f;
    if (!ysfFichDecode(fr, f)) { other++; continue; }
    if (f.fi() == YSF_FI_HEADER) heads++;
    else if (f.fi() == YSF_FI_TERMINATOR) ends++;
    else if (f.fi() == YSF_FI_COMMS && f.dt() == YSF_DT_VD2) {   // as voiceTapYsf
      uint8_t vch[YSF_DN_VOICE_PER_FRAME][YSF_VCH_BYTES], o[DMR_AMBE_BYTES];
      ysfDnGetVoice(fr, vch);
      for (int j = 0; j < YSF_DN_VOICE_PER_FRAME; j++) {
        Ambe49 a;
        ysfVchDecode(vch[j], a);
        dmrAmbeEncode(a, o);
        fwrite(o, 1, DMR_AMBE_BYTES, fo);
      }
      voice++;
    } else other++;
  }
  fclose(fo);
  printf("%d header, %d DN voice frames, %d terminator, %d other\n", heads, voice, ends, other);
  return heads == 1 && ends == 1 && !other ? 0 : 1;
}

int main(int argc, char **argv) {
  if (argc == 5 && !strcmp(argv[1], "make")) return make(argv[2], argv[3], argv[4]);
  if (argc == 4 && !strcmp(argv[1], "check")) return check(argv[2], argv[3]);
  fprintf(stderr, "use: make_ysf_dn make <in.ambe> <SOURCE> <out.ysf>\n"
                  "     make_ysf_dn check <in.ysf> <out.ambe>\n");
  return 2;
}
