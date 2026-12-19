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
 * ysfp25_codec.cpp - YSF VW <-> P25 voice frames (see ysfp25_codec.h). No Arduino code.
 * The IMBE FEC and the P25 frame fields are fernandofatech's (p25_codec, from his CE fork); the VW frame layout
 * is the one of tools/test-reflector/make_ysf_vw.cpp (copied from a real Yaesu call).
 */
#include "src/mmdvm/ysfp25_codec.h"
#include <string.h>

bool ImbeFifo::push(const uint8_t *v) {
  if (count == CAP) return false;
  memcpy(f[(head + count) % CAP], v, P25_IMBE_BYTES);
  count++;
  return true;
}

bool ImbeFifo::pop(uint8_t *v) {
  if (!count) { memcpy(v, P25_NULL_IMBE, P25_IMBE_BYTES); return false; }
  memcpy(v, f[head], P25_IMBE_BYTES);
  head = (head + 1) % CAP;
  count--;
  return true;
}

// ---------------------------------------------------------------------------------------------
// YSF VW
// ---------------------------------------------------------------------------------------------
int ysfVwGetImbe(const uint8_t frame[120], const YsfFich &fich, ImbeFifo &fifo) {
  int at[5], fixed = 0;
  int n = ysfVoiceFrSlots(fich, at);
  for (int i = 0; i < n; i++) {
    uint8_t imbe[P25_IMBE_BYTES];
    fixed += p25ImbeRawDecode(frame + at[i], imbe);
    fifo.push(imbe);
  }
  return fixed;
}

static YsfFich vwFich(uint8_t fi, uint8_t fn, uint8_t ft) {
  YsfFich f;
  f.setFi(fi);
  f.b[0] = (uint8_t)((f.b[0] & 0xCF) | (2 << 4));   // CS 2
  f.setCm(1);                                       // radio ID
  f.setFn(fn);
  f.setFt(ft);
  f.setDt(YSF_DT_VOICE_FR);
  return f;
}

void ysfVwBuildHeader(uint8_t fr[120], bool terminator, const char *src) {
  memset(fr, 0, YSF_FRAME_BYTES);
  ysfAddSync(fr);
  ysfFichEncode(vwFich(terminator ? YSF_FI_TERMINATOR : YSF_FI_HEADER, 0, 0), fr);
  uint8_t csd1[20], csd2[20];
  char s[10];
  ysfPadCallsign(src, s);
  memset(csd1, '*', 5);
  memcpy(csd1 + 5, YSF_VW_RADIO_ID, 5);
  memcpy(csd1 + 10, s, 10);
  memset(csd2, ' ', 20);
  ysfCsdEncode(fr, 0, csd1);
  ysfCsdEncode(fr, 1, csd2);
}

bool ImbeToYsfVw::nextFrame(uint8_t fr[120], bool flush) {
  YsfFich f = vwFich(YSF_FI_COMMS, n == 1 ? 1 : 0, n <= 1 ? 1 : 0);
  int at[5];
  int slots = ysfVoiceFrSlots(f, at);
  if (fifo.count < slots && !(flush && fifo.count > 0)) return false;
  memset(fr, 0, YSF_FRAME_BYTES);
  ysfAddSync(fr);
  ysfFichEncode(f, fr);
  if (n == 0) {                                     // the data channel in front of the first two IMBE frames
    uint8_t dch[20];
    memset(dch, ' ', 15);
    memcpy(dch + 15, YSF_VW_RADIO_ID, 5);
    ysfVwDchEncode(fr, dch);
  }
  for (int i = 0; i < slots; i++) {
    uint8_t v[P25_IMBE_BYTES];
    fifo.pop(v);                                    // empty: silence
    p25ImbeRawEncode(v, fr + at[i]);
  }
  n++;
  return true;
}

// ---------------------------------------------------------------------------------------------
// P25
// ---------------------------------------------------------------------------------------------
void p25BuildHdu(uint8_t out[P25_HDR_BYTES], const P25Lc &lc, uint16_t nac) {   // as P25NetAssembler
  memset(out, 0, P25_HDR_BYTES);
  p25AddSync(out);
  p25NidEncode(out, nac, P25_DUID_HDU);
  P25Es clear;
  p25HdrEncode(out, clear, lc.mfId, (uint16_t)lc.dst);
  p25AddStatusBits(out, P25_HDR_BYTES * 8);
}

void p25BuildLdu(uint8_t out[P25_LDU_BYTES], bool ldu2, const uint8_t imbe[9][P25_IMBE_BYTES], const P25Lc &lc,
                 const P25Es &es, uint16_t nac) {
  memset(out, 0, P25_LDU_BYTES);
  p25AddSync(out);
  p25NidEncode(out, nac, ldu2 ? P25_DUID_LDU2 : P25_DUID_LDU1);
  if (ldu2) p25Ldu2Encode(out, es); else p25Ldu1Encode(out, lc);
  for (int i = 0; i < 9; i++) p25ImbeEncode(out, i, imbe[i]);
  p25LsdEncode(out, 0, 0);
  p25AddStatusBits(out, P25_LDU_BYTES * 8);
}

void p25BuildTdu(uint8_t out[P25_TERM_BYTES], uint16_t nac) {
  memset(out, 0, P25_TERM_BYTES);
  p25AddSync(out);
  p25NidEncode(out, nac, P25_DUID_TDU);
  p25AddStatusBits(out, P25_TERM_BYTES * 8);
}

int p25LduGetImbe(const uint8_t frame[P25_LDU_BYTES], ImbeFifo &fifo) {
  int fixed = 0;
  for (int i = 0; i < 9; i++) {
    uint8_t imbe[P25_IMBE_BYTES];
    fixed += p25ImbeDecode(frame, i, imbe);
    fifo.push(imbe);
  }
  return fixed;
}

bool ImbeToP25::nextLdu(uint8_t out[P25_LDU_BYTES], bool flush) {
  if (fifo.count < 9 && !(flush && fifo.count > 0)) return false;
  uint8_t v[9][P25_IMBE_BYTES];
  for (int i = 0; i < 9; i++) fifo.pop(v[i]);      // empty: silence
  P25Es clear;
  p25BuildLdu(out, ldu2, v, lc, clear, nac);
  ldu2 = !ldu2;
  return true;
}
