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
 * C4FM > DMR cross mode page: the mode bar (make it the active mode), the DMR talkgroup, state and
 * counters, and how to set up the radio. Uses /api/mode-bar, /api/mode-select and /api/ysf2dmr-*
 * (web_handlers_ysf2dmr.cpp).
 * Ported from fernandofatech's Community Edition fork (5637ebf, C4FM > DMR), all credit to him.
 */
#ifndef WEB_MODE_YSF2DMR_H
#define WEB_MODE_YSF2DMR_H

#include <Arduino.h>
#include "src/web/include/html_out.h"
#include "src/web/include/styles.h"
#include "src/web/include/navigation.h"
#include "src/web/include/utils.h"
#include "src/web/include/mode_bar.h"
#include "src/mmdvm/mmdvm_mode.h"
#include "src/mmdvm/mmdvm_ysf2dmr.h"

extern uint32_t userDmrId;

String getModeYsf2DmrPageHTML()
{
  HtmlOut html;
  html.reserve(9000);
  html = "<!DOCTYPE html><html lang='en'><head>";
  html += "<meta charset='UTF-8'>"
          "<meta name='viewport' content='width=device-width, initial-scale=1.0'>"
          "<title>C4FM &gt; DMR</title>";
  html += getSharedStyles();
  html += "</head><body>";
  html += getNavigation("mode-ysf2dmr");

  html += "<div class='container'>"
          "<h1>C4FM &gt; DMR (cross mode)</h1>"
          "<p>A Yaesu C4FM radio talks on a DMR talkgroup, both ways, through the DMR network you already set up. "
          "Set the radio to DN (digital narrow): VW / FR voice cannot be converted without a vocoder.</p>"
          "<div id='x-msg' class='info' style='display:none;margin-bottom:15px;'></div>";
  html += getModeBarHTML("ysf2dmr", "C4FM > DMR");
  html += "<div class='admin-grid'>";

  // Card 1: status
  html += "<div class='card'>"
          "<h3>Cross mode status</h3>"
          "<div class='metric'><span class='metric-label'>Talkgroup:</span><span class='metric-value' id='x-tg'>-</span></div>"
          "<div class='metric'><span class='metric-label'>DMR network:</span><span class='metric-value' id='x-net'>-</span></div>"
          "<div class='metric'><span class='metric-label'>Now:</span><span class='metric-value' id='x-now'>-</span></div>"
          "<div class='metric'><span class='metric-label'>Calls (radio / network):</span><span class='metric-value' id='x-calls'>-</span></div>"
          "<div class='metric'><span class='metric-label'>Frames not in DN:</span><span class='metric-value' id='x-notdn'>-</span></div>"
          "<div class='metric'><span class='metric-label'>Note:</span><span class='metric-value' id='x-note'>-</span></div>"
          "</div>";

  // Card 2: talkgroup
  html += "<div class='card'>"
          "<h3>DMR talkgroup</h3>";
  html += "<div class='metric'><span class='metric-label'>Talkgroup:</span><input id='x-num' type='text' maxlength='8' inputmode='numeric' value='" +
          String(ysf2dmrTg ? String(ysf2dmrTg) : String("")) + "'></div>";
  html += "<button class='btn btn-success' type='button' onclick='xSetTg(document.getElementById(\"x-num\").value)'>Use this talkgroup</button>";
  html += "<p style='font-size:0.85em;opacity:0.8;'>One talkgroup at a time, on time slot 2, with your DMR ID " + String(userDmrId) +
          ". When the mode is active the hotspot links the talkgroup on the network at once, so you hear it before you talk.</p>"
          "</div>";

  // Card 3: how to
  html += "<div class='card'>"
          "<h3>Radio setup</h3>"
          "<p>1. Set the radio to the hotspot frequency, digital mode DN (not VW), DG-ID 00.</p>"
          "<p>2. Pick the talkgroup here and make C4FM &gt; DMR the active mode (the bar at the top).</p>"
          "<p>3. Talk: the call goes to the talkgroup with your DMR ID. Calls on the talkgroup come back to the radio "
          "with the callsign of the DMR station.</p>"
          "<p style='font-size:0.85em;opacity:0.8;'>TX level, hang time and low deviation are the ones of the YSF page. "
          "Needs a direct DMR network login (not DMR from the UniversalMesh).</p>"
          "</div>";

  html += "</div>";  // admin-grid

  html += R"XJS(
<script>
function showAlert(m){var e=document.getElementById('x-msg');e.textContent=m;e.style.display='';clearTimeout(e._t);e._t=setTimeout(function(){e.style.display='none';},6000);}
function xSetTg(tg){
  fetch('/api/ysf2dmr-tg',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:'tg='+encodeURIComponent(String(tg).trim())})
    .then(function(r){return r.text().then(function(t){if(!r.ok)throw t;return t;});})
    .then(function(t){showAlert(t);setTimeout(xStatus,800);}).catch(showAlert);
}
function xStatus(){
  fetch('/api/ysf2dmr-status').then(function(r){return r.json();}).then(function(x){
    document.getElementById('x-tg').textContent=x.tg?('TG '+x.tg):'none chosen yet';
    document.getElementById('x-net').textContent=x.network?'Connected':x.active?'Not connected':'Standby (logs in when this mode is active)';
    document.getElementById('x-now').textContent=x.rf?'radio talking (C4FM > DMR)':x.net?'DMR call to the radio (DMR > C4FM)':'idle';
    document.getElementById('x-calls').textContent=x.rf_calls+' / '+x.net_calls;
    document.getElementById('x-notdn').textContent=x.not_dn;
    document.getElementById('x-note').textContent=x.notice||'-';
  }).catch(function(){});
}
xStatus();setInterval(xStatus,3000);
</script>
)XJS";

  html += "</div>";
  html += getFooter();
  html += "</body></html>";
  return html;
}

#endif // WEB_MODE_YSF2DMR_H
