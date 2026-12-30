/*
 * ESP32 MMDVM Hotspot
 * Copyright (c) 2025-2026 PD2EMC and PD8JO
 *
 * Amateur Radio Non-Commercial License: free for licensed radio amateurs,
 * no commercial use without the written consent of the authors.
 * See LICENSE in the project root:
 * https://github.com/javastraat/esp32_mmdvm_hotspot
 */

 // Host tests for the Chinese pager encoding (src/mmdvm/pocsag_yd1053.h). Build and run from the repo root:
//   c++ -std=c++17 -I. -o test_yd1053 test/test_yd1053.cpp && ./test_yd1053
// By Fernando Francisco Azevedo (fernandofatech), from his Community Edition fork (PR #61); the two
// vectors in testIssueVectors() were checked by BD4TWO on his pager.
#include <cstdio>
#include <cstring>
#include "src/mmdvm/pocsag_yd1053.h"

static int failures = 0, checks = 0;
#define CHECK(cond) do { checks++; if (!(cond)) { failures++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

static bool encodesTo(const char *in, const unsigned char *want, size_t wantLen, size_t cap = 128) {
  char out[256];
  size_t n = pocsagYd1053Encode(in, out, cap);
  bool ok = n == wantLen && memcmp(out, want, wantLen) == 0 && out[n] == '\0';
  if (!ok) {
    printf("  got  (%zu):", n);
    for (size_t i = 0; i < n; i++) printf(" %02X", (unsigned char)out[i]);
    printf("\n");
  }
  return ok;
}

static void testIssueVectors() {
  // Both checked by BD4TWO on a real pager (issue #60)
  const unsigned char hello[] = {0x0F, 'H','E','L','L','O',' ','B','D','4','T','W','O'};
  CHECK(encodesTo("HELLO BD4TWO", hello, sizeof hello));
  const unsigned char han[] = {0x0E, 0x44,0x63, 0x3A,0x43, 0x4A,0x40, 0x3D,0x67, 0x6E,0x21, 0x44,0x7E};
  CHECK(encodesTo("\xE4\xBD\xA0\xE5\xA5\xBD\xE4\xB8\x96\xE7\x95\x8C\xE7\x9D\xA2\xE5\xAE\x81", han, sizeof han)); // 你好世界睢宁
}

static void testMixed() {
  // "73 你好 BD4TWO" -> SI "73 " SO 你好 SI " BD4TWO"
  const unsigned char mixed[] = {0x0F,'7','3',' ', 0x0E,0x44,0x63,0x3A,0x43, 0x0F,' ','B','D','4','T','W','O'};
  CHECK(encodesTo("73 \xE4\xBD\xA0\xE5\xA5\xBD BD4TWO", mixed, sizeof mixed));
  // Han first, then ASCII
  const unsigned char hanFirst[] = {0x0E,0x44,0x63, 0x0F,'!'};
  CHECK(encodesTo("\xE4\xBD\xA0!", hanFirst, sizeof hanFirst));
  // GB2312 symbols outside Han: full-width comma U+FF0C = A3AC
  const unsigned char comma[] = {0x0E,0x44,0x63, 0x23,0x2C, 0x3A,0x43};
  CHECK(encodesTo("\xE4\xBD\xA0\xEF\xBC\x8C\xE5\xA5\xBD", comma, sizeof comma));
}

static void testUnmappable() {
  // Emoji (not BMP) and é... é is in GB2312 (A8A6); use U+0151 (ő) which is not
  const unsigned char alone[] = {0x0F,'a','?','b'};
  CHECK(encodesTo("a\xC5\x91" "b", alone, sizeof alone));
  const unsigned char emoji[] = {0x0F,'?'};
  CHECK(encodesTo("\xF0\x9F\x98\x80", emoji, sizeof emoji));
  // inside a Chinese run it stays there as the full-width '?' (A3BF)
  const unsigned char inHan[] = {0x0E,0x44,0x63, 0x23,0x3F, 0x3A,0x43};
  CHECK(encodesTo("\xE4\xBD\xA0\xC5\x91\xE5\xA5\xBD", inHan, sizeof inHan));
  // a UTF-8 sequence cut by the 80-byte queue limit counts as one bad character
  const unsigned char cut[] = {0x0E,0x44,0x63, 0x23,0x3F};
  CHECK(encodesTo("\xE4\xBD\xA0\xE5\xA5", cut, sizeof cut));
  const unsigned char stray[] = {0x0F,'?','x'};
  CHECK(encodesTo("\x80\x80x", stray, sizeof stray));
}

static void testPassThroughAndLimits() {
  const unsigned char pre[] = {0x0F,'H','I'};
  CHECK(encodesTo("\x0FHI", pre, sizeof pre));          // sender already encoded it
  const unsigned char empty[] = {0};
  CHECK(encodesTo("", empty, 0));
  // never splits a GB2312 pair: room for SO + one pair only (cap 4 = 3 bytes + NUL)
  const unsigned char two[] = {0x0E,0x44,0x63};
  CHECK(encodesTo("\xE4\xBD\xA0\xE5\xA5\xBD", two, sizeof two, 4));
  CHECK(encodesTo("\xE4\xBD\xA0\xE5\xA5\xBD", two, sizeof two, 5));
  // lookup sanity
  CHECK(gb2312Lookup(0x4F60) == 0xC4E3);                // 你
  CHECK(gb2312Lookup(0x41) == 0);
  CHECK(gb2312Lookup(0x1F600) == 0);
  for (size_t i = 1; i < GB2312_TABLE_SIZE; i++)        // binary search needs it sorted
    if (GB2312_TABLE[i - 1][0] >= GB2312_TABLE[i][0]) { CHECK(false); break; }
}

int main() {
  testIssueVectors();
  testMixed();
  testUnmappable();
  testPassThroughAndLimits();
  printf("%d checks, %d failed\n", checks, failures);
  return failures ? 1 : 0;
}
