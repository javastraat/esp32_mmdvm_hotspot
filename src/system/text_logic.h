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
 * text_logic.h - Names and places: JSON codes to letters, and letters a screen font does not have
 *                (no Arduino needed), tested on the host (test/)
 *
 * jsonUnescape(): "Krak\u00f3w" -> "Kraków" (UTF-8), for JSON that is read by hand.
 * textFold():     for the screens. The smooth TFT fonts know Latin-1 (é, ü, ø), the built-in font only ASCII;
 *                 every other letter becomes the plain one (Ş -> S, ł -> l) instead of being left out.
 */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// The code as UTF-8, returns the number of bytes (1-4)
inline size_t utf8Put(uint32_t c, char *out) {
  if (c < 0x80) { out[0] = (char)c; return 1; }
  if (c < 0x800) { out[0] = (char)(0xC0 | c >> 6); out[1] = (char)(0x80 | (c & 0x3F)); return 2; }
  if (c < 0x10000) {
    out[0] = (char)(0xE0 | c >> 12); out[1] = (char)(0x80 | (c >> 6 & 0x3F)); out[2] = (char)(0x80 | (c & 0x3F));
    return 3;
  }
  out[0] = (char)(0xF0 | c >> 18); out[1] = (char)(0x80 | (c >> 12 & 0x3F));
  out[2] = (char)(0x80 | (c >> 6 & 0x3F)); out[3] = (char)(0x80 | (c & 0x3F));
  return 4;
}

// Next letter of a UTF-8 text, s moves on. 0 = end, or a broken byte that was skipped (s then still moves).
inline uint32_t utf8Next(const char *&s) {
  uint8_t b = (uint8_t)*s;
  if (!b) return 0;
  s++;
  if (b < 0x80) return b;
  int more = b >= 0xF0 && b < 0xF5 ? 3 : b >= 0xE0 && b < 0xF0 ? 2 : b >= 0xC2 && b < 0xE0 ? 1 : 0;
  if (!more) return 0;
  uint32_t c = b & (0x3F >> more);
  for (int i = 0; i < more; i++) {
    if (((uint8_t)s[i] & 0xC0) != 0x80) return 0;  // cut off: the rest is looked at again
    c = c << 6 | ((uint8_t)s[i] & 0x3F);
  }
  s += more;
  return c;
}

// The 4 hex digits after \u, -1 = not a code
inline int32_t jsonHex4(const char *s) {
  int32_t v = 0;
  for (int i = 0; i < 4; i++) {
    char c = s[i];
    int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
    if (d < 0) return -1;
    v = v << 4 | d;
  }
  return v;
}

// Decode the escapes of a JSON text in place (the result is never longer). An escaped control character or '|'
// becomes a space: '|' separates the fields of "callsign|name|city|state|country".
inline void jsonUnescape(char *s) {
  char *out = s;
  while (*s) {
    if (*s != '\\') { *out++ = *s++; continue; }
    char e = *++s;
    if (!e) break;                                 // a single backslash at the end
    s++;
    uint32_t c = (uint8_t)e;
    if (e == 'u') {
      int32_t v = jsonHex4(s);
      if (v < 0) continue;                         // not a code
      s += 4;
      c = (uint32_t)v;
      if (c >= 0xD800 && c < 0xE000) {             // half of a pair (emoji)
        int32_t lo = c < 0xDC00 && s[0] == '\\' && s[1] == 'u' ? jsonHex4(s + 2) : -1;
        if (lo < 0xDC00 || lo > 0xDFFF) continue;
        s += 6;
        c = 0x10000 + ((c - 0xD800) << 10) + ((uint32_t)lo - 0xDC00);
      }
    } else if (strchr("bfnrt", e)) c = ' ';
    if (c < 0x20 || c == 0x7F || c == '|') c = ' ';
    out += utf8Put(c, out);
  }
  *out = 0;
}

