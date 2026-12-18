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
 * dstar_codec.h - D-Star header, slow data, UR commands and the DExtra / DCS reflector packets
 * D-Star mode ported from fernandofatech's Community Edition fork
 * (github.com/fernandofatech/esp32-mmdvm-hotspot-ce), all credit to him.
 *
 * Pure C++ (no Arduino), tested on the host (test/test_dstar.cpp). Layouts follow G4KLX MMDVMHost
 * (DStarHeader, DStarSlowData, CRC), G4KLX ircDDBGateway (ConnectData, PollData, HeaderData, AMBEData)
 * and LX3JL xlxd (cdextraprotocol.cpp, cdcsprotocol.cpp).
 *
 * Radio header (41 bytes, what the modem gives and takes):
 *   0 flag1 (0x40 = via a repeater), 1 flag2, 2 flag3, 3 RPT2 (8), 11 RPT1 (8), 19 UR (8), 27 MY (8),
 *   35 MY suffix (4), 39 CRC-CCITT (X.25: reflected 0x1021, init 0xFFFF, inverted), low byte first.
 * Voice frame (12 bytes, 20 ms): 9 bytes AMBE + 3 bytes slow data. Frame 0 of every 21 carries the
 *   sync pattern 55 2D 16 in the slow data; the others carry slow data scrambled with 70 4F 93.
 *
 * DExtra (XRF reflectors, UDP 30001):
 *   link    callsign(7) ' ' module reflModule 0x00                      11 bytes (reflModule ' ' = unlink)
 *   answer  the same 10 bytes + "ACK" 0x00 or "NAK" 0x00               14 bytes
 *   poll    callsign(7) module 0x00                                     9 bytes, both ways
 *   header  "DSVT" 10 00 00 00 20 00 01 02 streamId(2) 80 header(41)   56 bytes
 *   voice   "DSVT" 20 00 00 00 20 00 01 02 streamId(2) seq frame(12)   27 bytes (seq | 0x40 = last)
 * DCS (DCS and XLX reflectors, UDP 30051):
 *   link    callsign(7) ' ' module reflModule 0x00 refl(7) ' ' + 500 bytes of text (HTML)   519 bytes
 *   unlink  callsign(7) ' ' module ' ' 0x00 refl(7) ' '                                     19 bytes
 *   answer  callsign(7) ' ' module reflModule "ACK"/"NAK" 0x00                               14 bytes
 *   poll    ours: callsign(7) module 0x00 refl(7) reflModule (17); the reflector's: 22 bytes
 *   voice   "0001" header-without-CRC(39) streamId(2) seq frame(12) counter(3) 01 00 21 text(20) ... 100 bytes
 */
#pragma once
#include <stdint.h>
#include <stddef.h>

static const int DSTAR_HEADER_LEN = 41;
static const int DSTAR_FRAME_LEN = 12;
static const int DSTAR_AMBE_LEN = 9;
static const int DSTAR_CALL_LEN = 8;
static const int DSTAR_SUFFIX_LEN = 4;
static const int DSTAR_FRAME_MS = 20;
static const int DSTAR_TEXT_LEN = 20;

// Offsets in the 41-byte radio header
enum : uint8_t { DSH_FLAG1 = 0, DSH_FLAG2 = 1, DSH_FLAG3 = 2, DSH_RPT2 = 3, DSH_RPT1 = 11, DSH_UR = 19,
                 DSH_MY = 27, DSH_SUFFIX = 35, DSH_CRC = 39 };
static const uint8_t DSTAR_FLAG_REPEATER = 0x40;

extern const uint8_t DSTAR_SYNC[3];            // slow data of frame 0
extern const uint8_t DSTAR_SCRAMBLER[3];       // slow data scrambler
extern const uint8_t DSTAR_NULL_AMBE[9];       // silence
extern const uint8_t DSTAR_NULL_SLOW[3];       // slow data filler, scrambled
extern const uint8_t DSTAR_END_FRAME[12];      // AMBE + slow data of the last network frame

// ---- CRC ----
uint16_t dstarCrc(const uint8_t *data, int len);             // CRC-CCITT X.25 (check "123456789" = 0x906E)
void     dstarHeaderAddCrc(uint8_t hdr[DSTAR_HEADER_LEN]);
bool     dstarHeaderCrcOk(const uint8_t hdr[DSTAR_HEADER_LEN]);

// ---- Fields ----
// Writes `len` bytes at hdr+off: upper case, padded with spaces, cut at len
void dstarSetField(uint8_t *hdr, int off, const char *text, int len);
// Reads `len` bytes into a C string without trailing spaces (out has len + 1 bytes). Non-printable -> '?'
int  dstarGetField(const uint8_t *hdr, int off, int len, char *out);
// "PU2TQF" + 'B' -> "PU2TQF B" (callsign cut at 7, module in the 8th place)
void dstarRepeaterCall(const char *callsign, char module, char out9[9]);

struct DStarHeaderInfo {
  uint8_t flag1;
  char rpt2[9], rpt1[9], ur[9], my[9], suffix[5];   // trimmed
  bool crcOk;
};
void dstarHeaderInfo(const uint8_t hdr[DSTAR_HEADER_LEN], DStarHeaderInfo &h);
// Header from the fields (CRC added). Empty fields become spaces; flags 0, 0, 0 unless given.
void dstarHeaderBuild(uint8_t hdr[DSTAR_HEADER_LEN], const char *rpt2, const char *rpt1, const char *ur,
                      const char *my, const char *suffix, uint8_t flag1 = 0);

// ---- Voice frames ----
bool dstarIsSyncFrame(const uint8_t frame[DSTAR_FRAME_LEN]);
bool dstarIsEndPattern(const uint8_t frame[DSTAR_FRAME_LEN]);
void dstarNullFrame(uint8_t frame[DSTAR_FRAME_LEN], uint8_t seq);   // silence (sync on seq 0)

