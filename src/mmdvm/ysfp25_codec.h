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
 * ysfp25_codec.h - YSF wide mode (VW, voice FR) <-> P25 voice without a vocoder (C4FM > P25, P25 > YSF)
 *
 * YSF VW and P25 phase 1 carry the same voice codec, IMBE 4400 bit/s of speech with 7200 bit/s FEC: 144 bits
 * per 20 ms, coded and interleaved the same way in both (MMDVMHost's CAMBEFEC::regenerateIMBE takes them from
 * P25 and YSF alike). A conversion only moves the 88 voice bits of each frame from one frame layout to the
 * other, with the FEC done again (p25ImbeRawDecode / p25ImbeRawEncode, p25ImbeDecode / p25ImbeEncode, from
 * fernandofatech's P25 port). Speech quality is untouched.
 *
 *   YSF VW: 100 ms frames. A Yaesu sends: header (CSD1 = "*****" + radio ID + source), the 1st voice frame
 *           FN 0 FT 1 with the data channel and 2 IMBE, the 2nd FN 1 FT 1 and all the rest FN 0 FT 0 with
 *           5 IMBE each, then a terminator like the header (copied from a real call, see
 *           tools/test-reflector/make_ysf_vw.cpp: a radio ignored frames built differently).
 *   P25:    180 ms LDUs of 9 IMBE, LDU1 (link control: source, talkgroup) and LDU2 (encryption sync) in turn,
 *           a header (HDU) first and a terminator (TDU) last.
 *
 * Reference: G4KLX's YSF2P25 (MMDVM_CM, GPL) for the flow; nothing copied. Pure C++ (no Arduino), host tested.
 */
#pragma once
#include <stdint.h>
#include "src/mmdvm/p25_codec.h"
#include "src/mmdvm/ysf_codec.h"

// FIFO of IMBE voice frames (11 bytes) between the two rates (5 per 100 ms <-> 9 per 180 ms)
struct ImbeFifo {
  static const int CAP = 64;                       // 1.28 s
  uint8_t f[CAP][P25_IMBE_BYTES];
  int head = 0, count = 0;
  void clear() { head = count = 0; }
  bool push(const uint8_t *v);                     // full: the frame is lost (false)
  bool pop(uint8_t *v);                            // empty: silence (P25_NULL_IMBE), false
};

// ---- YSF VW ----
static const char YSF_VW_RADIO_ID[] = "ESP32";     // the radio ID of the frames the bridge builds (5 characters)
// The IMBE frames of a VW voice frame (FN / FT from the FICH say how many: 2 or 5) into the FIFO. Returns the
// number of bits the FEC corrected.
int  ysfVwGetImbe(const uint8_t frame120[120], const YsfFich &fich, ImbeFifo &fifo);
// Header (terminator = false) or terminator of a VW call from src, as a Yaesu sends it
void ysfVwBuildHeader(uint8_t frame120[120], bool terminator, const char *src);
// IMBE frames in, VW voice frames out, numbered as a Yaesu does
struct ImbeToYsfVw {
  ImbeFifo fifo;
  int n = 0;                                       // voice frames built in this call
  void start() { fifo.clear(); n = 0; }
  // Next voice frame when its IMBE frames are waiting; flush = the call ends: pad with silence. False = none now.
  bool nextFrame(uint8_t frame120[120], bool flush);
};

// ---- P25 ----
// Whole frames as the modem sends and takes them: sync, NID, data, status bits
void p25BuildHdu(uint8_t frame99[P25_HDR_BYTES], const P25Lc &lc, uint16_t nac);   // clear, talkgroup lc.dst
void p25BuildLdu(uint8_t frame216[P25_LDU_BYTES], bool ldu2, const uint8_t imbe[9][P25_IMBE_BYTES],
                 const P25Lc &lc, const P25Es &es, uint16_t nac);
void p25BuildTdu(uint8_t frame18[P25_TERM_BYTES], uint16_t nac);
// The 9 IMBE frames of an LDU into the FIFO; returns the bits the FEC corrected
int  p25LduGetImbe(const uint8_t frame216[P25_LDU_BYTES], ImbeFifo &fifo);
// IMBE frames in, LDU1 / LDU2 in turn out (clear: no encryption)
struct ImbeToP25 {
  ImbeFifo fifo;
  P25Lc lc;
  uint16_t nac = P25_DEFAULT_NAC;
  bool ldu2 = false;                               // the next LDU is an LDU2
  void start(const P25Lc &lcIn, uint16_t nacIn) { fifo.clear(); lc = lcIn; nac = nacIn; ldu2 = false; }
  // Next LDU when 9 IMBE frames are waiting; flush = the call ends: pad with silence. False = none now.
  bool nextLdu(uint8_t frame216[P25_LDU_BYTES], bool flush);
};
