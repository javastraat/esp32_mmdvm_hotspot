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
 * p25_codec.h - APCO Project 25 phase 1 (C4FM) frame fields and the P25 reflector packets
 * Ported from fernandofatech's Community Edition fork (9a98529), all credit to him.
 *
 * Pure C++ (no Arduino), tested on the host (test/test_p25nxdn.cpp). Written for this project from
 * the structure of the air interface; the test vectors were produced with G4KLX MMDVMHost, so both
 * sides agree bit for bit.
 *
 * A frame starts with 48 bits of sync and 64 bits of NID. Every 72 bits the air interface carries a
 * pair of status bits (positions 70+72k and 71+72k) that are not part of the data: the functions
 * below skip them, as the receiver does.
 *   NID:  NAC (12 bits) + DUID (4 bits), BCH(63,16) code, plus one parity bit (set on LDU1/LDU2)
 *   HDU:  header, 792 bits: MI, algorithm, key id, talkgroup. Golay(18,6) + RS(36,20,17)
 *   LDU1: 1728 bits: 9 IMBE voice frames + link control (source, destination) + low speed data
 *   LDU2: 1728 bits: 9 IMBE voice frames + encryption sync (MI, algorithm, key id) + low speed data
 *         The LC / ES words are 24 hex digits (6 bits) protected by Hamming(10,6) and
 *         RS(24,12,13) (LDU1) or RS(24,16,9) (LDU2).
 *   TDU:  terminator, 144 bits (sync + NID + status)
 * IMBE: 88 voice bits per frame, sent as 144 bits (4 x Golay(23,12), 3 x Hamming(15,11), 7 raw,
 *       partly whitened, interleaved). The voice itself is never transcoded.
 *
 * Network (P25Reflector / P25Gateway protocol, UDP): one LDU travels as nine records, one IMBE each:
 *   LDU1: 0x62 (22 bytes) 0x63 (14) 0x64 LCF/MFId (17) 0x65 destination (17) 0x66 source (17)
 *         0x67 0x68 0x69 (17) 0x6A low speed data (16)
 *   LDU2: 0x6B (22) 0x6C (14) 0x6D 0x6E 0x6F MI (17) 0x70 algorithm/key (17) 0x71 0x72 (17) 0x73 (16)
 *   0x80 (17 bytes): end of the call
 *   0xF0 + callsign(10): poll, every 5 s (the reflector answers with 0xF0 + its name)
 *   0xF1 + callsign(10): unlink
 */
#pragma once
#include <stdint.h>
#include <stddef.h>

static const int P25_HDR_BYTES = 99;          // 792 bits
static const int P25_LDU_BYTES = 216;         // 1728 bits
static const int P25_TERM_BYTES = 18;         // 144 bits
static const int P25_TERMLC_BYTES = 54;       // 432 bits
static const int P25_SYNC_BYTES = 6;
static const int P25_LDU_MS = 180;            // one LDU on air
static const int P25_IMBE_BYTES = 11;         // 88 bits
static const int P25_IMBE_RAW_BYTES = 18;     // 144 bits with FEC, interleaved and whitened, as on air
static const int P25_POLL_LEN = 11;
static const uint16_t P25_NAC_ANY = 0xF7E;    // "receive any NAC"
static const uint16_t P25_DEFAULT_NAC = 0x293;

enum : uint8_t { P25_DUID_HDU = 0x0, P25_DUID_TDU = 0x3, P25_DUID_LDU1 = 0x5, P25_DUID_TSDU = 0x7,
                 P25_DUID_LDU2 = 0xA, P25_DUID_PDU = 0xC, P25_DUID_TDULC = 0xF };
enum : uint8_t { P25_LCF_GROUP = 0x00, P25_LCF_PRIVATE = 0x03 };
static const uint8_t P25_ALGO_CLEAR = 0x80;

extern const uint8_t P25_SYNC[P25_SYNC_BYTES];
extern const uint8_t P25_NULL_IMBE[P25_IMBE_BYTES];

// ---- Building blocks (exposed for the tests) ----
// Bits [start, stop) of a frame without the status bits <-> a packed bit string (MSB first)
int  p25Extract(const uint8_t *frame, uint8_t *out, int start, int stop);
int  p25Insert(const uint8_t *in, uint8_t *frame, int start, int stop);
// Status bits of the whole frame: "inbound channel busy" (01), what a simplex hotspot sends
void p25AddStatusBits(uint8_t *frame, int bits);
void p25AddSync(uint8_t *frame);
// NID: 64-bit code word (bit 63 = first bit on air)
uint64_t p25NidCodeword(uint16_t nac, uint8_t duid);
void p25NidEncode(uint8_t *frame, uint16_t nac, uint8_t duid);
// Decodes the NID. With nac = the configured NAC (or P25_NAC_ANY), the frame is accepted with up to
// 4 bit errors against the expected words (as MMDVMHost does); `full` also searches all 65536 code
// words (maximum likelihood) so a frame with another NAC can be reported. Returns the bit errors, or
// -1 when nothing is close enough.
int  p25NidDecode(const uint8_t *frame, uint16_t nac, uint16_t &gotNac, uint8_t &duid, bool full);
// Reed-Solomon over GF(64), code word of n hex digits (6 bits) = k data + n-k parity, as the
// shortened RS(63) codes of the standard. Decode returns the corrected symbols or -1.
void p25RsEncode(uint8_t *hex, int n, int k);
int  p25RsDecode(uint8_t *hex, int n, int k);
// Hamming(10,6,3) used by the LC words, Hamming(15,11) "type 1" of IMBE (bit arrays, 1 bit per byte)
void p25Hamming1063Encode(bool *b);
bool p25Hamming1063Decode(bool *b);
void p25Hamming15113Encode(bool *b);
bool p25Hamming15113Decode(bool *b);
// Low speed data byte parity, the (16,8) code of the LSD
uint8_t p25LsdParity(uint8_t v);

