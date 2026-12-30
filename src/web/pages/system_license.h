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
  html += "<li><strong>MMDVM / MMDVM_HS modem firmware</strong> (G4KLX, CA6JAU and contributors) &mdash; GPL-2.0-or-later. Source: ";
  html += "<a href='https://github.com/juribeparada/MMDVM_HS' target='_blank'>github.com/juribeparada/MMDVM_HS</a>, ";
  html += "<a href='https://github.com/g4klx/MMDVM' target='_blank'>github.com/g4klx/MMDVM</a></li>";
  html += "<li><strong>WireGuard for ESP32</strong> (Daniel Hope, Kenta Ida) &mdash; BSD-3-Clause</li>";
  html += "<li><strong>X25519</strong> (Cryptography Research, Inc.) &mdash; MIT; <strong>Poly1305-donna</strong> (Andrew Moon) &mdash; MIT / public domain</li>";
  html += "<li><strong>UniversalMesh</strong> (johestephan) &mdash; Apache-2.0. Source: ";
  html += "<a href='https://github.com/johestephan/UniversalMesh' target='_blank'>github.com/johestephan/UniversalMesh</a></li>";
  html += "<li><strong>Arduino core for ESP32 / ESP-IDF</strong> &mdash; LGPL-2.1 / Apache-2.0; <strong>FreeRTOS</strong> &mdash; MIT; ";
  html += "<strong>Adafruit GFX / SSD1306</strong> &mdash; BSD; <strong>ArduinoJson</strong>, <strong>PubSubClient</strong>, <strong>miniz</strong> &mdash; MIT; ";
  html += "<strong>Sqlite3Esp32</strong> &mdash; Apache-2.0; <strong>SQLite</strong> &mdash; public domain; <strong>mbedTLS</strong> &mdash; Apache-2.0</li>";
  html += "<li><strong>Codec 2</strong> (David Rowe and contributors, Perens LLC) &mdash; LGPL-2.1, with <strong>Kiss FFT</strong> "
          "(Mark Borgerding) &mdash; BSD-3-Clause: the M17 voice decoder of the web player. Source: ";
  html += "<a href='https://github.com/drowe67/codec2' target='_blank'>github.com/drowe67/codec2</a></li>";
  html += "<li><strong>RadioFoundry</strong> IMBE and 2400 bit/s MBE decoders (The RadioFoundry Authors, maintainers N4NQV and KM4BA) &mdash; MIT, "
          "with parts from <strong>mbelib</strong> (mbelib Author) &mdash; ISC: the P25, YSF wide mode and D-Star voice decoders of the web player. Source: ";
  html += "<a href='https://github.com/radiofoundry/radiofoundry' target='_blank'>github.com/radiofoundry/radiofoundry</a></li>";
  html += "<li><strong>dmr-vocoder</strong> AMBE+2 decoder (Junqiang Shi, VA3BPF / BG8AM, made for "
          "<a href='https://github.com/va3bpf/OpenDMR' target='_blank'>OpenDMR</a>) &mdash; BSD with a non-commercial clause, decoder "
          "ported from mbelib (ISC): the DMR, YSF DN and NXDN voice decoder of the web player. Used with his written permission for amateur radio "
          "(<a href='https://github.com/va3bpf/OpenDMR/issues/572' target='_blank'>OpenDMR issue #572</a>) &mdash; thank you, Junqiang! "
          "Commercial use of this part, also hardware sold with this firmware on it, needs his separate written permission; "
          "no patent rights are granted (AMBE+2 is DVSI technology). Source: "
          "<a href='https://github.com/va3bpf/dmr-vocoder' target='_blank'>github.com/va3bpf/dmr-vocoder</a>. "
          "All decoders run in the browser, built with <strong>Emscripten</strong> (MIT/NCSA; musl libc &mdash; MIT, "
          "dlmalloc &mdash; public domain, LLVM compiler-rt &mdash; Apache-2.0).</li>";
  html += "</ul>";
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
