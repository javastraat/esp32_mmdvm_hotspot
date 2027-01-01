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
 * system_license.h - License page (/license)
 *
 * LICENSE_TEXT below must match the LICENSE file in the project root.
 * When LICENSE changes, update it here as well.
 */

#ifndef WEB_SYSTEM_LICENSE_H
#define WEB_SYSTEM_LICENSE_H

#include <Arduino.h>
#include "src/web/include/html_out.h"
#include "src/web/include/styles.h"
#include "src/web/include/navigation.h"
#include "src/web/include/utils.h"
#include "src/system/system_origin.h"

static const char LICENSE_TEXT[] PROGMEM = R"LIC(ESP32 MMDVM Hotspot — Amateur Radio Non-Commercial License

Copyright (c) 2025-2026 PD2EMC and PD8JO. All rights reserved, except as
granted below.

This license covers the ESP32 MMDVM Hotspot software: source code,
compiled firmware, web interface, documentation and images in this
repository ("the Software"), except the third-party components listed in
THIRD_PARTY_NOTICES.md, which remain under their own licenses.


1. FREE USE FOR LICENSED RADIO AMATEURS

   Any licensed radio amateur may, free of charge, for non-commercial
   amateur radio purposes:

   a. use the Software on their own equipment;
   b. study and modify the Software;
   c. share the Software, original or modified, with others, free of
      charge.


2. CONDITIONS

   a. Attribution: keep this copyright notice and this license with every
      copy, and credit the original authors, PD2EMC and PD8JO. Do not
      remove the authors' names or credits from the source code, the web
      interface or the boot screen.
   b. Share alike: modified versions may only be shared under this same
      license, and their source code must be made available to the people
      who receive them.
   c. No passing off: do not present the Software, or a modified version,
      as your own work or as an official version from the authors.


3. NO COMMERCIAL USE WITHOUT WRITTEN CONSENT

   Any commercial use requires the prior written consent of both authors,
   PD2EMC and PD8JO. Without that consent, no one — including any
   manufacturer, seller, reseller or distributor, in any country, and on
   any marketplace or web shop — may:

   a. sell, rent, license or otherwise charge for the Software or any
      modified version of it;
   b. sell or offer hardware (hotspots, boards, kits or other devices)
      that comes with the Software, or a modified version, installed,
      bundled, or provided for download;
   c. charge for installing, configuring or supporting the Software;
   d. use the Software, its name, its descriptions or its documentation
      to promote or advertise a commercial product.

   For commercial licensing, contact the authors through
   https://github.com/javastraat/esp32_mmdvm_hotspot

   Not covered by the authors' consent: the web player's DMR voice
   decoder (dmr-vocoder by Junqiang Shi, VA3BPF, inside
   tools/voice-wasm/dist/voice.js) is used with his written permission
   for amateur radio only. Any commercial use of it, including hardware
   sold with the Software on it, needs a separate written permission from
   VA3BPF (see THIRD_PARTY_NOTICES.md). Radio amateurs who install the
   Software themselves are covered by his permission.


4. RADIO OPERATION

   The Software controls radio transmitters. Operating it requires a valid
   amateur radio license. You are responsible for complying with your
   license conditions and local radio regulations, including proper
   station identification.


5. TERMINATION

   Anyone who breaks the terms of this license loses all rights granted by
   it, automatically and without notice. Those rights only return with
   the written consent of the authors.


6. NO WARRANTY

   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS
   OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
   MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
   IN NO EVENT SHALL THE AUTHORS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
   LIABILITY ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR
   ITS USE.)LIC";