// ---- Frame fields (frame = the full frame starting with the sync) ----
struct P25Lc {
  uint8_t lcf = P25_LCF_GROUP;
  uint8_t mfId = 0;
  bool emergency = false;
  uint32_t src = 0;
  uint32_t dst = 0;     // talkgroup (16 bits) or radio id for a private call (24 bits)
};
struct P25Es {          // encryption sync of LDU2 and the header
  uint8_t mi[9] = {0, 0, 0, 0, 0, 0, 0, 0, 0};
  uint8_t algId = P25_ALGO_CLEAR;
  uint16_t kId = 0;
};
bool p25Ldu1Decode(const uint8_t *frame, P25Lc &lc);        // false: RS failed or unknown LCF
void p25Ldu1Encode(uint8_t *frame, const P25Lc &lc);
bool p25Ldu2Decode(const uint8_t *frame, P25Es &es);
void p25Ldu2Encode(uint8_t *frame, const P25Es &es);
bool p25HdrDecode(const uint8_t *frame, P25Es &es, uint8_t &mfId, uint16_t &tg);
void p25HdrEncode(uint8_t *frame, const P25Es &es, uint8_t mfId, uint16_t tg);
void p25LsdDecode(const uint8_t *frame, uint8_t &lsd1, uint8_t &lsd2);
void p25LsdEncode(uint8_t *frame, uint8_t lsd1, uint8_t lsd2);
// IMBE voice frame n (0-8) of an LDU <-> 11 bytes. Decode corrects with the FEC and returns the
// number of corrected bits.
int  p25ImbeDecode(const uint8_t *frame, int n, uint8_t imbe[P25_IMBE_BYTES]);
void p25ImbeEncode(uint8_t *frame, int n, const uint8_t imbe[P25_IMBE_BYTES]);
// The same for the 144 bits of one IMBE frame on their own (YSF wide mode carries them like this, as
// MMDVMHost's CAMBEFEC::regenerateIMBE takes them from P25 and YSF alike)
int  p25ImbeRawDecode(const uint8_t raw[P25_IMBE_RAW_BYTES], uint8_t imbe[P25_IMBE_BYTES]);
void p25ImbeRawEncode(const uint8_t imbe[P25_IMBE_BYTES], uint8_t raw[P25_IMBE_RAW_BYTES]);

// ---- Network records ----
// Length of a record by its first byte (0 = not a voice record)
int  p25NetRecordLen(uint8_t type);
// Record i (0-8) of an LDU1 (ldu2 = false) or LDU2, built from the frame and the decoded fields.
// Returns the length; out needs 22 bytes.
int  p25NetBuildRecord(uint8_t *out, int i, bool ldu2, const uint8_t *frame, const P25Lc &lc, const P25Es &es,
                       uint8_t lsd1, uint8_t lsd2);
int  p25NetBuildEnd(uint8_t *out);           // the 0x80 record, 17 bytes
void p25BuildPoll(uint8_t out[P25_POLL_LEN], const char *callsign);
void p25BuildUnlink(uint8_t out[P25_POLL_LEN], const char *callsign);

// Collects the records of a call from the reflector into LDUs for the modem (MMDVMHost P25Control
// logic: missing voice is filled with the last frame, an LDU goes out on its last record).
class P25NetAssembler {
public:
  void reset();
  // Feeds one record; returns how many frames are now ready for the modem (0-3), in order, through
  // frame(i) / frameLen(i). Each frame is complete (sync, NID, status bits).
  int add(const uint8_t *rec, int len, uint16_t nac);
  const uint8_t *frame(int i) const { return m_out[i]; }
  int frameLen(int i) const { return m_outLen[i]; }
  bool active() const { return m_active; }
  P25Lc lc;              // of the current call (from records 0x64/0x65/0x66)
  P25Es es;
  uint32_t lostImbe = 0;
private:
  uint8_t m_ldu1[225];
  uint8_t m_ldu2[225];
  uint8_t m_last[P25_IMBE_BYTES];
  uint8_t m_buf[3][P25_LDU_BYTES];
  const uint8_t *m_out[3];
  int m_outLen[3];
  int m_n = 0;
  bool m_active = false;
  void buildLdu(uint8_t *buf, bool ldu2, uint16_t nac);
  uint8_t *next(int len);
  bool pending(const uint8_t *buf) const;
};
