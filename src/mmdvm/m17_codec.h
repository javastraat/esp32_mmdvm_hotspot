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
 * m17_codec.h - M17 air frames and the mrefd reflector packets
 *
 * Pure C++ (no Arduino), tested on the host (test/test_m17.cpp). Written for this project from the M17
 * specification (M17-Project/M17_spec 2.2) and the mrefd packet description (n7tae/mrefd); the frame
 * test vectors were produced with G4KLX MMDVMHost (the last version with M17, before 9720c7a), so both
 * sides agree bit for bit.
 *
 * A frame is 48 bytes (40 ms on air, 9600 bit/s): 2 bytes of sync and 46 bytes (368 bits) that are
 * coded, interleaved (quadratic permutation, its own inverse) and randomized (fixed 46 byte sequence).
 * This is exactly what the MMDVM_HS modem takes and gives (commands 0x45 LSF, 0x46 stream, 0x49 EOT).
 *   LSF:    the 30 byte Link Setup Frame = DST(6) SRC(6) TYPE(2) META(14) CRC(2), K=5 rate 1/2
 *           convolutional code, puncturing P1 (488 -> 368 bits).
 *   Stream: LICH (5 bytes of the LSF + a 3 bit counter, four Golay(24,12) words = 96 bits) and
 *           FN(2) + payload(16) with the same convolutional code, puncturing P2 (296 -> 272 bits).
 *           Six frames carry the whole LSF, so a receiver that missed the LSF still gets it.
 *   EOT:    the EOT sync (55 5D) repeated over the whole frame.
 *
 * Network (mrefd, UDP 17000):
 *   "CONN" + callsign(6) + module   link        -> "ACKN" (4) or "NACK" (4)
 *   "PING" + callsign(6)            reflector keepalive, about every 3 s -> answer "PONG" + callsign(6)
 *   "DISC" + callsign(6)            unlink (the reflector answers "DISC" alone)
 *   "M17 " + stream id(2) + LSD(28) + FN(2) + payload(16) + CRC(2) = 54 bytes, one per frame,
 *         FN bit 15 = last frame of the stream, CRC over the first 52 bytes.
 * The LSD (DST, SRC, TYPE, META) is handled as opaque bytes: legacy and newer TYPE layouts both pass.
 *
 * Ported from fernandofatech's (Fernando) Community Edition fork
 * (github.com/fernandofatech/esp32-mmdvm-hotspot-ce, commits 082e0e7..c89eb91): all credit to him.
 */
#pragma once
#include <stdint.h>
#include <stddef.h>

static const int M17_FRAME_LEN = 48;          // sync + 46 bytes, what the modem takes and gives
static const int M17_FRAME_MS = 40;
static const int M17_LSF_LEN = 30;            // with the CRC
static const int M17_LSD_LEN = 28;            // DST + SRC + TYPE + META (the network carries this)
static const int M17_META_LEN = 14;
static const int M17_PAYLOAD_LEN = 16;        // Codec 2 3200: two 8 byte frames
static const int M17_NET_LEN = 54;
static const int M17_DEFAULT_PORT = 17000;
static const uint16_t M17_FN_LAST = 0x8000;

// TYPE, legacy layout (spec 2.x): bit 0 stream, bits 1-2 data type (2 = voice), bits 3-4 encryption,
// bits 5-6 encryption subtype / META type, bits 7-10 CAN
static const uint16_t M17_TYPE_VOICE = 0x0005;   // stream, voice (Codec 2 3200), no encryption, CAN 0

extern const uint8_t M17_SYNC_LSF[2];         // 55 F7
extern const uint8_t M17_SYNC_STREAM[2];      // FF 5D
extern const uint8_t M17_SYNC_EOT[2];         // 55 5D
extern const uint8_t M17_SILENCE_3200[8];     // one Codec 2 3200 frame of silence

// ---- CRC (polynomial 0x5935, start 0xFFFF, no reflection, no final xor) ----
uint16_t m17Crc(const uint8_t *data, size_t len);
void     m17LsfAddCrc(uint8_t lsf[M17_LSF_LEN]);
bool     m17LsfCrcOk(const uint8_t lsf[M17_LSF_LEN]);

// ---- Addresses (base 40, 9 characters, 48 bits big endian) ----
// Encodes a callsign / destination: "@ALL" = broadcast, "#PARROT" = hash address. Lower case is
// upper-cased, trailing spaces are kept (they encode to nothing). False when it cannot be encoded.
bool m17EncodeCallsign(const char *cs, uint8_t out[6]);
// Decodes into out (at least 11 bytes): "@ALL", "#PARROT", "PU2TQF"; "" for reserved / extended values
void m17DecodeCallsign(const uint8_t in[6], char out[11]);
// The name a hotspot uses on a reflector: callsign padded to 8 characters + a one-letter suffix
// ("PU2TQF  H", as M17Gateway does). out needs 10 bytes. False without a usable callsign.
bool m17ClientCallsign(const char *callsign, char suffix, char out[10]);

