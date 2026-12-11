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
 * fcs_codec.h - FCS reflector packets (the other System Fusion network, next to YSF)
 * Ported from fernandofatech's Community Edition fork (9a98529), all credit to him.
 *
 * Pure C++ (no Arduino), tested on the host (test/test_ysf.cpp). Follows G4KLX YSFClients,
 * YSFGateway/FCSNetwork.cpp (UDP port 62500, FCS_PORT in YSFDefines.h):
 *
 *   A room is "FCSsssrr": server sss (3 digits) and room rr (2 digits), e.g. FCS00290 = server FCS002,
 *   room 90 (printed "FCS002-90"). Server sss answers at fcssss.xreflector.net (writeLink()).
 *   Here a room is kept as one number: sss * 100 + rr (FCS00290 = 290).
 *
 *   "PING" + callsign(6) + room(8) + 7 x 0x00          = 25 bytes, every 800 ms while linking and linked
 *   info: "%9u%9u%-6.6s%-12.12s%7u" rx Hz, tx Hz, locator, "MMDVM", id, then spaces = 100 bytes, sent
 *         when the reflector answers
 *   "CLOSE" + 6 spaces                                  = 11 bytes, unlink (sent 3 times)
 *   data: frame(120) + counter/end(1) + room(8) + ' '   = 130 bytes both ways (YSF uses 155 byte YSFD)
 *   answers from the reflector: 10 bytes = link accepted, 7 bytes = keep-alive; both mean "linked"
 *
 * The data packet carries no callsigns: the source of a call comes from the frame itself (header
 * CSD1, or the V/D data channel on late entry).
 */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include "src/mmdvm/ysf_codec.h"

static const uint16_t FCS_PORT = 62500;
static const int FCS_PING_LEN = 25;
static const int FCS_INFO_LEN = 100;
static const int FCS_UNLINK_LEN = 11;
static const int FCS_DATA_LEN = 130;
static const int FCS_PING_MS = 800;
static const uint32_t FCS_ROOM_MIN = 100;           // FCS00100
static const uint32_t FCS_ROOM_MAX = 99999;         // FCS99999

// Servers known when this firmware was built (pistar.uk FCS_Hosts.txt, December 2026). Used when the
// room list cannot be downloaded: any room of these can still be typed and linked.
extern const uint16_t FCS_KNOWN_SERVERS[];
extern const int FCS_KNOWN_SERVER_COUNT;

// ---- Room numbers ----
// Accepts "FCS00290", "FCS002-90", "002-90", "00290" and "290" (3 digits = server 00s, as YSFGateway's
// LinkFCS command). Case and spaces around do not matter. False for anything else or server 000.
bool fcsParseRoom(const char *text, uint32_t &room);
void fcsRoomId(uint32_t room, char out9[9]);         // 290 -> "FCS00290"
void fcsRoomName(uint32_t room, char out10[10]);     // 290 -> "FCS002-90"
void fcsServerName(uint16_t server, char out7[7]);   // 2 -> "FCS002"
void fcsServerHost(uint16_t server, char *out, int size);   // 2 -> "fcs002.xreflector.net"
inline uint16_t fcsServerOf(uint32_t room) { return (uint16_t)(room / 100); }

// ---- Packets ----
void fcsBuildPing(uint8_t out[FCS_PING_LEN], const char *callsign, uint32_t room);
void fcsBuildInfo(uint8_t out[FCS_INFO_LEN], uint32_t rxHz, uint32_t txHz, const char *locator, uint32_t id);
void fcsBuildUnlink(uint8_t out[FCS_UNLINK_LEN]);
void fcsBuildData(uint8_t out[FCS_DATA_LEN], const uint8_t frame[YSF_FRAME_BYTES], uint8_t counter, bool end,
                  uint32_t room);

enum FcsPacketType : uint8_t { FCS_PKT_UNKNOWN, FCS_PKT_KEEPALIVE, FCS_PKT_LINKED, FCS_PKT_DATA };
FcsPacketType fcsPacketType(int len);                // by length only, as FCSNetwork::clock()
struct FcsDataPacket {
  const uint8_t *frame;  // points into the packet (120 bytes)
  uint8_t counter;       // byte 120 >> 1 (as the sender's YSFD byte 34)
  bool end;
  char room[9];          // bytes 121-128, "" when not printable
};
bool fcsParseData(const uint8_t *pkt, int len, FcsDataPacket &p);

// Source callsign of a frame (header / terminator CSD1, V/D mode 2 frame 1, V/D mode 1 or FR data
// frame 0). False when this frame does not carry it or it does not decode.
bool fcsFrameSource(const uint8_t frame[YSF_FRAME_BYTES], char src11[11]);

// Maidenhead locator (6 characters, "JJ00aa") for the info packet. False for invalid coordinates.
bool fcsLocator(double lat, double lon, char out7[7]);

// ---- Room list (pistar.uk FCS_Hosts.txt: "FCS00100;Repeater;FCS001 - Repeater;;;") ----
struct FcsRoom {
  uint32_t id;           // sss * 100 + rr
  char name[28];         // "Repeater"; unused rooms are "nn" in the file
};
bool fcsParseHostLine(const char *line, FcsRoom &r);
bool fcsRoomHasName(const char *name);               // false for "", "nn"
