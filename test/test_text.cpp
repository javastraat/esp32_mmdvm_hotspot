/*
 * ESP32 MMDVM Hotspot
 * Copyright (c) 2025-2026 PD2EMC and PD8JO
 *
 * Amateur Radio Non-Commercial License: free for licensed radio amateurs,
 * no commercial use without the written consent of the authors.
 * See LICENSE in the project root:
 * https://github.com/javastraat/esp32_mmdvm_hotspot
 */

// Host tests of the names and places (src/system/text_logic.h). Build and run from the repo root:
//   c++ -std=c++17 -I. -o test_text test/test_text.cpp && ./test_text
#include <cstdio>
#include <string>
#include "src/system/text_logic.h"

static int failures = 0, checks = 0;
#define CHECK(cond) do { checks++; if (!(cond)) { failures++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

static std::string un(std::string s) { s.push_back(0); jsonUnescape(&s[0]); return s.c_str(); }
static std::string fold(const std::string &s, bool ascii, size_t size = 200) {
  std::string b(size, 'x');
  textFold(s.c_str(), &b[0], size, ascii);
  return b.c_str();
}
static std::string tft(const std::string &s) { return fold(s, false); }
static std::string plain(const std::string &s) { return fold(s, true); }

int main() {
  // JSON codes
  CHECK(un("") == "" && un("Amsterdam") == "Amsterdam" && un("Krak\\u00f3w") == "Kraków" && un("Krak\\u00F3w") == "Kraków");
  CHECK(un("Eski\\u0307\\u015eehir") == "Eski\u0307Şehir");
  CHECK(un("N0CALL|Jos\\u00e9|S\\u00e3o Paulo||Brazil") == "N0CALL|José|São Paulo||Brazil");
  CHECK(un("a\\/b") == "a/b" && un("a\\\\b") == "a\\b" && un("a\\\"b") == "a\"b" && un("a\\nb\\tc") == "a b c");
  CHECK(un("a\\u007cb") == "a b" && un("a\\u0000b") == "a b" && un("a\\u000ab") == "a b" && un("a\\|b") == "a b");
  CHECK(un("\\ud83d\\ude00!") == "\U0001F600!" && un("\\u20ac") == "€");
  CHECK(un("\\ud83d!") == "!" && un("\\ude00!") == "!" && un("\\ud83d\\u0041") == "A" && un("\\ud83d\\ud83d\\ude00") == "\U0001F600");
  CHECK(un("a\\") == "a" && un("a\\u") == "a" && un("a\\u12") == "a12" && un("a\\u12g4") == "a12g4" && un("Kraków") == "Kraków");

  // TFT: Latin-1 stays, the rest gets the plain letter
  CHECK(tft(un("Eski\\u0307\\u015eehir")) == "EskiSehir" && tft("Eskişehir") == "Eskisehir" && tft("İzmir Iğdır") == "Izmir Igdir");
  CHECK(tft("Kraków São Paulo Köln Århus") == "Kraków São Paulo Köln Århus" && tft("Łódź") == "Lódz" && tft("Český Krumlov") == "Ceský Krumlov");
  CHECK(tft("Győr Timișoara Iași Đakovo") == "Gyor Timisoara Iasi Dakovo" && tft("IJmuiden Œuvre") == "IJmuiden OEuvre");
  CHECK(tft("O’Brien – x") == "O'Brien - x" && tft("Đà Nẵng Huế") == "Dà Nang Hue" && tft("e\u0301") == "e");
  CHECK(tft("Афины") == "?????" && tft("\U0001F600") == "?" && tft("a\u0085b") == "ab");

  // Built-in font: ASCII only
  CHECK(plain("Kraków São Paulo Köln Århus") == "Krakow Sao Paulo Koln Arhus" && plain("Łódź") == "Lodz" && plain("Straße Ærø Þór") == "Strasse AEro Thor");
  CHECK(plain("ÀÿÑñÐ×÷Ø") == "AyNnDx/O" && plain("1° a\u00a0b") == "1? a b" && plain("Plain 123") == "Plain 123");

  // Broken UTF-8 (a text cut inside a letter), and a small buffer
  CHECK(tft("ab\xC5") == "ab" && tft("a\xFF" "b\x80" "c") == "abc" && tft("a\xE2\x80" "b") == "ab" && tft("\xF0\x9F") == "" && tft("\xC0\x80" "a") == "a");
  CHECK(fold("Köln", false, 3) == "K" && fold("Köln", false, 4) == "Kö" && fold("ßß", true, 4) == "ss" && fold("abc", true, 1) == "");

  // Every letter: the right kind of result, never longer than it was
  for (uint32_t c = 1; c < 0x11000; c++) {
    if (c >= 0xD800 && c < 0xE000) continue;
    char b[5];
    b[utf8Put(c, b)] = 0;
    const char *p = b;
    CHECK(utf8Next(p) == c && !*p);
    for (bool ascii : {false, true}) {
      std::string r = fold(b, ascii);
      bool ok = r.size() <= strlen(b);
      for (const char *q = r.c_str(); *q;) { uint32_t x = utf8Next(q); ok = ok && x && x < (ascii ? 0x80u : 0x100u); }
      if (c >= 0x100 && c < 0x180) ok = ok && r != "?";
      CHECK(ok);
    }
  }

  printf("%d checks, %d failures\n", checks, failures);
  return failures != 0;
}
