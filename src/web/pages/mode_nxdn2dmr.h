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
 * NXDN > DMR cross mode page: the mode bar (make it the active mode), the DMR talkgroup, state and
 * counters, and how to set up the radio. Uses /api/mode-bar, /api/mode-select and /api/nxdn2dmr-*
 * (web_handlers_nxdn2dmr.cpp). A copy of fernandofatech's C4FM > DMR page (from his CE fork).
 */
#ifndef WEB_MODE_NXDN2DMR_H
#define WEB_MODE_NXDN2DMR_H

#include <Arduino.h>
#include "src/web/include/html_out.h"
#include "src/web/include/styles.h"
#include "src/web/include/navigation.h"
#include "src/web/include/utils.h"
#include "src/web/include/mode_bar.h"
#include "src/mmdvm/mmdvm_mode.h"
#include "src/mmdvm/mmdvm_nxdn2dmr.h"
#include "src/mmdvm/mmdvm_nxdn.h"          // RAN of the NXDN page
#include "src/system/system_tgdir.h"        // BrandMeister talkgroup list (/api/bm-talkgroups)

extern uint32_t userDmrId;

String getModeNxdn2DmrPageHTML()
{
  HtmlOut html;
  html.reserve(9000);
  html = "<!DOCTYPE html><html lang='en'><head>";
  html += "<meta charset='UTF-8'>"
          "<meta name='viewport' content='width=device-width, initial-scale=1.0'>"
          "<title>NXDN &gt; DMR</title>";
  html += getSharedStyles();
  html += "</head><body>";
  html += getNavigation("mode-nxdn2dmr");

  html += "<div class='container'>"
          "<h1>NXDN &gt; DMR (cross mode)</h1>"
          "<p>An NXDN radio talks on a DMR talkgroup, both ways, through the DMR network you already set up. "
          "NXDN and DMR carry the same AMBE+2 voice: nothing is transcoded, the hotspot only re-packs it.</p>"
          "<div id='x-msg' class='info' style='display:none;margin-bottom:15px;'></div>";
  html += getModeBarHTML("nxdn2dmr", "NXDN > DMR");
  html += "<div class='admin-grid'>";

  // Card 1: status
  html += "<div class='card'>"
          "<h3>Cross mode status</h3>"
          "<div class='metric'><span class='metric-label'>DMR talkgroup:</span><span class='metric-value' id='x-tg'>-</span></div>"
          "<div class='metric'><span class='metric-label'>Radio hears it on:</span><span class='metric-value' id='x-rtg'>-</span></div>"
          "<div class='metric'><span class='metric-label'>DMR network:</span><span class='metric-value' id='x-net'>-</span></div>"
          "<div class='metric'><span class='metric-label'>Now:</span><span class='metric-value' id='x-now'>-</span></div>"
          "<div class='metric'><span class='metric-label'>Calls (radio / network):</span><span class='metric-value' id='x-calls'>-</span></div>"
          "<div class='metric'><span class='metric-label'>Frames with another RAN:</span><span class='metric-value' id='x-ran'>-</span></div>"
          "<div class='metric'><span class='metric-label'>Note:</span><span class='metric-value' id='x-note'>-</span></div>"
          "</div>";

  // Card 2: talkgroup
  html += "<div class='card'>"
          "<h3>DMR talkgroup</h3>";
  html += "<div class='metric'><span class='metric-label'>Talkgroup:</span><input id='x-num' type='text' maxlength='8' inputmode='numeric' value='" +
          String(nxdn2dmrTg ? String(nxdn2dmrTg) : String("")) + "'></div>";
  html += "<button class='btn btn-success' type='button' onclick='xSetTg(document.getElementById(\"x-num\").value)'>Use this talkgroup</button>";
  html += "<p style='font-size:0.85em;opacity:0.8;'>One talkgroup at a time, on time slot 2, with your DMR ID " + String(userDmrId) +
          ". When the mode is active the hotspot links the talkgroup on the network at once, so you hear it before you talk.</p>"
          "<h4 style='margin-top:15px;'>BrandMeister talkgroups</h4>"
          "<div class='metric'><input id='tg-q' type='text' placeholder='Search name or number' style='width:100%' oninput='tgSearchSoon()'></div>"
          "<div class='metric'><span class='metric-label'>Region:</span><select id='tg-g' onchange='tgSearch()'><option value=''>All</option></select></div>"
          "<p id='tg-state' style='font-size:0.85em;opacity:0.8;'>Loading the talkgroup list...</p>"
          "<div id='tg-list' style='max-height:320px;overflow-y:auto;'></div>"
          "</div>";
  tgDirRequest();                                  // cache (LittleFS) or download, as on the DMR page

  // Card 3: how to
  html += "<div class='card'>"
          "<h3>Radio setup</h3>"
          "<p>1. Set the radio to the hotspot frequency, NXDN 4800 (narrow, EHR), RAN " + String(nxdnLink.s.code & 0x3F) + " (the NXDN page).</p>"
          "<p>2. Pick the DMR talkgroup here and make NXDN &gt; DMR the active mode (the bar at the top).</p>"
          "<p>3. Talk on any NXDN group: the call goes to the DMR talkgroup with your DMR ID. DMR calls come back to the radio "
          "on the NXDN group you called last.</p>"
          "<p style='font-size:0.85em;opacity:0.8;'>NXDN IDs have 16 bits: DMR callers above 65519 show on the radio as 65519, "
          "the hotspot's screen and the dashboard show the DMR caller. RAN, TX level and hang time are the ones of the NXDN page. "
          "Needs a direct DMR network login (not DMR from the UniversalMesh).</p>"
          "</div>";

  html += "</div>";  // admin-grid

  html += R"XJS(
<script>
function showAlert(m){var e=document.getElementById('x-msg');e.textContent=m;e.style.display='';clearTimeout(e._t);e._t=setTimeout(function(){e.style.display='none';},6000);}
function xSetTg(tg){
  fetch('/api/nxdn2dmr-tg',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:'tg='+encodeURIComponent(String(tg).trim())})
    .then(function(r){return r.text().then(function(t){if(!r.ok)throw t;return t;});})
    .then(function(t){showAlert(t);setTimeout(xStatus,800);}).catch(showAlert);
}
function xStatus(){
  fetch('/api/nxdn2dmr-status').then(function(r){return r.json();}).then(function(x){
    document.getElementById('x-tg').textContent=x.tg?('TG '+x.tg):'none chosen yet';
    document.getElementById('x-rtg').textContent='NXDN TG '+x.radio_tg+(x.radio_tg_heard?' (the group the radio called last)':' (until the radio calls a group)');
    document.getElementById('x-net').textContent=x.mesh?'Not possible: DMR comes from the UniversalMesh':x.network?'Connected':x.active?'Not connected':'Standby (logs in when this mode is active)';
    document.getElementById('x-now').textContent=x.rf?'radio talking (NXDN > DMR)':x.net?'DMR call to the radio (DMR > NXDN)':'idle';
    document.getElementById('x-calls').textContent=x.rf_calls+' / '+x.net_calls;
    document.getElementById('x-ran').textContent=x.bad_ran+' (RAN '+x.ran+' here)';
    document.getElementById('x-note').textContent=x.notice||(x.mesh?'This mode needs a direct DMR network login: set BrandMeister (or another master) instead of the UniversalMesh on the DMR page':'-');
  }).catch(function(){});
}
var tgT=0,tgGroupsDone=false;
function tgEsc(s){return String(s).replace(/[&<>"']/g,function(c){return{'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c];});}
function tgSearchSoon(){clearTimeout(tgT);tgT=setTimeout(tgSearch,400);}
function tgSearch(){
  var q=document.getElementById('tg-q').value.trim(),g=document.getElementById('tg-g').value;
  fetch('/api/bm-talkgroups?q='+encodeURIComponent(q)+(g!==''?'&g='+g:'')).then(function(r){return r.json();}).then(function(j){
    var st=document.getElementById('tg-state');
    if(!tgGroupsDone&&j.groups.length){tgGroupsDone=true;var s=document.getElementById('tg-g');
      j.groups.forEach(function(x){var o=document.createElement('option');o.value=x.k;o.textContent=x.n+' ('+x.c+')';s.appendChild(o);});}
    if(j.state==='loading'){st.textContent='Loading the talkgroup list...';setTimeout(tgSearch,3000);}
    else if(j.state==='failed')st.textContent='The talkgroup list could not be downloaded from BrandMeister, trying again later.';
    else st.textContent=j.matched>j.items.length?j.items.length+' of '+j.matched+' shown, search to narrow down':j.matched+' talkgroups';
    var out=[];
    j.items.forEach(function(t){out.push('<div class="metric"><span class="metric-label"><b>TG '+t.tg+'</b> <span style="opacity:0.7">'+tgEsc(t.n)+'</span></span><button class="btn btn-success" style="padding:2px 10px" onclick="document.getElementById(\'x-num\').value='+t.tg+';xSetTg('+t.tg+')">Use</button></div>');});
    document.getElementById('tg-list').innerHTML=out.join('');
  }).catch(function(){setTimeout(tgSearch,5000);});
}
tgSearch();xStatus();setInterval(xStatus,3000);
</script>
)XJS";

  html += "</div>";
  html += getFooter();
  html += "</body></html>";
  return html;
}

#endif // WEB_MODE_NXDN2DMR_H
