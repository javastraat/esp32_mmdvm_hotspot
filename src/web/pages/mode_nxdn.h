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
 * NXDN mode page: make NXDN the active mode, pick a talkgroup (reflector), RAN and settings, link state
 * and last callers. The page itself is shared with P25 (mode_tgrefl.h).
 * Ported from fernandofatech's Community Edition fork (9a98529), all credit to him.
 */
#ifndef WEB_MODE_NXDN_H
#define WEB_MODE_NXDN_H

#include "src/web/pages/mode_tgrefl.h"
#include "src/mmdvm/mmdvm_nxdn.h"

String getModeNxdnPageHTML()
{
  TgReflPage p;
  p.key = "nxdn";
  p.mode = MMDVM_MODE_NXDN;
  p.title = "<title>NXDN Configuration</title>";
  p.heading = "<h1>NXDN Configuration</h1><p>NXDN (Kenwood NXDN, Icom IDAS) through an NXDN reflector: the number of the reflector is the talkgroup. One mode is active at a time: switching needs no reboot.</p>";
  p.statusTitle = "<h3>NXDN Status</h3>";
  p.makeActive = "<span>Make NXDN the active mode</span>";
  p.codeRow = "<span class='metric-label'>RAN:</span>";
  p.codeHelp = "<p style='font-size:0.85em;opacity:0.8;'>Radio Access Number of your radio, 0 to 63 (default 1).</p>";
  p.settingsTitle = "<h3>NXDN Settings</h3>";
  p.codeValue = String(nxdnLink.s.code);
  p.codeMaxLen = 2;
  p.defaultPort = 41400;
  return getTgReflPageHTML(p, nxdnLink);
}

#endif // WEB_MODE_NXDN_H