// The plain letter(s) for one code, nullptr = none known
inline const char *plainLetter(uint32_t c, char one[2]) {
  static const char LATIN1[] = "AAAAAA?CEEEEIIIIDNOOOOOxOUUUUY??aaaaaa?ceeeeiiiidnooooo/ouuuuy?y";       // U+00C0-00FF
  static const char EXT_A[] = "AaAaAaCcCcCcCcDdDdEeEeEeEeEeGgGgGgGgHhHhIiIiIiIiIi??JjKkkLlLlLlLlLlNnNnNnnNnOoOoOo??RrRrRr"
                              "SsSsSsSsTtTtTtUuUuUuUuUuUuWwYyYZzZzZzs";                                  // U+0100-017F
  static_assert(sizeof(LATIN1) == 64 + 1 && sizeof(EXT_A) == 128 + 1, "one letter per code");
  switch (c) {
    case 0xC6: return "AE";  case 0xE6: return "ae";  case 0xDE: return "Th";  case 0xFE: return "th";
    case 0xDF: return "ss";  case 0x132: return "IJ"; case 0x133: return "ij"; case 0x152: return "OE";
    case 0x153: return "oe"; case 0x1E9E: return "SS";
    case 0x1A0: return "O";  case 0x1A1: return "o";  case 0x1AF: return "U";  case 0x1B0: return "u";
    case 0x218: return "S";  case 0x219: return "s";  case 0x21A: return "T";  case 0x21B: return "t";
    case 0xA0: case 0x2009: case 0x202F: return " ";
    case 0xB4: case 0x2018: case 0x2019: case 0x2BC: return "'";
    case 0x201C: case 0x201D: return "\"";
    case 0x2010: case 0x2011: case 0x2012: case 0x2013: case 0x2014: return "-";
  }
  one[1] = 0;
  if (c >= 0xC0 && c <= 0xFF) one[0] = LATIN1[c - 0xC0];
  else if (c >= 0x100 && c <= 0x17F) one[0] = EXT_A[c - 0x100];
  else if (c >= 0x1EA0 && c <= 0x1EF9) {           // Vietnamese: capital and small letter in turn
    one[0] = c < 0x1EB8 ? 'A' : c < 0x1EC8 ? 'E' : c < 0x1ECC ? 'I' : c < 0x1EE4 ? 'O' : c < 0x1EF2 ? 'U' : 'Y';
    if (c & 1) one[0] += 'a' - 'A';
  } else return nullptr;
  return one;
}

// UTF-8 text with only the letters a font has: Latin-1 (still UTF-8), or ASCII. Loose accents are dropped, a letter
// without a plain form becomes '?'. The result is never longer than the text; cut at a whole letter when it does not fit.
inline void textFold(const char *in, char *out, size_t size, bool ascii) {
  if (!size) return;
  size_t n = 0;
  while (*in) {
    uint32_t c = utf8Next(in);
    if (!c || (c >= 0x300 && c <= 0x36F) || (c >= 0x7F && c < 0xA0)) continue;
    char buf[5], one[2];
    const char *add = buf;
    if (c < 0x80 || (!ascii && c <= 0xFF)) buf[utf8Put(c, buf)] = 0;
    else if (!(add = plainLetter(c, one))) add = "?";
    size_t len = strlen(add);
    if (n + len >= size) break;
    memcpy(out + n, add, len);
    n += len;
  }
  out[n] = 0;
}

#ifdef ARDUINO
#include <WString.h>
inline String jsonUnescaped(String s) {
  if (s.indexOf('\\') < 0) return s;
  jsonUnescape(s.begin());
  return String(s.c_str());
}

// For a screen: ascii = the built-in font, otherwise a Latin-1 font. A plain text comes back as it is.
inline String screenText(const String &s, bool ascii = false) {
  const char *p = s.c_str();
  while (*p && (uint8_t)*p < 0x80) p++;
  if (!*p) return s;
  char buf[128];
  textFold(s.c_str(), buf, sizeof(buf), ascii);
  return String(buf);
}
#endif
