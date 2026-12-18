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
 * ysf_codec.h - Yaesu System Fusion (C4FM) frame fields and the YSF network packets
 * Written by Fernando (fernandofatech) for this project (multi-mode core and YSF reflectors, PR #12),
 * all credit to him.
 *
 * Pure C++ (no Arduino), so it can be tested on a host. Written for this project from the structure
 * of the air interface and checked against frames produced with G4KLX MMDVMHost, so both sides agree
 * bit for bit.
 *
 * A YSF frame is 120 bytes (100 ms on air): 5 bytes sync, 25 bytes FICH, 90 bytes payload
 * (5 blocks of 18 bytes: data channel DCH + voice channel VCH).
 *   FICH: 4 bytes of fields + CRC-CCITT, four Golay(24,12) words, rate 1/2 K=5 convolutional code,
 *         interleaved over 100 dibits.
 *   Header / terminator / V/D mode 1 / FR data: the DCH of each block is 9 bytes (CSD1 in the first
 *         half, CSD2 in the second): 20 bytes whitened + CRC, convolutional code, 9x20 interleave.
 *   V/D mode 2: the DCH is 5 bytes per block: 10 bytes whitened + CRC, 5x20 interleave. Frame
 *         number 0 carries the destination, 1 the source callsign, 2 downlink, 3 uplink.
 * The voice bits (AMBE) are never touched: frames go to the network and back as they are.
 *
 * Network (YSFReflector / YSFGateway protocol, UDP):
 *   "YSFP" + callsign(10)  poll, every 5 s; the reflector answers with "YSFP" + its name
 *   "YSFU" + callsign(10)  unlink
 *   "YSFD" + gateway(10) + source(10) + destination(10) + counter/end(1) + frame(120) = 155 bytes
 *         byte 34: bit 0 = end of transmission, bits 7-1 = frame counter (0-127)
 */
#pragma once
#include <stdint.h>
#include <stddef.h>

static const int YSF_FRAME_BYTES = 120;
static const int YSF_SYNC_LEN = 5;
static const int YSF_FICH_LEN = 25;
static const int YSF_PAYLOAD_OFFSET = YSF_SYNC_LEN + YSF_FICH_LEN;   // 30
static const int YSF_CALLSIGN_LEN = 10;
static const int YSF_DATA_PACKET_LEN = 155;
static const int YSF_POLL_LEN = 14;
static const int YSF_FRAME_MS = 100;

extern const uint8_t YSF_SYNC[YSF_SYNC_LEN];

// FICH frame information (FI)
enum : uint8_t { YSF_FI_HEADER = 0, YSF_FI_COMMS = 1, YSF_FI_TERMINATOR = 2, YSF_FI_TEST = 3 };
// FICH data type (DT)
enum : uint8_t { YSF_DT_VD1 = 0, YSF_DT_DATA_FR = 1, YSF_DT_VD2 = 2, YSF_DT_VOICE_FR = 3 };
// FICH call mode (CM)
enum : uint8_t { YSF_CM_GROUP1 = 0, YSF_CM_GROUP2 = 1, YSF_CM_INDIVIDUAL = 3 };
// FICH message route (MR)
enum : uint8_t { YSF_MR_DIRECT = 0, YSF_MR_NOT_BUSY = 1, YSF_MR_BUSY = 2 };

// The four field bytes of a FICH (the CRC is added by ysfFichEncode)
struct YsfFich {
  uint8_t b[4] = {0, 0, 0, 0};
  uint8_t fi() const   { return (b[0] >> 6) & 3; }
  uint8_t cs() const   { return (b[0] >> 4) & 3; }
  uint8_t cm() const   { return (b[0] >> 2) & 3; }
  uint8_t bn() const   { return b[0] & 3; }
  uint8_t bt() const   { return (b[1] >> 6) & 3; }
  uint8_t fn() const   { return (b[1] >> 3) & 7; }
  uint8_t ft() const   { return b[1] & 7; }
  uint8_t dt() const   { return b[2] & 3; }
  bool    voip() const { return (b[2] & 0x04) != 0; }
  uint8_t mr() const   { return (b[2] >> 3) & 3; }
  bool    dev() const  { return (b[2] & 0x40) != 0; }
  uint8_t dgid() const { return b[3] & 0x7F; }
  void setFi(uint8_t v)   { b[0] = (b[0] & 0x3F) | ((v & 3) << 6); }
  void setCm(uint8_t v)   { b[0] = (b[0] & 0xF3) | ((v & 3) << 2); }
  void setBn(uint8_t v)   { b[0] = (b[0] & 0xFC) | (v & 3); }
  void setBt(uint8_t v)   { b[1] = (b[1] & 0x3F) | ((v & 3) << 6); }
  void setFn(uint8_t v)   { b[1] = (b[1] & 0xC7) | ((v & 7) << 3); }
  void setFt(uint8_t v)   { b[1] = (b[1] & 0xF8) | (v & 7); }
  void setDt(uint8_t v)   { b[2] = (b[2] & 0xFC) | (v & 3); }
  void setVoip(bool on)   { b[2] = on ? (b[2] | 0x04) : (b[2] & 0xFB); }
  void setMr(uint8_t v)   { b[2] = (b[2] & 0xC7) | ((v & 3) << 3); }
  void setDev(bool on)    { b[2] = on ? (b[2] | 0x40) : (b[2] & 0xBF); }
  void setDgid(uint8_t v) { b[3] = (b[3] & 0x80) | (v & 0x7F); }
};

// ---- Building blocks (exposed for the tests) ----
uint32_t ysfGolay24Encode(uint16_t data12);
bool     ysfGolay24Decode(uint32_t code24, uint16_t &data12);    // corrects up to 3 bit errors
void     ysfCrcAdd(uint8_t *buf, int len);                        // CRC-CCITT in the last 2 bytes
bool     ysfCrcCheck(const uint8_t *buf, int len);

// ---- Frame fields. `frame` is always the full 120-byte frame (starting with the sync) ----
void ysfAddSync(uint8_t *frame);
bool ysfFichDecode(const uint8_t *frame, YsfFich &fich);         // false = CRC / Golay failed
void ysfFichEncode(const YsfFich &fich, uint8_t *frame);
// Header, terminator, V/D mode 1 and FR data channel: half 0 = CSD1 (destination + source),
// half 1 = CSD2 (downlink + uplink). 20 bytes, de-whitened.
bool ysfCsdDecode(const uint8_t *frame, int half, uint8_t out20[20]);
void ysfCsdEncode(uint8_t *frame, int half, const uint8_t in20[20]);
// V/D mode 2 data channel: 10 bytes (one callsign field), de-whitened
bool ysfVd2Decode(const uint8_t *frame, uint8_t out10[10]);
void ysfVd2Encode(uint8_t *frame, const uint8_t in10[10]);
// Voice FR mode, first frame after the header (FN 0 FT 1): 20 bytes in the first 45 of the payload (one
// piece, not spread between the voice parts), de-whitened (YSFPayload::processVoiceFRModeData)
bool ysfVwDchDecode(const uint8_t *frame, uint8_t out20[20]);
void ysfVwDchEncode(uint8_t *frame, const uint8_t in20[20]);

// Voice FR mode ("wide", DT = YSF_DT_VOICE_FR): the payload carries 144-bit IMBE frames (as P25, see
// p25ImbeRawDecode) of 18 bytes. Gives their offsets in the 120-byte frame and how many (2 or 5): the first
// frame after the header (FN 0, FT 1) has the data channel in front and only two, as MMDVMHost reads it.
int ysfVoiceFrSlots(const YsfFich &fich, int offsets[5]);

// ---- Callsigns ----
// "n0call" -> "N0CALL    " (upper case, padded with spaces, cut at 10)
void ysfPadCallsign(const char *in, char out10[10]);
// 10 bytes from a frame or packet -> printable C string without trailing spaces (out >= 11 bytes).
// Non-printable bytes become '?'. Returns the length.
int  ysfFieldToString(const uint8_t *in10, char *out11);
// The base callsign for a database lookup: "N0CALL/MOB" or "N0CALL-ND" -> "N0CALL". Empty when the
// field is not a callsign (all spaces, "*****", "ALL").
int  ysfBaseCallsign(const char *in, char *out, int outSize);
// The source of a call from the user's radio, from a header (FI=HC) frame: CSD1 = dest(10)+src(10)
bool ysfHeaderCallsigns(const uint8_t *frame, char src11[11], char dst11[11]);

// ---- Network packets ----
enum YsfPacketType : uint8_t { YSF_PKT_UNKNOWN, YSF_PKT_POLL, YSF_PKT_UNLINK, YSF_PKT_DATA, YSF_PKT_STATUS,
                               YSF_PKT_OPTIONS, YSF_PKT_INFO };
YsfPacketType ysfPacketType(const uint8_t *pkt, int len);
void ysfBuildPoll(uint8_t out[YSF_POLL_LEN], const char *callsign);      // callsign is padded here
void ysfBuildUnlink(uint8_t out[YSF_POLL_LEN], const char *callsign);
void ysfBuildData(uint8_t out[YSF_DATA_PACKET_LEN], const char *gateway, const char *source, const char *dest,
                  const uint8_t frame[YSF_FRAME_BYTES], uint8_t counter, bool end);
struct YsfDataPacket {
  char gateway[11], source[11], dest[11];
  uint8_t counter;      // 0-127
  bool end;             // end of transmission
  const uint8_t *frame; // points into the packet (120 bytes)
};
bool ysfParseData(const uint8_t *pkt, int len, YsfDataPacket &p);
// Network frame on its way to the modem: clean sync, FICH marked as coming over the internet
// (VoIP, message route busy, deviation flag), as MMDVMHost does. Returns false when the FICH
// could not be decoded (the frame is then sent unchanged apart from the sync).
bool ysfPrepareNetFrame(uint8_t *frame, bool lowDeviation);

// ---- Reflector list (YSF_Hosts.txt: "id;name;description;host;port;...") ----
struct YsfReflector {
  uint32_t id;          // 5-digit number (00001-99999)
  char name[17];        // "US-Example", country prefix first by convention
  char desc[15];
  char host[48];
  uint16_t port;
};
// One line of the list (without the newline). False for comments, empty or broken lines.
bool ysfParseHostLine(const char *line, YsfReflector &r);
// Country prefix of a reflector name ("US-Example" -> "US"), "" when the name has none
int  ysfCountryPrefix(const char *name, char out[4]);
