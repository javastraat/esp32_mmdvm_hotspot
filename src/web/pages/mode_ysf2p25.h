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
 * C4FM > P25 cross mode page: the mode bar, state and counters, the P25 reflector (the P25 page's: list,
 * search, favourites, a host by hand) and the radio setup. Built like the C4FM > NXDN page.
 * Uses /api/mode-bar, /api/mode-select, /api/ysf2p25-status (web_handlers_ysfp25.cpp), /api/p25-reflectors,
 * /api/p25-link, /api/p25-unlink and /api/p25-fav (web_handlers_p25nxdn.cpp).
 */
#ifndef WEB_MODE_YSF2P25_H
#define WEB_MODE_YSF2P25_H

#include <Arduino.h>
#include "src/web/include/html_out.h"
#include "src/web/include/styles.h"
#include "src/web/include/navigation.h"
#include "src/web/include/utils.h"
#include "src/web/include/mode_bar.h"
#include "src/mmdvm/mmdvm_mode.h"
#include "src/mmdvm/mmdvm_ysf2p25.h"
#include "src/mmdvm/mmdvm_p25.h"
#include "src/system/system_p25nxdndir.h"

String getModeYsf2P25PageHTML()
{
  HtmlOut html;
  html.reserve(10000);
  html = "<!DOCTYPE html><html lang='en'><head>";
  html += "<meta charset='UTF-8'>"
          "<meta name='viewport' content='width=device-width, initial-scale=1.0'>"
          "<title>C4FM &gt; P25</title>";
  html += getSharedStyles();
  html += "</head><body>";
  html += getNavigation("mode-ysf2p25");

  html += "<div class='container'>"
          "<h1>C4FM &gt; P25 (cross mode)</h1>"
          "<p>Your Yaesu radio in VW on a P25 reflector, both ways. C4FM VW (voice wide, full rate) and P25 carry the same IMBE "
          "voice: nothing is transcoded, the hotspot only re-packs it. The radio must be in VW: DN (digital narrow) "
          "needs a vocoder and does not go through.</p>"
          "<div id='x-msg' class='info' style='display:none;margin-bottom:15px;'></div>";
  html += getModeBarHTML("ysf2p25", "C4FM > P25");
  html += "<div class='admin-grid'>";

  // Card 1: status
  html += "<div class='card'>"
          "<h3>Cross mode status</h3>"
          "<div class='metric'><span class='metric-label'>Reflector:</span><span class='metric-value' id='x-refl'>-</span></div>"
          "<div class='metric'><span class='metric-label'>Link:</span><span class='metric-value' id='x-link'>-</span></div>"
          "<div class='metric'><span class='metric-label'>Your DMR ID / NAC:</span><span class='metric-value' id='x-id'>-</span></div>"
          "<div class='metric'><span class='metric-label'>Now:</span><span class='metric-value' id='x-now'>-</span></div>"
          "<div class='metric'><span class='metric-label'>Calls (radio / reflector):</span><span class='metric-value' id='x-calls'>-</span></div>"
          "<div class='metric'><span class='metric-label'>Radio frames not in VW:</span><span class='metric-value' id='x-notdn'>-</span></div>"
          "<div class='metric'><span class='metric-label'>Note:</span><span class='metric-value' id='x-note'>-</span></div>"
          "</div>";

  // Card 2: reflector (as on the P25 page: the list, favourites, a host by hand)
  html += R"XR(
<div class='card'>
<h3>P25 reflector</h3>
<p style='font-size:0.85em;opacity:0.8;'>The same reflector as the P25 page: its number is the P25 talkgroup.</p>
<div class='metric'><input id='x-q' type='text' placeholder='Search number or host' style='width:100%' oninput='xFilter()'></div>
<div class='metric'><span class='metric-label'>Favourites only:</span><label class='switch'><input type='checkbox' id='x-fav' onchange='xFilter()'><span class='slider'></span></label></div>
<p id='x-liststate' style='font-size:0.85em;opacity:0.8;'>Loading the reflector list...</p>
<div id='x-list' style='max-height:320px;overflow-y:auto;'></div>
<button class='btn btn-danger' type='button' style='margin-top:10px;' onclick='xUnlink()'>Unlink</button>
<h4 style='margin-top:15px;'>Reflector not in the list</h4>
<div class='metric'><span class='metric-label'>Talkgroup:</span><input id='x-htg' type='text' maxlength='5' inputmode='numeric' placeholder='10200'></div>
<div class='metric'><span class='metric-label'>Host:</span><input id='x-host' type='text' maxlength='47' placeholder='p25.example.org'></div>
<div class='metric'><span class='metric-label'>Port:</span><input id='x-port' type='text' maxlength='5' value='41000'></div>
<button class='btn btn-success' type='button' onclick='xLinkHost()'>Link</button>
</div>
)XR";

  // Card 3: setup
  html += "<div class='card'>"
          "<h3>Radio setup</h3>"
          "<p>1. Pick the reflector here and make C4FM &gt; P25 the active mode (the bar at the top).</p>"
          "<p>2. Set your radio to VW (voice wide / full rate) and key up: the call goes to the reflector with your DMR ID "
          "(P25 uses DMR IDs).</p>"
          "<p>3. Calls on the reflector come to the radio in VW with the caller's callsign (the DMR ID lookup, else the ID). "
          "Encrypted P25 calls are not sent to the radio.</p>"
          "<p style='font-size:0.85em;opacity:0.8;'>The modem uses the YSF page's TX level and deviation; the frames to the "
          "reflector carry the P25 page's NAC.</p>"
          "</div>";

  html += "</div>";  // admin-grid

  html += R"XJS(
