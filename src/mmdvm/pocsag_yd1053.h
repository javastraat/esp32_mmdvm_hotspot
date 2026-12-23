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
 * Chinese pager text encoding for POCSAG (YD/T 1053-2000).
 *
 * By Fernando Francisco Azevedo (fernandofatech), from his Community Edition fork
 * (github.com/fernandofatech/esp32-mmdvm-hotspot-ce, PR #61, asked for by BD4TWO), taken over
 * unchanged with credit. All credit to him.
 *
 * Chinese pagers start in Chinese mode and read the 7-bit alphanumeric codes in
 * pairs, each pair being one GB2312 character with the high bit of both bytes
 * removed. 0x0F (SI) switches to ASCII, 0x0E (SO) back to Chinese.
 *
 * pocsagYd1053Encode() turns a UTF-8 message into that form: every ASCII run gets
 * a 0x0F in front, every non-ASCII run a 0x0E followed by the GB2312 pairs.
 * Characters GB2312 does not have become '?' (the full-width one inside a Chinese
 * run, so the pager does not have to shift for it). A message that already starts
 * with 0x0E or 0x0F is taken as pre-encoded and passed through unchanged.
 *
 * Header only and free of Arduino types, so the host tests (test/) build it too.
 */

#ifndef POCSAG_YD1053_H
#define POCSAG_YD1053_H

#include <stddef.h>
#include <stdint.h>
#include "gb2312_table.h"

#define YD1053_SI 0x0F   // shift in: ASCII follows
#define YD1053_SO 0x0E   // shift out: GB2312 pairs follow

// GB2312 code (high bits set) for a Unicode BMP code point, 0 if GB2312 lacks it.
static inline uint16_t gb2312Lookup(uint32_t cp)
{
  if (cp < 0x80U || cp > 0xFFFFU) return 0;
  size_t lo = 0, hi = GB2312_TABLE_SIZE;
  while (lo < hi) {
    size_t mid = (lo + hi) / 2;
    uint16_t u = GB2312_TABLE[mid][0];
    if (u == cp) return GB2312_TABLE[mid][1];
    if (u < cp) lo = mid + 1; else hi = mid;
  }
  return 0;
}

// Decode one UTF-8 sequence at s (n bytes left). Returns the bytes consumed (>= 1);
// *cp is 0xFFFFFFFF for malformed input (a cut sequence counts as one bad character).
static inline size_t yd1053DecodeUtf8(const uint8_t *s, size_t n, uint32_t *cp)
{
  uint8_t b = s[0];
  size_t len;
  uint32_t v;
  if (b < 0x80U)                  { *cp = b; return 1; }
  else if (b >= 0xC2U && b <= 0xDFU) { len = 2; v = b & 0x1FU; }
  else if (b >= 0xE0U && b <= 0xEFU) { len = 3; v = b & 0x0FU; }
  else if (b >= 0xF0U && b <= 0xF4U) { len = 4; v = b & 0x07U; }
  else {
    // stray continuation or invalid lead: swallow it with the continuations after it
    size_t k = 1;
    while (k < n && k < 4 && (s[k] & 0xC0U) == 0x80U) k++;
    *cp = 0xFFFFFFFFU;
    return k;
  }
  size_t k = 1;
  for (; k < len; k++) {
    if (k >= n || (s[k] & 0xC0U) != 0x80U) { *cp = 0xFFFFFFFFU; return k; }
    v = (v << 6) | (s[k] & 0x3FU);
  }
  *cp = v;
  return len;
}

// Encode the NUL-terminated UTF-8 string `in` into `out` (outCap bytes including the
// terminating NUL). Never splits a character or a GB2312 pair. Returns the length.
static inline size_t pocsagYd1053Encode(const char *in, char *out, size_t outCap)
{
  if (out == NULL || outCap == 0) return 0;
  size_t o = 0;
  const size_t cap = outCap - 1;
  const uint8_t *s = (const uint8_t *)in;
  size_t n = 0;
  while (s[n]) n++;

  if (n > 0 && (s[0] == YD1053_SI || s[0] == YD1053_SO)) {   // already encoded by the sender
    size_t m = n < cap ? n : cap;
    for (size_t i = 0; i < m; i++) out[i] = (char)s[i];
    out[m] = '\0';
    return m;
  }

  enum { NONE, ASCII, HAN } mode = NONE;
  size_t i = 0;
  while (i < n) {
    uint32_t cp;
    size_t used = yd1053DecodeUtf8(s + i, n - i, &cp);
    uint16_t gb = (cp == 0xFFFFFFFFU) ? 0 : gb2312Lookup(cp);
    if (cp < 0x80U) {
      size_t need = (mode == ASCII) ? 1 : 2;
      if (o + need > cap) break;
      if (mode != ASCII) { out[o++] = (char)YD1053_SI; mode = ASCII; }
      out[o++] = (char)cp;
    } else if (gb != 0 || mode == HAN) {
      if (gb == 0) gb = 0xA3BFU;                     // full-width '?' inside a Chinese run
      size_t need = (mode == HAN) ? 2 : 3;
      if (o + need > cap) break;
      if (mode != HAN) { out[o++] = (char)YD1053_SO; mode = HAN; }
      out[o++] = (char)((gb >> 8) & 0x7FU);
      out[o++] = (char)(gb & 0x7FU);
    } else {                                         // not in GB2312, outside a Chinese run
      size_t need = (mode == ASCII) ? 1 : 2;
      if (o + need > cap) break;
      if (mode != ASCII) { out[o++] = (char)YD1053_SI; mode = ASCII; }
      out[o++] = '?';
    }
    i += used;
  }
  out[o] = '\0';
  return o;
}

#endif // POCSAG_YD1053_H