String getSystemLicensePageHTML()
{
  HtmlOut html;
  html.reserve(12000);
  html = "<!DOCTYPE html><html lang='en'><head>";
  html += "<meta charset='UTF-8'>";
  html += "<meta name='viewport' content='width=device-width, initial-scale=1.0'>";
  html += "<title>License</title>";
  html += getSharedStyles();
  html += "</head><body>";
  html += getNavigation("system-license");

  html += "<div class='container'>";
  html += "<h1>License</h1>";
  html += "<p>" ORIGIN_PROJECT " &mdash; " ORIGIN_COPYRIGHT "</p>";

  html += "<div class='card'>";
  html += "<h3>" ORIGIN_LICENSE "</h3>";
  html += "<ul>";
  html += "<li><strong>Free for every licensed radio amateur</strong> to use, study, modify and share, non-commercially.</li>";
  html += "<li><strong>Keep the credits:</strong> " ORIGIN_AUTHORS " must stay credited; modified versions are shared under the same license, with source.</li>";
  html += "<li><strong>No commercial use without the written consent of the authors</strong> &mdash; including selling the software, or hotspots and other hardware with it installed, by any manufacturer, seller or distributor, in any country or marketplace.</li>";
  html += "</ul>";
  html += "<p>Project and full source: <a href='" ORIGIN_URL "' target='_blank'>" ORIGIN_URL "</a></p>";
  html += "</div>";

  html += "<div class='card'>";
  html += "<h3>Full license text</h3>";
  html += "<pre style='white-space:pre-wrap;font-size:0.85em;'>";
  html += FPSTR(LICENSE_TEXT);
  html += "</pre>";
  html += "</div>";

  html += "<div class='card'>";
  html += "<h3>Third-party components</h3>";
  html += "<p>These parts are not covered by the license above and keep their own licenses:</p>";
  html += "<ul>";
  html += "<li><strong>Adafruit BusIO, GFX, SH110X, SSD1306</strong> (Adafruit) &mdash; BSD, BusIO MIT: OLED display</li>";
  html += "<li><strong>Arduino core for ESP32 / ESP-IDF</strong> (Espressif) &mdash; LGPL-2.1 / Apache-2.0: the base of the firmware</li>";
  html += "<li><strong>ArduinoJson</strong> (Beno&icirc;t Blanchon) &mdash; MIT: JSON</li>";
  html += "<li><strong>Codec 2</strong> (David Rowe and contributors, Perens LLC) &mdash; LGPL-2.1: M17 voice in the web player. Source: <a href='https://github.com/drowe67/codec2' target='_blank'>github.com/drowe67/codec2</a></li>";
  html += "<li><strong>dmr-vocoder</strong> (Junqiang Shi, VA3BPF / BG8AM, made for <a href='https://github.com/va3bpf/OpenDMR' target='_blank'>OpenDMR</a>) &mdash; BSD with a non-commercial clause, decoder ported from mbelib (ISC): DMR, YSF DN and NXDN voice in the web player. Used with his written permission for amateur radio (<a href='https://github.com/va3bpf/OpenDMR/issues/572' target='_blank'>OpenDMR issue #572</a>) &mdash; thank you, Junqiang! Commercial use of this part, also hardware sold with this firmware on it, needs his separate written permission; no patent rights are granted (AMBE+2 is DVSI technology). Source: <a href='https://github.com/va3bpf/dmr-vocoder' target='_blank'>github.com/va3bpf/dmr-vocoder</a></li>";
  html += "<li><strong>Emscripten</strong> &mdash; MIT / NCSA (musl libc &mdash; MIT, dlmalloc &mdash; public domain, LLVM compiler-rt &mdash; Apache-2.0): builds the voice decoders, which run in the browser</li>";
#if BOARD_HAS_TFT
  html += "<li><strong>flag-icons</strong> (Panayiotis Lipiridis) &mdash; MIT: flags on the screen</li>";
#endif
  html += "<li><strong>FreeRTOS</strong> &mdash; MIT: the tasks of the firmware</li>";
#if BOARD_HAS_TFT
  html += "<li><strong>GFX Library for Arduino</strong> (moononournation) &mdash; BSD: TFT display</li>";
  html += "<li><strong>Helvetica</strong> (Copyright 1984-1989, 1994 Adobe Systems Incorporated; 1988, 1994 Digital Equipment Corporation), <strong>Logisoso</strong> (Mathieu Gabiot) &mdash; OFL and <strong>Open Iconic</strong> (Waybury) &mdash; MIT: letters and icons on the screen, from <strong>U8g2</strong> (olikraus) &mdash; BSD-2-Clause</li>";
#endif
  html += "<li><strong>Kiss FFT</strong> (Mark Borgerding) &mdash; BSD-3-Clause: part of Codec 2</li>";
#if BOARD_HAS_TFT
  html += "<li><strong>LilyGO T-Display-S3 examples</strong> (LilyGO) &mdash; MIT: pins and start-up of the display</li>";
#endif
  html += "<li><strong>mbedTLS</strong> &mdash; Apache-2.0: encryption</li>";
  html += "<li><strong>mbelib</strong> (mbelib Author) &mdash; ISC: parts of the voice decoders</li>";
  html += "<li><strong>miniz</strong> &mdash; MIT: ZIP files</li>";
  html += "<li><strong>MMDVM_HS modem firmware</strong> (Jonathan Naylor, G4KLX, Andy Uribe, CA6JAU, and contributors, among them W0CHP, MW0MWZ and DO2BBC) &mdash; GPL-2.0-or-later: for the modem chip. Source: <a href='https://github.com/juribeparada/MMDVM_HS' target='_blank'>github.com/juribeparada/MMDVM_HS</a>, <a href='https://github.com/g4klx/MMDVM' target='_blank'>github.com/g4klx/MMDVM</a>. All names, our changes and how to build it: <a href='" ORIGIN_URL "/tree/main/firmware/mmdvm/source' target='_blank'>firmware/mmdvm/source</a></li>";
#if BOARD_HAS_TFT
  html += "<li><strong>Natural Earth</strong> &mdash; public domain: world map on the screen</li>";
#endif
  html += "<li><strong>Poly1305-donna</strong> (Andrew Moon) &mdash; MIT / public domain: encryption for WireGuard</li>";
  html += "<li><strong>PubSubClient</strong> (Nick O'Leary) &mdash; MIT: MQTT</li>";
  html += "<li><strong>RadioFoundry</strong> (The RadioFoundry Authors, maintainers N4NQV and KM4BA) &mdash; MIT: P25, YSF wide mode and D-Star voice in the web player. Source: <a href='https://github.com/radiofoundry/radiofoundry' target='_blank'>github.com/radiofoundry/radiofoundry</a></li>";
  html += "<li><strong>SQLite</strong> &mdash; public domain, and <strong>Sqlite3Esp32</strong> (siara-cc) &mdash; Apache-2.0: DMR user database</li>";
  html += "<li><strong>UniversalMesh</strong> (Joerg Stephan, PD8JO) &mdash; Apache-2.0: ESP-NOW mesh. Source: <a href='https://github.com/johestephan/UniversalMesh' target='_blank'>github.com/johestephan/UniversalMesh</a></li>";
  html += "<li><strong>WireGuard for ESP32</strong> (Kenta Ida, Daniel Hope) &mdash; BSD-3-Clause: VPN. Source: <a href='https://github.com/ciniml/WireGuard-ESP32-Arduino' target='_blank'>github.com/ciniml/WireGuard-ESP32-Arduino</a></li>";
  html += "<li><strong>X25519</strong> (Cryptography Research, Inc.) &mdash; MIT: encryption for WireGuard</li>";
  html += "</ul>";
  html += "<p>Until 4 December 2026 this firmware also had code from <a href='https://github.com/g4klx/MMDVMHost' target='_blank'>MMDVMHost</a> "
          "(Jonathan Naylor, G4KLX, and Ian Wraith; GPL-2.0-or-later). It is no longer in this version. The voice modes follow how his programs work: "
          "thank you, Jonathan!</p>";
  html += "<p>Web pages also use: the idea of the M17 Project's <strong>M17Web</strong> listener (raw voice decoded in the browser) &mdash; no code from them.</p>";
  html += "<p>Data of the Band Conditions: <a href='https://www.hamqsl.com/solar.html' target='_blank'>HAMQSL.com</a> by Paul Herrman, N0NBH, and the "
          "<a href='https://www.swpc.noaa.gov/' target='_blank'>NOAA Space Weather Prediction Center</a> (public domain).</p>";
  html += "<p>Details: THIRD_PARTY_NOTICES.md in the <a href='" ORIGIN_URL "' target='_blank'>project repository</a>.</p>";
  html += "</div>";

  html += "</div>";
  html += getFooter();
  html += "</body></html>";
  return html;
}

#endif // WEB_SYSTEM_LICENSE_H
