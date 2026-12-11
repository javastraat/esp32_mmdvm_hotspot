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
 * nxdn_codec.h - NXDN (4800 baud, 6.25 kHz) frame fields and the NXDN reflector packets
 * Ported from fernandofatech's Community Edition fork (9a98529), all credit to him.
 *
 * Pure C++ (no Arduino), tested on the host (test/test_p25nxdn.cpp). Written for this project from
 * the structure of the air interface; the test vectors were produced with G4KLX MMDVMHost.
 *
 * A frame is 384 bits (48 bytes, 80 ms on air; the modem works in halves of 40 ms):
 *   FSW (20 bits) | LICH (16 bits: 8 bits, each followed by a 1) | SACCH (60 bits) | 288 bits:
 *   four AMBE voice frames of 72 bits, or one / two FACCH1 blocks of 144 bits stealing them.
 *   LICH: RF channel type, functional channel (SACCH superframe or not), steal option, direction.
 *   SACCH: 26 bits (structure + RAN + 18 bits of layer 3) + CRC6, K=5 rate 1/2 code, punctured.
 *          Over a superframe of four frames it carries the 72 bits of a VCALL message.
 *   FACCH1: 80 bits of layer 3 + CRC12, same convolutional code, punctured to 144 bits.
 * The frame on air is scrambled (fixed sequence); the modem gives and takes it scrambled.
 *
 * Network (NXDNReflector / NXDNGateway protocol, UDP):
 *   "NXDNP" + callsign(10) + TG(2)  poll, every 5 s (the reflector echoes it)
 *   "NXDNU" + callsign(10) + TG(2)  unlink
 *   "NXDND" + source(2) + destination(2) + flags(1) + 33 bytes = 43 bytes
 *      flags: 0x01 group call, 0x04 voice header, 0x08 voice trailer
 *      33 bytes (the "Icom" form): LICH(1) + SACCH(4: 26 bits + CRC6) + two halves of 14 bytes:
 *      a FACCH1 (10 bytes + CRC12) or two AMBE frames of 49 bits.
 */
#pragma once
#include <stdint.h>
#include <stddef.h>

static const int NXDN_FRAME_BYTES = 48;
static const int NXDN_FRAME_MS = 80;
static const int NXDN_NET_DATA = 33;
static const int NXDN_PACKET_LEN = 43;
static const int NXDN_POLL_LEN = 17;
static const int NXDN_FACCH1_AT1 = 96;     // bit offsets of the two FACCH1 blocks
static const int NXDN_FACCH1_AT2 = 240;

enum : uint8_t { NXDN_RFCT_RCCH = 0, NXDN_RFCT_RTCH = 1, NXDN_RFCT_RDCH = 2, NXDN_RFCT_RTCH_C = 3 };
enum : uint8_t { NXDN_USC_SACCH_NS = 0, NXDN_USC_UDCH = 1, NXDN_USC_SACCH_SS = 2, NXDN_USC_SACCH_IDLE = 3 };
enum : uint8_t { NXDN_STEAL_FACCH = 0, NXDN_STEAL_FACCH1_1 = 1, NXDN_STEAL_FACCH1_2 = 2, NXDN_STEAL_NONE = 3 };
enum : uint8_t { NXDN_MSG_VCALL = 0x01, NXDN_MSG_TX_REL = 0x08, NXDN_MSG_DCALL_HDR = 0x09, NXDN_MSG_IDLE = 0x10 };
enum : uint8_t { NXDN_SR_SINGLE = 0, NXDN_SR_4_4 = 0, NXDN_SR_3_4 = 1, NXDN_SR_2_4 = 2, NXDN_SR_1_4 = 3 };

// ---- Building blocks (exposed for the tests) ----
void    nxdnAddSync(uint8_t *frame);
bool    nxdnHasSync(const uint8_t *frame, int maxErrs);
void    nxdnScramble(uint8_t *frame);                       // the same call scrambles and descrambles
uint8_t nxdnCrc6(const uint8_t *in, int bits);
uint16_t nxdnCrc12(const uint8_t *in, int bits);
// Rate 1/2 K=5 code: bits -> 2*bits; Viterbi with erasures (soft values 0, 1 = unknown, 2)
void    nxdnConvEncode(const uint8_t *in, uint8_t *out, int bits);
void    nxdnConvDecode(const uint8_t *soft, int bits, uint8_t *out);

// ---- LICH ----
uint8_t nxdnLichMake(uint8_t rfct, uint8_t usc, uint8_t option, bool outbound);   // with the parity bit
bool    nxdnLichDecode(const uint8_t *frame, uint8_t &lich);                      // false = parity wrong
void    nxdnLichEncode(uint8_t *frame, uint8_t lich);
inline uint8_t nxdnLichRfct(uint8_t l)   { return (l >> 6) & 3; }
inline uint8_t nxdnLichUsc(uint8_t l)    { return (l >> 4) & 3; }
inline uint8_t nxdnLichOption(uint8_t l) { return (l >> 2) & 3; }

