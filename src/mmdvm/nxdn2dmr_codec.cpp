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
 * nxdn2dmr_codec.cpp - NXDN <-> DMR voice streams (see nxdn2dmr_codec.h)
 * The FIFO and the DMR burst side are fernandofatech's (ysf2dmr_codec, from his CE fork).
 */
#include "src/mmdvm/nxdn2dmr_codec.h"
#include "src/mmdvm/nxdn_codec.h"
#include <string.h>

static uint32_t getField(const uint8_t *b, int at, int bits) {
  uint32_t v = 0;
  for (int i = 0; i < bits; i++) v = (v << 1) | ((b[(at + i) >> 3] >> (7 - ((at + i) & 7))) & 1);
  return v;
}

static void putField(uint8_t *b, int at, uint32_t v, int bits) {
  for (int i = 0; i < bits; i++) {
    int p = at + i;
    if ((v >> (bits - 1 - i)) & 1) b[p >> 3] |= 0x80 >> (p & 7);
    else b[p >> 3] &= ~(0x80 >> (p & 7));
  }
}

Ambe49 nxdnNetGetAmbe(const uint8_t *half, int frame) {
  int at = frame * 49;
  Ambe49 f;
  f.a = (uint16_t)getField(half, at, 12);
  f.b = (uint16_t)getField(half, at + 12, 12);
  f.c = getField(half, at + 24, 25);
  return f;
}

void nxdnNetPutAmbe(uint8_t *half, int frame, const Ambe49 &f) {
  int at = frame * 49;
  putField(half, at, f.a, 12);
  putField(half, at + 12, f.b, 12);
  putField(half, at + 24, f.c, 25);
}

void nxdn2dmrLayer3(uint8_t d[10], uint8_t type, uint16_t src, uint16_t dst) {
  memset(d, 0, 10);
  d[0] = type;                                    // d[1] CC option 0, d[2] group call, 4800 EHR half duplex
  d[3] = (uint8_t)(src >> 8); d[4] = (uint8_t)src;
  d[5] = (uint8_t)(dst >> 8); d[6] = (uint8_t)dst;
}

void nxdn2dmrControl(uint8_t net[NXDN2DMR_NET], uint8_t type, uint16_t src, uint16_t dst, uint8_t ran) {
  memset(net, 0, NXDN2DMR_NET);
  net[0] = nxdnLichMake(NXDN_RFCT_RDCH, NXDN_USC_SACCH_NS, NXDN_STEAL_FACCH, false);
  static const uint8_t IDLE[3] = {NXDN_MSG_IDLE, 0, 0};
  nxdnSacchMake(net + 1, NXDN_SR_SINGLE, ran, IDLE);
  uint8_t raw[12] = {0};
  nxdn2dmrLayer3(raw, type, src, dst);
  putField(raw, 80, nxdnCrc12(raw, 80), 12);
  memcpy(net + 5, raw, 12);
  memcpy(net + 19, raw, 12);
}

bool Nxdn2DmrUp::putNet(const uint8_t net[NXDN2DMR_NET]) { return nxdnNetToFifo(net, fifo); }

bool nxdnNetToFifo(const uint8_t net[NXDN2DMR_NET], AmbeFifo &fifo) {
  if (nxdnLichUsc(net[0]) != NXDN_USC_SACCH_SS) return false;   // header, trailer, data, idle
  uint8_t option = nxdnLichOption(net[0]);
  bool first = option == NXDN_STEAL_NONE || option == NXDN_STEAL_FACCH1_2;
  bool second = option == NXDN_STEAL_NONE || option == NXDN_STEAL_FACCH1_1;
  if (!first && !second) return false;            // both halves FACCH: no voice
  Ambe49 silence = ambeSilence();
  for (int k = 0; k < 4; k++) {
    bool voice = k < 2 ? first : second;
    fifo.push(voice ? nxdnNetGetAmbe(net + (k < 2 ? 5 : 19), k & 1) : silence);
  }
  return true;
}

void Dmr2NxdnDown::startCall(uint16_t src, uint16_t dst, uint8_t ranIn) {
  start();
  ran = ranIn;
  sr = 0;
  nxdn2dmrLayer3(vcall, NXDN_MSG_VCALL, src, dst);
}

bool Dmr2NxdnDown::nextRecord(uint8_t net[NXDN2DMR_NET], bool flush) {
  if (fifo.count < 4 && !(flush && fifo.count > 0)) return false;
  memset(net, 0, NXDN2DMR_NET);
  net[0] = nxdnLichMake(NXDN_RFCT_RDCH, NXDN_USC_SACCH_SS, NXDN_STEAL_NONE, false);
  static const uint8_t SR[4] = {NXDN_SR_1_4, NXDN_SR_2_4, NXDN_SR_3_4, NXDN_SR_4_4};
  uint8_t piece[3] = {0};
  putField(piece, 0, getField(vcall, sr * 18, 18), 18);
  nxdnSacchMake(net + 1, SR[sr], ran, piece);
  sr = (uint8_t)((sr + 1) % 4);
  Ambe49 silence = ambeSilence();
  for (int k = 0; k < 4; k++) {
    Ambe49 f;
    if (!fifo.pop(f)) f = silence;
    nxdnNetPutAmbe(net + (k < 2 ? 5 : 19), k & 1, f);
  }
  return true;
}

int Ysf2NxdnUp::putFrame(const uint8_t frame[120]) {   // as Ysf2DmrUp::putFrame (fernandofatech's)
  uint8_t vch[YSF_DN_VOICE_PER_FRAME][YSF_VCH_BYTES];
  ysfDnGetVoice(frame, vch);
  int votes = 0;
  for (int j = 0; j < YSF_DN_VOICE_PER_FRAME; j++) {
    Ambe49 f;
    votes += ysfVchDecode(vch[j], f);
    fifo.push(f);                                   // full = 0.6 s behind: the frame is lost
  }
  return votes;
}
