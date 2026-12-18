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
 * html_out.h - written by Fernando (fernandofatech) for this project (d6edd21), all credit to him.
 *
 * HtmlOut: builds a web page and, while sendPage() is running, sends it to the browser in 4 KB
 * pieces instead of holding the whole page in memory. Pages used to be one String of 40-60 KB,
 * which needs one free block that big: on a board without PSRAM, or with a fragmented heap,
 * the String stopped growing and the browser got a cut, blank page.
 *
 * Every HtmlOut writes to one shared buffer while streaming, so the page, the menu and the
 * helpers keep their order. Outside sendPage() it is a plain String builder, as before.
 */
#pragma once
#include <Arduino.h>

namespace htmlstream {
extern bool active;
extern String buf;
void flush();
}

class HtmlOut {
 public:
  HtmlOut() {}
  HtmlOut(const char *s) { add(s, strlen(s)); }
  HtmlOut(const String &s) { add(s.c_str(), s.length()); }
  void reserve(size_t n) { if (!htmlstream::active) own.reserve(n); }
  HtmlOut &operator+=(const String &s) { add(s.c_str(), s.length()); return *this; }
  HtmlOut &operator+=(const char *s) { add(s, strlen(s)); return *this; }
  HtmlOut &operator+=(char c) { add(&c, 1); return *this; }
  template <typename T> HtmlOut &operator+=(T v) { String s(v); add(s.c_str(), s.length()); return *this; }
  operator String() const { return htmlstream::active ? String() : own; }

 private:
  String own;
  void add(const char *p, size_t n) {
    if (htmlstream::active) {
      htmlstream::buf.concat(p, n);
      if (htmlstream::buf.length() >= 4096) htmlstream::flush();
    } else {
      own.concat(p, n);
    }
  }
};

// Sends the page made by fn() in pieces (chunked transfer). The content type defaults to HTML.
void sendPage(String (*fn)(), const char *type = "text/html");