<script>
function showAlert(m){var e=document.getElementById('x-msg');e.textContent=m;e.style.display='';clearTimeout(e._t);e._t=setTimeout(function(){e.style.display='none';},6000);}
function post(u,b){return fetch(u,{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:b||''});}
function esc(s){return String(s).replace(/[&<>"']/g,function(c){return{'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c];});}
function txt(r){return r.text().then(function(t){if(!r.ok)throw t;return t;});}
function xLink(tg){post('/api/p25-link','tg='+tg).then(txt).then(function(t){showAlert(t);setTimeout(xStatus,1500);}).catch(showAlert);}
function xUnlink(){post('/api/p25-unlink').then(txt).then(function(t){showAlert(t);setTimeout(xStatus,1000);}).catch(showAlert);}
function xLinkHost(){
  var t=document.getElementById('x-htg').value.trim(),h=document.getElementById('x-host').value.trim(),p=document.getElementById('x-port').value.trim();
  if(!t||!h){showAlert('Enter the talkgroup and the host of the reflector');return;}
  post('/api/p25-link','tg='+encodeURIComponent(t)+'&host='+encodeURIComponent(h)+'&port='+encodeURIComponent(p)).then(txt).then(function(x){showAlert(x);setTimeout(xStatus,1500);}).catch(showAlert);
}
var xItems=[];
function xFav(tg,el){post('/api/p25-fav','tg='+tg).then(function(r){return r.json();}).then(function(j){
  for(var i=0;i<xItems.length;i++)if(xItems[i].tg==tg)xItems[i].fav=j.fav;el.textContent=j.fav?'★':'☆';});}
function xFilter(){
  var q=document.getElementById('x-q').value.trim().toLowerCase(),fo=document.getElementById('x-fav').checked;
  var out=[],n=0;
  for(var i=0;i<xItems.length&&n<150;i++){var r=xItems[i];
    if(fo&&!r.fav)continue;
    if(q&&(r.tg+' '+r.host).toLowerCase().indexOf(q)<0)continue;
    n++;out.push('<div class="metric"><span class="metric-label"><a href="#" onclick="xFav('+r.tg+',this);return false;" style="text-decoration:none">'+(r.fav?'★':'☆')+'</a> <b>TG '+r.tg+'</b> <span style="opacity:0.7">'+esc(r.host)+'</span></span><button class="btn btn-success" style="padding:2px 10px" onclick="xLink('+r.tg+')">Link</button></div>');}
  document.getElementById('x-list').innerHTML=out.length?out.join(''):(xItems.length?'<p style="opacity:0.7">No reflector found.</p>':'');
}
function xLoadList(off){
  fetch('/api/p25-reflectors?off='+(off||0)).then(function(r){return r.json();}).then(function(j){
    var st=document.getElementById('x-liststate');
    if(j.state!=='ready'){st.textContent=j.state==='failed'?'The reflector list could not be downloaded.':'Loading the reflector list...'+(j.wait?' ('+j.wait+')':'');setTimeout(function(){xLoadList(0);},3000);return;}
    if(!off)xItems=[];
    xItems=xItems.concat(j.items);
    xFilter();
    if(j.next>0)xLoadList(j.next);else st.textContent=xItems.length+' reflectors';
  }).catch(function(){setTimeout(function(){xLoadList(off);},5000);});
}
function xStatus(){
  fetch('/api/ysf2p25-status').then(function(r){return r.json();}).then(function(x){
    document.getElementById('x-refl').textContent=x.tg?('TG '+x.tg+(x.host?' ('+x.host+')':'')):'none chosen yet';
    document.getElementById('x-link').textContent=x.active?(x.linked?'Linked':x.state):'Standby (links when this mode is active)';
    document.getElementById('x-id').textContent=x.dmr_id+', NAC '+x.nac;
    document.getElementById('x-now').textContent=x.rf?'radio talking (C4FM > P25)':x.net?((x.net_call||('ID '+x.net_id))+' on the radio (P25 > C4FM)'):'idle';
    document.getElementById('x-notdn').textContent=x.not_vw;
    document.getElementById('x-calls').textContent=x.rf_calls+' / '+x.net_calls;
    document.getElementById('x-note').textContent=x.notice||'-';
  }).catch(function(){});
}
xLoadList(0);xStatus();setInterval(xStatus,3000);
</script>
)XJS";

  html += "</div>";
  html += getFooter();
  html += "</body></html>";
  return html;
}

#endif // WEB_MODE_YSF2P25_H
