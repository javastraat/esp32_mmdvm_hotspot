#include "../include/html_out.h"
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
 * D-Star mode page: make D-Star the active mode, link a DCS / XLX / XRF reflector and module (list,
 * search, favourites or a name typed by hand), D-Star settings, live link state and last callers.
 * Uses /api/mode-core, /api/mode-select and /api/dstar-* (web_handlers_dstar.cpp).
 */

#ifndef WEB_MODE_DSTAR_H
#define WEB_MODE_DSTAR_H

#include <Arduino.h>
#include "src/web/include/styles.h"
#include "src/web/include/navigation.h"
#include "src/web/include/utils.h"
#include "src/mmdvm/mmdvm_mode.h"
#include "src/mmdvm/mmdvm_dstar.h"

String getModeDstarPageHTML()
{
  HtmlOut html;
  html.reserve(16000);
  html = "<!DOCTYPE html><html lang='en'><head>";
  html += "<meta charset='UTF-8'>"
          "<meta name='viewport' content='width=device-width, initial-scale=1.0'>"
          "<title>D-Star Configuration</title>";
  html += getSharedStyles();
  html += "</head><body>";
  html += getNavigation("mode-dstar");

  html += "<div class='container'>"
          "<h1>D-Star Configuration</h1>"
          "<div id='d-msg' class='info' style='display:none;margin-bottom:15px;'></div>"
          "<p>D-Star through DCS, XLX and XRF reflectors. One mode is active at a time: switching between modes needs no reboot.</p>"
          "<div class='admin-grid'>";

  // Card 1: status and the active mode
  bool on = mmdvmActiveMode == MMDVM_MODE_DSTAR;
  html += "<div class='card'>"
          "<h3>D-Star Status</h3>";
  html += "<div class='metric'><span class='metric-label'>Active mode:</span><span class='metric-value' id='d-mode'>" + String(mmdvmModeName(mmdvmActiveMode)) + "</span></div>";
  html += "<div class='metric'><span class='metric-label'>Reflector:</span><span class='metric-value' id='d-refl'>-</span></div>"
          "<div class='metric'><span class='metric-label'>Link:</span><span class='metric-value' id='d-state'>-</span></div>"
          "<div class='metric'><span class='metric-label'>Hotspot (RPT1):</span><span class='metric-value' id='d-rpt1'>-</span></div>"
          "<div class='metric'><span class='metric-label'>Gateway (RPT2):</span><span class='metric-value' id='d-rpt2'>-</span></div>"
          "<div class='metric'><span class='metric-label'>Packets in / out:</span><span class='metric-value' id='d-pkts'>-</span></div>"
          "<div class='metric'><span class='metric-label'>Slow data text:</span><span class='metric-value' id='d-text'>-</span></div>"
          "<div class='action-buttons-vertical' style='margin-top:15px;'>";
  html += "<button class='btn btn-success' id='d-on' onclick='dsMode(\"dstar\")'" + String(on ? " style='display:none'" : "") + ">Make D-Star the active mode</button>";
  html += "<button class='btn btn-secondary' id='d-off' onclick='dsMode(\"dmr\")'" + String(on ? "" : " style='display:none'") + ">Back to DMR</button>";
  html += "<button class='btn btn-danger' onclick='dsUnlink()'>Unlink reflector</button>"
          "</div>"
          "<h4 style='margin-top:15px;'>Last callers</h4>"
          "<div id='d-callers' style='font-size:0.9em;'>-</div>"
          "</div>";

  // Card 2: reflector list
  html += R"DSLIST(
<div class='card'>
<h3>Reflector</h3>
<div class='metric'><span class='metric-label'>Link to:</span><input id='d-name' type='text' maxlength='6' placeholder='XLX123' style='width:7em'> <select id='d-mod'></select> <button class='btn btn-success' type='button' style='padding:2px 10px' onclick='dsLinkTyped()'>Link</button></div>
<div class='metric'><input id='d-q' type='text' placeholder='Search name or host' style='width:100%' oninput='dsFilter()'></div>
<div class='metric'><span class='metric-label'>Type:</span><select id='d-proto' onchange='dsFilter()'><option value='*'>All</option><option value='DCS'>DCS / XLX</option><option value='DExtra'>XRF (DExtra)</option></select></div>
<div class='metric'><span class='metric-label'>Favourites only:</span><label class='switch'><input type='checkbox' id='d-favonly' onchange='dsFilter()'><span class='slider'></span></label></div>
<p id='d-liststate' style='font-size:0.85em;opacity:0.8;'>Loading the reflector list...</p>
<div id='d-list' style='max-height:320px;overflow-y:auto;'></div>
<p style='font-size:0.85em;opacity:0.8;margin-top:10px;'>The Link buttons use the module chosen above. XLX reflectors are linked over DCS. REF reflectors (DPlus) need a registered gateway and are not supported: most of them are also reachable through an XLX or DCS reflector.</p>
</div>
)DSLIST";

  // Card 3: settings
  html += "<div class='card'>"
          "<h3>D-Star Settings</h3>"
          "<div class='metric'><span class='metric-label'>Hotspot module:</span><select id='d-module'>";
  for (char c = 'A'; c <= 'Z'; c++) html += String("<option") + (c == dstarSettings.module ? " selected" : "") + ">" + c + "</option>";
  html += "</select></div>"
          "<p style='font-size:0.85em;opacity:0.8;'>Set your radio to RPT1 = your callsign with this module letter in the 8th place, RPT2 = your callsign with G (as on Pi-Star).</p>";
  html += "<div class='metric'><span class='metric-label'>Suffix of the hotspot replies:</span><input id='d-suffix' type='text' maxlength='4' value='" + htmlEscape(dstarSettings.suffix) + "'></div>";
  html += "<div class='metric'><span class='metric-label'>Reply on the radio after UR commands:</span><label class='switch'><input type='checkbox' id='d-replies'" + String(dstarSettings.replies ? " checked" : "") + "><span class='slider'></span></label></div>";
  html += "<div class='metric'><span class='metric-label'>TX level (0 = global):</span><input id='d-txl' type='text' maxlength='3' value='" + String(dstarSettings.txLevel) + "'></div>";
  html += "<div class='metric'><span class='metric-label'>Link the saved reflector at start:</span><label class='switch'><input type='checkbox' id='d-auto'" + String(dstarSettings.autoLink ? " checked" : "") + "><span class='slider'></span></label></div>";
  html += "<button class='btn btn-success' type='button' onclick='dsSave()'>Save</button>"
          "<h4 style='margin-top:15px;'>Commands from the radio (UR field)</h4>"
          "<div style='font-size:0.9em;'><div><code>XLX123BL</code> link XLX123 module B (also DCS001CL, XRF012AL)</div><div><code>_______U</code> unlink (7 spaces, then U)</div><div><code>_______I</code> say which reflector is linked</div><div><code>_______E</code> echo test: what you say is played back</div></div>"
          "</div>";

  html += "</div>";  // admin-grid

  html += R"DSJS(
