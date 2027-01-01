/*
 * ESP32 MMDVM Hotspot
 * Copyright (c) 2025-2026 PD2EMC and PD8JO
 *
 * Amateur Radio Non-Commercial License: free for licensed radio amateurs,
 * no commercial use without the written consent of the authors.
 * See LICENSE in the project root:
 * https://github.com/javastraat/esp32_mmdvm_hotspot
 */

// Host tests of the DMR text message (src/mmdvm/dmr_text.h). Build and run from the repo root:
//   c++ -std=c++17 -I. -o test_dmr_text test/test_dmr_text.cpp src/mmdvm/dmr_text.cpp src/mmdvm/dmr_encode.cpp src/mmdvm/dmr_lc.cpp && ./test_dmr_text
#include <cstdio>
#include <cstring>
#include <string>
#include "src/mmdvm/dmr_encode.h"
#include "src/mmdvm/dmr_lc.h"
#include "src/mmdvm/dmr_text.h"

static int failures = 0, checks = 0;
#define CHECK(cond) do { checks++; if (!(cond)) { failures++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

static const uint32_t SRC = 9999, DST = 2041234;

static uint32_t ones(const uint8_t *p, int n) {    // a good checksum makes the sum FFFF
  uint32_t s = 0;
  for (int i = 0; i < n; i += 2) s += p[i] << 8 | (i + 1 < n ? p[i + 1] : 0);
  while (s >> 16) s = (s & 0xFFFF) + (s >> 16);
  return s;
}

// The 12 bytes of a burst, as a receiver gets them
static void unpack(const uint8_t burst[33], uint8_t out[12]) {
  bool bits[196], m[196];
  for (int i = 0; i < 196; i++) { int b = i < 98 ? i : i + 68; bits[i] = burst[b / 8] >> (7 - b % 8) & 1; }
  dmrBptcDeinterleave(bits, m);
  dmrBptcExtractData(m, out);
}

static void message(const std::string &text) {
  const std::string want = text.substr(0, DMR_TEXT_MAX);
  DmrTextUnit u[DMR_TEXT_UNITS];
  int n = dmrBuildText(text.c_str(), SRC, DST, 7, u), at = 0;
  CHECK(n > DMR_TEXT_PREAMBLES + 1 && n <= DMR_TEXT_UNITS);
  std::string pkt;
  int blocks = 0, pad = 0;
  for (int i = 0; i < n; i++) {
    uint8_t burst[33], b[12];
    dmrBuildDataBurst(u[i].dataType, 1, u[i].data, burst);
    unpack(burst, b);
    CHECK(!memcmp(b, u[i].data, 12));
    if (i <= DMR_TEXT_PREAMBLES) {
      DmrDataInfo d;
      CHECK(dmrDecodeDataInfo(burst, u[i].dataType, d) && d.src == SRC && d.dst == DST && !d.group);
      if (i < DMR_TEXT_PREAMBLES) CHECK(u[i].dataType == DMR_DT_CSBK && d.kind == DMR_CSBKO_PREAMBLE && d.dataPreamble && d.blocks == n - 1 - i);
      else { CHECK(u[i].dataType == DMR_DT_DATA_HEADER && d.kind == 2 && b[1] >> 4 == 4); blocks = d.blocks; pad = (b[0] & 0x10) | (b[1] & 0x0F); at = i + 1; }
    } else {
      CHECK(u[i].dataType == DMR_DT_RATE_12);
      pkt.append((const char *)b, 12);
    }
  }
  CHECK(n - at == blocks && (int)pkt.size() == blocks * 12);
  const uint8_t *p = (const uint8_t *)pkt.data();
  int end = (int)pkt.size() - 4, len = end - pad;
  CHECK(dmrCrc32(p, end) == (uint32_t)(p[end] | p[end + 1] << 8 | p[end + 2] << 16 | (uint32_t)p[end + 3] << 24));
  CHECK((p[2] << 8 | p[3]) == len && (p[24] << 8 | p[25]) == len - 20 && len == 28 + 2 * (int)want.size() && p[9] == 17);
  CHECK(ones(p, 20) == 0xFFFF);
  std::string udp((const char *)p + 12, 8);
  udp += std::string("\0\x11", 2) + std::string((const char *)p + 24, 2) + std::string((const char *)p + 20, len - 20);
  CHECK(ones((const uint8_t *)udp.data(), (int)udp.size()) == 0xFFFF);
  CHECK((p[22] << 8 | p[23]) == 5016);
  std::string got;
  for (int i = 28; i < len; i += 2) { CHECK(p[i] == 0); got += (char)p[i + 1]; }
  CHECK(got == want);
}

int main() {
  DmrTextUnit u[DMR_TEXT_UNITS];
  CHECK(dmrBuildText("", SRC, DST, 1, u) == 0);
  std::string s;
  for (int i = 1; i <= 80; i++) { s += (char)('A' + i % 26); message(s); }   // every length, also too long
  message("Sunday net at 20:00 on TG 204, in 10 minutes");
  CHECK(DMR_TEXT_UNITS < 64);                    // fits in the send queue of mmdvm_dmr.cpp
  printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
