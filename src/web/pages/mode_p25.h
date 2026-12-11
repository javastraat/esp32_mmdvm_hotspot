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
 * P25 mode page: make P25 the active mode, pick a talkgroup (reflector), NAC and settings, link state
 * and last callers. The page itself is shared with NXDN (mode_tgrefl.h).
 * Ported from fernandofatech's Community Edition fork (9a98529), all credit to him.
 */
#ifndef WEB_MODE_P25_H
#define WEB_MODE_P25_H

#include "src/web/pages/mode_tgrefl.h"
#include "src/mmdvm/mmdvm_p25.h"

String getModeP25PageHTML()
{
  char nac[8];
  snprintf(nac, sizeof(nac), "%03X", p25Link.s.code & 0xFFF);
  TgReflPage p;
  p.key = "p25";
  p.mode = MMDVM_MODE_P25;
  p.title = "<title>P25 Configuration</title>";
  p.heading = "<h1>P25 Configuration</h1><p>APCO P25 phase 1 through a P25 reflector: the number of the reflector is the talkgroup. One mode is active at a time: switching needs no reboot.</p>";
  p.statusTitle = "<h3>P25 Status</h3>";
  p.makeActive = "<span>Make P25 the active mode</span>";
  p.codeRow = "<span class='metric-label'>NAC (hex):</span>";
  p.codeHelp = "<p style='font-size:0.85em;opacity:0.8;'>Network Access Code of your radio, 3 hex digits (default 293). F7E receives any NAC.</p>";
  p.settingsTitle = "<h3>P25 Settings</h3>";
  p.codeValue = nac;
  p.codeMaxLen = 3;
  p.defaultPort = 41000;
  return getTgReflPageHTML(p, p25Link);
}

#endif // WEB_MODE_P25_H
