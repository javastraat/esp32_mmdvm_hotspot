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
 * ysf2dmr_codec.h - C4FM (YSF V/D mode 2, "DN") <-> DMR voice without a vocoder
 *
 * Written by Fernando (fernandofatech) for his CE fork of this firmware
 * (https://github.com/fernandofatech/esp32-mmdvm-hotspot-ce, src/mmdvm/ysf2dmr_codec.*, commit 5637ebf,
 * "C4FM radio on DMR talkgroups"), copied here with thanks: the conversion of one 20 ms frame, the YSF
 * V/D mode 2 frame building, and the speech FIFO with the Ysf2DmrUp / Dmr2YsfDown streams of his C4FM > DMR
 * cross mode (mmdvm_ysf2dmr.cpp). Also used by the web player (voice_tap.cpp: DN voice re-packed as DMR
 * AMBE+2 frames) and by tools/test-reflector/make_ysf_dn.cpp (the DN test calls).
 *
 * Pure C++ (no Arduino). His host tests (test/test_ysf2dmr.cpp in the CE fork) check it against YSF2DMR.
 *
 * Why no vocoder is needed: YSF V/D mode 2 and DMR carry the SAME voice codec, AMBE+2 at 2450 bit/s
 * of speech (49 bits every 20 ms). Only the forward error correction around those 49 bits differs:
 *
 *   49 speech bits = a (12 bits) + b (12 bits) + c (25 bits)
 *
 *   DMR (72 bits per 20 ms, ETSI TS 102 361-1, the "3600x2450" FEC):
 *     a -> Golay(24,12)                                   24 bits
 *     b -> Golay(23,12), XOR a 23-bit PRNG seeded by a      23 bits
 *     c -> sent as it is                                    25 bits
 *     the 72 bits are spread over the frame by a fixed 4-way interleave (A/B/C position tables below)
 *     three 72-bit frames per 60 ms burst: 108 bits | 48 sync/EMB | 108 bits
 *
 *   YSF V/D mode 2 (104 bits per 20 ms, the VCH of each of the 5 blocks of a 100 ms frame):
 *     a, b and the first 3 bits of c: 27 bits, each sent three times (81 bits, majority vote)
 *     the other 22 bits of c: once;  one zero bit  -> 104 bits
 *     whitened with the same PN sequence as the data channel, then interleaved 26 x 4
 *
 * So a conversion is: undo one FEC, redo the other. Speech quality is untouched (bit errors that the
 * first FEC corrects stay corrected). V/D mode 1, voice FR ("VW", IMBE 4400x7200) and data FR frames
 * use another codec or no voice at all and cannot be converted without a vocoder.
 *
 * Reference: the layout above is the one used by G4KLX / CA6JAU YSF2DMR (MMDVM_CM, ModeConv.cpp,
 * GPL-2.0-or-later, https://github.com/juribeparada/MMDVM_CM). That program was used to check the
 * bit layout and to produce the test vectors in test/test_ysf2dmr.cpp; no code was copied from it.
 * The PRNG and the interleave tables are generated here from their definitions (the AMBE 3600x2450
 * c1 modulation, as published in mbelib, and the 26 x 4 interleave), not taken from tables.
 */
#pragma once
#include <stdint.h>
#include <stddef.h>

// One AMBE+2 2450 speech frame (20 ms), split the way both FECs see it
struct Ambe49 {
  uint16_t a = 0;    // 12 bits, most important
  uint16_t b = 0;    // 12 bits
  uint32_t c = 0;    // 25 bits (bit 24 first)
  bool operator==(const Ambe49 &o) const { return a == o.a && b == o.b && c == o.c; }
};

static const int YSF_VCH_BYTES = 13;   // 104 bits
static const int DMR_AMBE_BYTES = 9;   // 72 bits
static const int YSF_DN_VOICE_PER_FRAME = 5;
static const int DMR_VOICE_PER_BURST = 3;

// The 23-bit scrambling sequence for b (bit 22 first), from the 12 bits of a
uint32_t ambePrng23(uint16_t a12);

// ---- One 20 ms frame ----
// YSF VCH (13 bytes as on the air). Returns the number of triplets that needed the majority vote.
int  ysfVchDecode(const uint8_t vch13[YSF_VCH_BYTES], Ambe49 &f);
void ysfVchEncode(const Ambe49 &f, uint8_t vch13[YSF_VCH_BYTES]);
// DMR 72-bit AMBE frame (9 bytes as in the burst). Golay(24,12) on a and Golay(23,12) on b correct
// up to 3 bit errors each. Returns false when a could not be corrected (frame then likely garbled).
bool dmrAmbeDecode(const uint8_t in9[DMR_AMBE_BYTES], Ambe49 &f);
void dmrAmbeEncode(const Ambe49 &f, uint8_t out9[DMR_AMBE_BYTES]);

// ---- Placing the voice in whole frames ----
// The 5 VCH of a YSF V/D mode 2 frame (120 bytes from the sync)
void ysfDnGetVoice(const uint8_t frame120[120], uint8_t vch[YSF_DN_VOICE_PER_FRAME][YSF_VCH_BYTES]);
void ysfDnPutVoice(uint8_t frame120[120], const uint8_t vch[YSF_DN_VOICE_PER_FRAME][YSF_VCH_BYTES]);
// The 3 AMBE frames of a DMR voice burst (33 bytes): bits 0-107 and 156-263
void dmrBurstGetVoice(const uint8_t burst33[33], uint8_t ambe[DMR_VOICE_PER_BURST][DMR_AMBE_BYTES]);
void dmrBurstPutVoice(uint8_t burst33[33], const uint8_t ambe[DMR_VOICE_PER_BURST][DMR_AMBE_BYTES]);

// Silence: the standard DMR AMBE+2 silence frame, and the same frame in YSF form
extern const uint8_t DMR_AMBE_SILENCE[DMR_AMBE_BYTES];
void ysfVchSilence(uint8_t vch13[YSF_VCH_BYTES]);

// ---- YSF V/D mode 2 frames for the radio (network -> RF) ----
// FICH of the frames the bridge sends: group call, frame total 6, V/D mode 2, marked as coming over
// the internet (VoIP, message route busy) like the YSF mode does. fi = YSF_FI_*.
void ysf2dmrFich(uint8_t fi, uint8_t fn, bool lowDeviation, uint8_t *frame120);
// Header (terminator = false) or terminator: sync, FICH, CSD1 = destination + source, CSD2 = blank
void ysf2dmrBuildHeader(uint8_t frame120[120], bool terminator, const char *src, const char *dst, bool lowDeviation);
// Voice frame fn (0-6): sync, FICH, the 5 VCH, and the V/D mode 2 data channel for this frame number
// (fn 0 destination, fn 1 source, fn 2 the talkgroup as "TG 91", others blank)
void ysf2dmrBuildVoice(uint8_t frame120[120], uint8_t fn, const char *src, const char *dst, const char *down,
                       const uint8_t vch[YSF_DN_VOICE_PER_FRAME][YSF_VCH_BYTES], bool lowDeviation);
static const uint8_t YSF2DMR_FRAME_TOTAL = 6;   // FN 0..6

// ---- FIFO of speech frames between the two rates (5 per 100 ms <-> 3 per 60 ms) ----
struct AmbeFifo {
  static const int CAP = 32;
  Ambe49 f[CAP];
  int head = 0, count = 0;
  void clear() { head = count = 0; }
  bool push(const Ambe49 &v) {
    if (count == CAP) return false;
    f[(head + count) % CAP] = v;
    count++;
    return true;
  }
  bool pop(Ambe49 &v) {
    if (!count) return false;
    v = f[head];
    head = (head + 1) % CAP;
    count--;
    return true;
  }
};
// The silence frame as an Ambe49 (decoded once)
Ambe49 ambeSilence();

// ---- Streams (host tested end to end) ----
// RF -> network: YSF V/D mode 2 frames in, DMR voice bursts A-F out (embedded LC for src -> TG)
struct Ysf2DmrUp {
  AmbeFifo fifo;
  uint8_t n = 0;                 // next burst of the superframe: 0 = A (voice sync) .. 5 = F
  uint8_t colorCode = 1;
  bool emb[128];
  void start(uint32_t src, uint32_t dst, uint8_t cc);
  int  putFrame(const uint8_t frame120[120]);   // the 5 speech frames into the FIFO; returns majority votes used
  // Next burst when 3 speech frames are waiting. flush = the call ends: pad with silence and then finish
  // the superframe with silent bursts (so the terminator follows an F). flags = DMRD frame type bits
  // (0x10 for A, 1-5 for B-F). False = nothing to send now.
  bool nextBurst(uint8_t burst33[33], uint8_t &flags, bool flush);
};
// Network -> RF: DMR voice bursts in, the 5 VCH of each YSF V/D mode 2 frame out (FN 0..6)
struct Dmr2YsfDown {
  AmbeFifo fifo;
  uint8_t fn = 0;
  void start() { fifo.clear(); fn = 0; }
  int  putBurst(const uint8_t burst33[33]);       // returns how many AMBE frames failed the Golay check
  bool nextFrame(uint8_t vch[YSF_DN_VOICE_PER_FRAME][YSF_VCH_BYTES], uint8_t &fnOut, bool flush);
};

// ---- Small pure helpers of the bridge (host tested) ----
// Talkgroup range accepted for the bridge (1..16776415, not the control IDs 4000 and 9990)
inline bool ysf2dmrValidTg(uint32_t tg) { return tg >= 1 && tg <= 16776415 && tg != 4000 && tg != 9990; }
