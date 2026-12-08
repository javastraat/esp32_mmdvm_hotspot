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
 * utils.h - Common Utilities for ESP32 RTOS MMDVM Web Interface
 */

#ifndef WEB_UTILS_H
#define WEB_UTILS_H

#include <Arduino.h>

// Escape text for an HTML attribute or element (values typed by the user: passwords, SSIDs, ...)
inline String htmlEscape(const String &in) {
  String out;
  out.reserve(in.length() + 8);
  for (size_t i = 0; i < in.length(); i++) {
    char c = in[i];
    if (c == '&') out += "&amp;";
    else if (c == '<') out += "&lt;";
    else if (c == '>') out += "&gt;";
    else if (c == '\'') out += "&#39;";
    else if (c == '"') out += "&quot;";
    else out += c;
  }
  return out;
}

// Footer HTML - uses FOOTER_LINK defines from config.h
String getFooter() {
  String footer = "<div class='footer-links'>";
  footer += "<a href='" + String(FOOTER_LINK1_URL) + "' target='_blank'>" + String(FOOTER_LINK1_TEXT) + "</a>";
  footer += " | ";
  footer += "<a href='" + String(FOOTER_LINK2_URL) + "' target='_blank'>" + String(FOOTER_LINK2_TEXT) + "</a>";
  footer += " | ";
  footer += "<a href='" + String(FOOTER_LINK3_URL) + "' target='_blank'>" + String(FOOTER_LINK3_TEXT) + "</a>";
  footer += " | ";
  footer += "<a href='" + String(FOOTER_LINK4_URL) + "' target='_blank'>" + String(FOOTER_LINK4_TEXT) + "</a>";
  footer += "</div>";
  footer += "<div class='copyright'>" + String(COPYRIGHT_TEXT) +
            " &middot; <a href='/license'>Non-commercial amateur radio license</a></div>";
  return footer;
}

#endif // WEB_UTILS_H