// ---- SACCH: raw = 4 bytes, 26 bits (structure 2, RAN 6, data 18) + CRC6 ----
bool nxdnSacchDecode(const uint8_t *frame, uint8_t raw[4]);
void nxdnSacchEncode(uint8_t *frame, const uint8_t raw[4]);       // CRC recomputed
void nxdnSacchMake(uint8_t raw[4], uint8_t structure, uint8_t ran, const uint8_t data3[3]);   // 18 data bits
inline uint8_t nxdnSacchRan(const uint8_t raw[4])       { return raw[0] & 0x3F; }
inline uint8_t nxdnSacchStructure(const uint8_t raw[4]) { return (raw[0] >> 6) & 3; }
void nxdnSacchSetRan(uint8_t raw[4], uint8_t ran);                 // CRC recomputed

// ---- FACCH1: raw = 12 bytes, 80 bits of layer 3 + CRC12 ----
bool nxdnFacch1Decode(const uint8_t *frame, int offset, uint8_t raw[12]);
void nxdnFacch1Encode(uint8_t *frame, int offset, const uint8_t raw[12]);   // CRC recomputed

// ---- Layer 3 (VCALL / TX_REL) ----
struct NxdnLayer3 {
  uint8_t d[22] = {0};
  uint8_t type() const  { return d[0] & 0x3F; }
  uint16_t src() const  { return (uint16_t)((d[3] << 8) | d[4]); }
  uint16_t dst() const  { return (uint16_t)((d[5] << 8) | d[6]); }
  bool group() const    { return (d[2] & 0x80) == 0; }
  // Bits [0, bits) of `in` at bit offset `at` (the SACCH superframe puts 18 bits at 0/18/36/54)
  void put(const uint8_t *in, int bits, int at);
};

// ---- AMBE: two 72-bit air frames (18 bytes) <-> two 49-bit network frames (14 bytes) ----
// Decode corrects with the Golay codes and returns the corrected bits.
int  nxdnAmbeDecode(const uint8_t *air18, uint8_t net14[14]);
void nxdnAmbeEncode(const uint8_t *net14, uint8_t *air18);

// ---- Frames between the radio and the network (MMDVMHost NXDNControl logic) ----
// Radio -> network: feed descrambled frames; returns what to send (and the 33 bytes).
class NxdnRfCall {
public:
  enum Result : uint8_t { NONE, HEADER, VOICE, TRAILER, LATE_HEADER, WRONG_RAN };
  void reset() { m_active = false; m_mask = 0; m_l3 = NxdnLayer3(); }
  // `frame` is the 48-byte frame, descrambled. For LATE_HEADER the call starts with `net` holding a
  // made-up header and `net2` the voice frame itself.
  Result process(const uint8_t *frame, uint8_t ran, uint8_t net[NXDN_NET_DATA], uint8_t net2[NXDN_NET_DATA]);
  bool active() const { return m_active; }
  uint16_t src() const { return m_l3.src(); }
  uint16_t dst() const { return m_l3.dst(); }
  bool group() const { return m_l3.group(); }
  uint32_t ambeErrors = 0;
  // The radio stopped without a trailer: the 33 bytes of a TX_REL trailer for the current call
  void trailerNet(uint8_t net[NXDN_NET_DATA], uint8_t ran, uint16_t dst);
private:
  bool m_active = false;
  uint8_t m_mask = 0;
  NxdnLayer3 m_l3;
  void voiceToNet(const uint8_t *frame, uint8_t lich, const uint8_t sacch[4], bool sacchOk, uint8_t *net);
  void headerNet(uint8_t *net, uint8_t ran, uint8_t lich);
};
// Network -> radio: one scrambled frame for the modem from the 33 bytes. Returns false for data the
// modem does not need (UDCH). A call heard without its header starts with a made-up header: then
// `hdr` is filled and hdrMade set.
class NxdnNetCall {
public:
  void reset() { m_active = false; m_mask = 0; m_l3 = NxdnLayer3(); }
  bool process(const uint8_t net[NXDN_NET_DATA], uint8_t ran, uint8_t frame[NXDN_FRAME_BYTES],
               uint8_t hdr[NXDN_FRAME_BYTES], bool &hdrMade, bool &end);
  bool active() const { return m_active; }
  uint16_t src() const { return m_l3.src(); }
  uint16_t dst() const { return m_l3.dst(); }
private:
  bool m_active = false;
  uint8_t m_mask = 0;
  NxdnLayer3 m_l3;
};

// ---- Network packets ----
void nxdnBuildPoll(uint8_t out[NXDN_POLL_LEN], const char *callsign, uint16_t tg);
void nxdnBuildUnlink(uint8_t out[NXDN_POLL_LEN], const char *callsign, uint16_t tg);
void nxdnBuildData(uint8_t out[NXDN_PACKET_LEN], uint16_t src, uint16_t dst, bool group, const uint8_t data[NXDN_NET_DATA]);
struct NxdnPacket {
  uint16_t src = 0, dst = 0;
  bool group = false;
  const uint8_t *data = nullptr;   // 33 bytes, inside the packet
};
bool nxdnParseData(const uint8_t *pkt, int len, NxdnPacket &p);
bool nxdnIsPoll(const uint8_t *pkt, int len);