<script>
var dItems=[],dFavs=[];
function showAlert(m){var e=document.getElementById('d-msg');e.textContent=m;e.style.display='';clearTimeout(e._t);e._t=setTimeout(function(){e.style.display='none';},6000);}
function post(u,b){return fetch(u,{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:b||''});}
function esc(s){return String(s).replace(/[&<>"']/g,function(c){return{'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c];});}
function dsMod(){return document.getElementById('d-mod').value;}
function dsMode(m){post('/api/mode-select','mode='+m).then(function(r){return r.text();}).then(function(t){showAlert(t);setTimeout(dsStatus,1500);});}
function dsUnlink(){post('/api/dstar-unlink').then(function(){setTimeout(dsStatus,800);});}
function dsLink(n){post('/api/dstar-link','name='+encodeURIComponent(n)+'&module='+dsMod()).then(function(r){return r.text();}).then(function(t){showAlert(t);setTimeout(dsStatus,1500);});}
function dsLinkTyped(){var n=document.getElementById('d-name').value.trim();if(!n){showAlert('Enter a reflector name, e.g. XLX123');return;}dsLink(n);}
function dsFav(n,el){post('/api/dstar-fav','name='+n+'&module='+dsMod()).then(function(r){return r.json();}).then(function(j){
  var k=n+dsMod(),i=dFavs.indexOf(k);if(j.fav&&i<0)dFavs.push(k);if(!j.fav&&i>=0)dFavs.splice(i,1);dsFilter();});}
function isFav(n){for(var i=0;i<dFavs.length;i++)if(dFavs[i].slice(0,6)===n)return dFavs[i].slice(6);return '';}
function dsFilter(){
  var q=document.getElementById('d-q').value.trim().toLowerCase(),p=document.getElementById('d-proto').value,fo=document.getElementById('d-favonly').checked;
  var out=[],n=0;
  for(var i=0;i<dItems.length&&n<150;i++){var r=dItems[i],f=isFav(r.name);
    if(fo&&!f)continue;
    if(p!=='*'&&r.proto!==p)continue;
    if(q&&(r.name+' '+r.host).toLowerCase().indexOf(q)<0)continue;
    n++;out.push('<div class="metric"><span class="metric-label"><a href="#" onclick="dsFav(\''+r.name+'\',this);return false;" style="text-decoration:none">'+(f?'★':'☆')+'</a> <b>'+esc(r.name)+'</b>'+(f?' '+f:'')+' <span style="opacity:0.7">'+esc(r.host)+'</span></span><button class="btn btn-success" style="padding:2px 10px" onclick="dsLink(\''+r.name+'\')">Link</button></div>');}
  document.getElementById('d-list').innerHTML=out.join('');
}
function dsLoadList(off){
  fetch('/api/dstar-reflectors?off='+(off||0)).then(function(r){return r.json();}).then(function(j){
    var st=document.getElementById('d-liststate');
    if(j.state!=='ready'){st.textContent=j.state==='failed'?'The reflector list could not be downloaded.':'Loading the reflector list...';setTimeout(dsLoadList,3000);return;}
    if(!off)dItems=[];
    dFavs=j.favs;
    dItems=dItems.concat(j.items);
    dsFilter();
    if(j.next>0)dsLoadList(j.next);else st.textContent='';
  }).catch(function(){setTimeout(function(){dsLoadList(off);},5000);});
}
function dsStatus(){
  fetch('/api/mode-core').then(function(r){return r.json();}).then(function(j){
    document.getElementById('d-mode').textContent=j.active_name+(j.switching?' ...':'');
    var on=j.active==='dstar';
    document.getElementById('d-on').style.display=on?'none':'';
    document.getElementById('d-off').style.display=on?'':'none';
  }).catch(function(){});
  fetch('/api/dstar-status').then(function(r){return r.json();}).then(function(d){
    document.getElementById('d-refl').textContent=d.reflector?d.reflector+' '+d.reflector_module+(d.protocol?' ('+d.protocol+')':''):'-';
    document.getElementById('d-state').textContent=d.state;
    var cs=(d.callsign+'       ').slice(0,7);
    document.getElementById('d-rpt1').textContent=d.callsign?cs+d.module:'-';
    document.getElementById('d-rpt2').textContent=d.callsign?cs+'G':'-';
    document.getElementById('d-pkts').textContent=d.pkt_in+' / '+d.pkt_out;
    document.getElementById('d-text').textContent=d.text||'-';
    var s=document.getElementById('d-mod');
    if(!s.options.length){for(var c=65;c<=90;c++){var o=document.createElement('option');o.textContent=String.fromCharCode(c);s.appendChild(o);}s.value=d.reflector_module||'C';}
    var now=Date.now()/1000,h=[];
    d.callers.forEach(function(c){var ago=c.epoch>1e9?Math.max(0,Math.round(now-c.epoch)):0;
      h.push('<div>'+(c.rf?'RF':'NET')+' <b>'+esc(c.call)+'</b>'+(c.suffix?'/'+esc(c.suffix):'')+' '+(ago<120?ago+'s':Math.round(ago/60)+'m')+(c.secs?', '+c.secs+'s':'')+(c.text?' <span style="opacity:0.7">'+esc(c.text)+'</span>':'')+'</div>');});
    document.getElementById('d-callers').innerHTML=h.length?h.join(''):'-';
  }).catch(function(){});
}
function dsSave(){
  var b='module='+document.getElementById('d-module').value+'&suffix='+encodeURIComponent(document.getElementById('d-suffix').value)+
    '&txl='+encodeURIComponent(document.getElementById('d-txl').value)+'&replies='+document.getElementById('d-replies').checked+'&autolink='+document.getElementById('d-auto').checked;
  post('/api/dstar-settings',b).then(function(r){return r.text();}).then(function(){showAlert('D-Star settings saved.');});
}
dsLoadList(0);dsStatus();setInterval(dsStatus,3000);
</script>
)DSJS";

  html += "</div>";
  html += getFooter();
  html += "</body></html>";
  return html;
}

#endif // WEB_MODE_DSTAR_H
