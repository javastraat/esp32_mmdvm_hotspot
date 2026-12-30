/*
 * ESP32 MMDVM Hotspot
 * Copyright (c) 2025-2026 PD2EMC and PD8JO
 *
 * Amateur Radio Non-Commercial License: free for licensed radio amateurs,
 * no commercial use without the written consent of the authors.
 * See LICENSE in the project root:
 * https://github.com/javastraat/esp32_mmdvm_hotspot
 */

// Host tests of src/mmdvm/pocsag_codec.h, with a decoder written from ITU-R M.584-2 (not from the encoder)
#include <cstdio>
#include <string>
#include "src/mmdvm/pocsag_codec.h"

static int failures = 0, checks = 0;
#define CHECK(cond) do { checks++; if (!(cond)) { failures++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

// BCH(31,21): the 31-bit codeword divides by g(x); the 32 bits have even parity
static bool wordOk(uint32_t w) {
  uint32_t r = w >> 1;
  for (int i = 30; i >= 10; i--) if (r >> i & 1) r ^= 0x769u << (i - 10);
  int ones = 0;
  for (int i = 0; i < 32; i++) ones += w >> i & 1;
  return r == 0 && ones % 2 == 0;
}

struct Page { bool ok = true, ended = false; uint32_t ric = 0; int func = -1; std::string text; };

static Page decode(const std::vector<uint32_t> &w, bool numeric) {
  Page p;
  std::vector<int> bits;
  bool in = false;
  if (w.empty() || w.size() % 17) { p.ok = false; return p; }
  for (size_t i = 0; i < w.size(); i++) {
    if (i % 17 == 0) { if (w[i] != 0x7CD215D8u) p.ok = false; continue; }
    if (!wordOk(w[i])) p.ok = false;
    if (w[i] == 0x7A89C197u) { if (in) p.ended = true; in = false; continue; }
    if (!(w[i] >> 31)) {
      if (p.func >= 0) p.ok = false;               // one address only
      p.ric = (w[i] >> 13 & 0x3FFFF) << 3 | (i % 17 - 1) / 2;
      p.func = w[i] >> 11 & 3;
      in = true;
    } else {
      if (!in) p.ok = false;                       // text without an address before it
      for (int b = 30; b >= 11; b--) bits.push_back(w[i] >> b & 1);
    }
  }
  int n = numeric ? 4 : 7;
  for (size_t i = 0; i + n <= bits.size(); i += n) {
    int v = 0;
    for (int b = 0; b < n; b++) v |= bits[i + b] << b;
    if (numeric) p.text += "0123456789*U -)("[v];
    else if (v) p.text += (char)v;
  }
  return p;
}

int main() {
  CHECK(wordOk(POCSAG_IDLE_WORD) && wordOk(POCSAG_SYNC_WORD));   // the standard's own words pass the checker
  std::string full;
  for (int i = 0; i < 80; i++) full += (char)('!' + i % 90);
  for (uint32_t ric : {8u, 1u, 2097151u, 1234560u, 1234561u, 1234562u, 1234563u, 1234564u, 1234565u, 1234566u, 1234567u})
    for (size_t len = 0; len <= 80; len++) {
      std::string m = full.substr(0, len);
      Page p = decode(pocsagBuildBatches(ric, 3, packASCII(m.c_str())), false);
      CHECK(p.ok && p.ended && p.ric == ric && p.func == 3 && p.text == m);
    }
  for (const char *m : {"123", "12345", "0", "11 98-7", "(11) 9", "1234567890123456789012345678901234567890"})
    for (uint32_t ric : {2097151u, 1234560u}) {
      Page p = decode(pocsagBuildBatches(ric, 0, packNumeric(m)), true);
      while (!p.text.empty() && p.text.back() == ' ') p.text.pop_back();
      CHECK(p.ok && p.ended && p.ric == ric && p.func == 0 && p.text == m);
    }
  CHECK(decode(pocsagBuildBatches(POCSAG_RIC_MAX, 3, packASCII("x")), false).ric == POCSAG_RIC_MAX);
  CHECK(pocsagBuildBatches(1234567, 3, packASCII(full.c_str())).size() == 3 * 17);
  CHECK(pocsagBuildBatches(8, 3, packASCII("short")).size() == 17);
  printf("test_pocsag: %d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