// ---- Slow data text (20 characters in four blocks of five) ----
struct DStarSlowText {
  char text[DSTAR_TEXT_LEN + 1];
  uint8_t mask;          // blocks received (bit 0..3)
  uint8_t half[3];
  bool haveHalf;
  void reset();
  // Feed the slow data (3 bytes, as on air) of frame `seq` (0-20). True when the text just became complete.
  bool add(uint8_t seq, const uint8_t sd[3]);
  bool complete() const { return mask == 0x0F; }
};
// Slow data of frame `seq` for a transmission that carries `text` (frames 1-8 the text, the rest filler)
void dstarSlowTextEncode(const char *text, uint8_t seq, uint8_t out[3]);

// ---- UR field commands (as typed on the radio, the way ircDDBGateway takes them) ----
enum DStarUrCommand : uint8_t { DSU_NONE, DSU_UNLINK, DSU_LINK, DSU_INFO, DSU_ECHO };
struct DStarUrParsed {
  DStarUrCommand cmd;
  char reflector[7];   // "XLX123" for DSU_LINK
  char module;         // 'A'..'Z' for DSU_LINK
};
// ur = the 8 bytes of the UR field (not trimmed). "       U" unlink, "       I" info, "       E" echo,
// "XLX123BL" link XLX123 module B (REF / XRF / XLX / DCS + 3 letters or digits)
DStarUrParsed dstarParseUr(const char *ur8);

// ---- Reflector names ----
enum DStarProto : uint8_t { DSP_NONE = 0, DSP_DEXTRA = 1, DSP_DCS = 2, DSP_DPLUS = 3 };
DStarProto dstarReflectorProto(const char *name);   // XRF -> DExtra, DCS / XLX -> DCS, REF -> DPlus
uint16_t   dstarProtoPort(DStarProto p);           // 30001, 30051, 20001
const char *dstarProtoName(DStarProto p);           // "DExtra", "DCS", "DPlus"
// Normalises "xlx123", "XLX 123", "dcs1" -> "XLX123", "DCS001". False when it is not a reflector name.
bool dstarNormaliseReflector(const char *in, char out7[7]);

// ---- DExtra ----
static const int DEXTRA_PORT = 30001;
static const int DEXTRA_CONNECT_LEN = 11, DEXTRA_POLL_LEN = 9, DEXTRA_HEADER_LEN = 56, DEXTRA_FRAME_LEN = 27;
void dextraBuildConnect(uint8_t out[DEXTRA_CONNECT_LEN], const char *callsign, char module, char reflModule);
void dextraBuildPoll(uint8_t out[DEXTRA_POLL_LEN], const char *callsign, char module);
void dextraBuildHeader(uint8_t out[DEXTRA_HEADER_LEN], uint16_t streamId, const uint8_t hdr[DSTAR_HEADER_LEN]);
void dextraBuildFrame(uint8_t out[DEXTRA_FRAME_LEN], uint16_t streamId, uint8_t seq,
                      const uint8_t frame[DSTAR_FRAME_LEN], bool last);

enum DStarPktType : uint8_t { DPK_UNKNOWN, DPK_ACK, DPK_NAK, DPK_POLL, DPK_HEADER, DPK_FRAME, DPK_DCS_VOICE,
                              DPK_DISCONNECT };
DStarPktType dextraPacketType(const uint8_t *pkt, int len);
struct DStarNetFrame {
  uint16_t streamId;
  uint8_t seq;                // 0-20
  bool last;
  const uint8_t *frame;       // 12 bytes inside the packet
  const uint8_t *header;      // DExtra header: 41 bytes; DCS: 39 bytes (no CRC); nullptr for DExtra voice
};
bool dextraParse(const uint8_t *pkt, int len, DStarNetFrame &f);   // header or voice

// ---- DCS ----
static const int DCS_PORT = 30051;
static const int DCS_CONNECT_LEN = 519, DCS_UNLINK_LEN = 19, DCS_POLL_LEN = 17, DCS_VOICE_LEN = 100;
void dcsBuildConnect(uint8_t out[DCS_CONNECT_LEN], const char *callsign, char module, const char *reflector,
                     char reflModule, const char *html);
void dcsBuildUnlink(uint8_t out[DCS_UNLINK_LEN], const char *callsign, char module, const char *reflector);
void dcsBuildPoll(uint8_t out[DCS_POLL_LEN], const char *callsign, char module, const char *reflector, char reflModule);
// hdr = the 41-byte radio header (its first 39 bytes go in), text = 20 characters of slow data text or nullptr
void dcsBuildVoice(uint8_t out[DCS_VOICE_LEN], const uint8_t hdr[DSTAR_HEADER_LEN], uint16_t streamId, uint8_t seq,
                   const uint8_t frame[DSTAR_FRAME_LEN], uint32_t counter, const char *text, bool last);
DStarPktType dcsPacketType(const uint8_t *pkt, int len);
bool dcsParseVoice(const uint8_t *pkt, int len, DStarNetFrame &f);
// The 41-byte radio header from the 39 header bytes of a DCS packet (CRC added)
void dcsHeaderToRadio(const uint8_t *hdr39, uint8_t out[DSTAR_HEADER_LEN]);

// ---- Reflector lists (DExtra_Hosts.txt / DCS_Hosts.txt: "XRF001<tab>host[<tab>L]") ----
struct DStarReflector {
  char name[8];        // "DCS001", "XRF012"
  char host[40];
  uint8_t proto;       // DStarProto
};
bool dstarParseHostLine(const char *line, DStarReflector &r);
