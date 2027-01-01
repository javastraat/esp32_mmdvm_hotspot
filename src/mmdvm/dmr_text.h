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
 * dmr_text.h - A DMR text message (no Arduino), tested on the host (test/test_dmr_text.cpp)
 *
 * The standard text message of ETSI: UTF-16BE text in a UDP datagram to port 5016 (TS 102 361-3), sent as
 * unconfirmed data (TS 102 361-1): preamble CSBKs, a data header and rate 1/2 blocks that end with a CRC-32.
 * Each of them is 12 bytes, for dmrBuildDataBurst().
 */
#ifndef DMR_TEXT_H
#define DMR_TEXT_H

#include <stdint.h>

static const int DMR_TEXT_MAX = 63;              // characters; the rest is cut off (some radios show no more)
static const int DMR_TEXT_PREAMBLES = 16;        // ~1 s: wakes up a radio that saves its battery
static const int DMR_TEXT_BLOCKS = (28 + 2 * DMR_TEXT_MAX + 4 + 11) / 12;
static const int DMR_TEXT_UNITS = DMR_TEXT_PREAMBLES + 1 + DMR_TEXT_BLOCKS;

struct DmrTextUnit { uint8_t dataType, data[12]; };   // one burst

// Private text (ASCII) from src to dst; id = a number that is different for each message.
// Returns how many bursts it takes, 0 = no text.
int dmrBuildText(const char *ascii, uint32_t src, uint32_t dst, uint8_t id, DmrTextUnit out[DMR_TEXT_UNITS]);

// The CRC-32 of a data packet (TS 102 361-1 B.3.9), for an even number of bytes
uint32_t dmrCrc32(const uint8_t *data, int len);

#endif