// ---- LSF ----
void     m17LsfBuild(uint8_t lsf[M17_LSF_LEN], const uint8_t dst[6], const uint8_t src[6], uint16_t type,
                     const uint8_t *meta /* 14 bytes or nullptr = zeros */);
uint16_t m17LsfType(const uint8_t *lsd);     // TYPE of an LSF or LSD
// True when TYPE says stream mode (legacy bit 0, or a newer layout that is not packet mode)
bool     m17TypeIsStream(uint16_t type);
bool     m17TypeIsEncrypted(uint16_t type);   // legacy layout only; newer layouts count as clear

// ---- Air frames (48 bytes each) ----
void m17EncodeLsfFrame(const uint8_t lsf[M17_LSF_LEN], uint8_t frame[M17_FRAME_LEN]);
// Returns the corrected bit errors (0..368), or -1 when the CRC is wrong. lsf gets the 30 bytes.
int  m17DecodeLsfFrame(const uint8_t frame[M17_FRAME_LEN], uint8_t lsf[M17_LSF_LEN]);

// Stream frame: lichCount 0..5 = which sixth of the LSF goes into the LICH
void m17EncodeStreamFrame(const uint8_t lsf[M17_LSF_LEN], uint8_t lichCount, uint16_t fn,
                          const uint8_t payload[M17_PAYLOAD_LEN], uint8_t frame[M17_FRAME_LEN]);
struct M17StreamFrame {
  bool    lichOk;            // all four Golay words decoded
  uint8_t lich[6];           // 5 bytes of the LSF + counter << 5
  uint8_t lichCount;         // 0..5 (7 = invalid)
  uint16_t fn;               // with the last-frame bit
  uint8_t payload[M17_PAYLOAD_LEN];
  int     errors;            // corrected bits in FN + payload
};
void m17DecodeStreamFrame(const uint8_t frame[M17_FRAME_LEN], M17StreamFrame &out);
void m17EotFrame(uint8_t frame[M17_FRAME_LEN]);

// Building the LSF from the LICH of six stream frames (late entry: the radio's LSF was missed)
struct M17LichCollector {
  uint8_t lsf[M17_LSF_LEN];
  uint8_t have;              // bit n = sixth n received
  void reset() { have = 0; }
  bool add(const uint8_t lich[6]);  // true once all six are in and the CRC is right
};

// Pieces, exposed for the tests
void m17ConvEncode(const uint8_t *in, int nBits, uint8_t *out);       // + 4 zero flush bits, 2 out per in
// Hard decision Viterbi over nOut symbols (0, 1, or 2 = erased); returns corrected errors
int  m17Viterbi(const uint8_t *sym, int nIn, uint8_t *out, int nOutBits, int erased);
uint16_t m17Interleave(uint16_t i);           // bit position i (0..367) -> its place on air
void m17InterleaveBits(const uint8_t in[46], uint8_t out[46]);
void m17Randomize(uint8_t data46[46]);        // xor with the randomizer sequence (its own inverse)

// ---- Network ----
static const int M17_CONN_LEN = 11, M17_PONG_LEN = 10, M17_DISC_LEN = 10;
void m17BuildConn(uint8_t out[M17_CONN_LEN], const uint8_t me[6], char module);
void m17BuildPong(uint8_t out[M17_PONG_LEN], const uint8_t me[6]);
void m17BuildDisc(uint8_t out[M17_DISC_LEN], const uint8_t me[6]);
void m17BuildStream(uint8_t out[M17_NET_LEN], uint16_t streamId, const uint8_t lsd[M17_LSD_LEN], uint16_t fn,
                    const uint8_t payload[M17_PAYLOAD_LEN]);

enum M17PktType : uint8_t { M17K_NONE, M17K_ACKN, M17K_NACK, M17K_PING, M17K_DISC, M17K_DISC_ACK, M17K_STREAM };
M17PktType m17PacketType(const uint8_t *buf, int len);
struct M17NetStream {
  uint16_t streamId;
  const uint8_t *lsd;        // 28 bytes inside the packet
  uint16_t fn;               // with the last-frame bit
  const uint8_t *payload;    // 16 bytes inside the packet
  bool crcOk;
};
bool m17ParseStream(const uint8_t *buf, int len, M17NetStream &s);

// ---- Reflector list (pistar.uk M17_Hosts.txt: "M17-XOR<TAB>host<TAB>port") ----
struct M17Reflector {
  char name[8];              // "M17-XOR"
  char host[40];
  uint16_t port;
};
bool m17ParseHostLine(const char *line, M17Reflector &r);
// "xor", "M17XOR", "m17-xor" -> "M17-XOR". False when it is not three letters / digits.
bool m17NormaliseReflector(const char *in, char out[8]);
