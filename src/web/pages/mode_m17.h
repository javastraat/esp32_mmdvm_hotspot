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
 * M17 mode page: make M17 the active mode, link an M17 reflector and module (list, search or a host
 * typed by hand), parrot test, M17 settings, live link state and last callers.
 * Uses /api/mode-core, /api/mode-select and /api/m17-* (web_handlers_m17.cpp).
 *
 * Ported from fernandofatech's (Fernando) Community Edition fork
 * (github.com/fernandofatech/esp32-mmdvm-hotspot-ce, commit c89eb91): all credit to him.
 */

#ifndef WEB_MODE_M17_H
#define WEB_MODE_M17_H

#include <Arduino.h>
#include "src/web/include/html_out.h"
#include "src/web/include/styles.h"
#include "src/web/include/navigation.h"
#include "src/web/include/utils.h"
#include "src/mmdvm/mmdvm_mode.h"
#include "src/mmdvm/mmdvm_m17.h"

String getModeM17PageHTML()
{
  HtmlOut html;
  html.reserve(14000);
  html = "<!DOCTYPE html><html lang='en'><head>";
  html += "<meta charset='UTF-8'>"
          "<meta name='viewport' content='width=device-width, initial-scale=1.0'>"
          "<title>M17 Configuration</title>";
  html += getSharedStyles();
  html += "</head><body>";
  html += getNavigation("mode-m17");

  html += "<div class='container'>"
          "<h1>M17 Configuration</h1>"
          "<div id='m-msg' class='info' style='display:none;margin-bottom:15px;'></div>"
          "<p>M17 through the M17 reflectors (mrefd). One mode is active at a time: switching between modes needs no reboot.</p>"
          "<div class='admin-grid'>";

  // Card 1: status and the active mode
  bool on = mmdvmActiveMode == MMDVM_MODE_M17;
  html += "<div class='card'>"
          "<h3>M17 Status</h3>";
  html += "<div class='metric'><span class='metric-label'>Active mode:</span><span class='metric-value' id='m-mode'>" + String(mmdvmModeName(mmdvmActiveMode)) + "</span></div>";
  html += "<div class='metric'><span class='metric-label'>Reflector:</span><span class='metric-value' id='m-refl'>-</span></div>"
          "<div class='metric'><span class='metric-label'>Address:</span><span class='metric-value' id='m-host'>-</span></div>"
          "<div class='metric'><span class='metric-label'>Link:</span><span class='metric-value' id='m-state'>-</span></div>"
          "<div class='metric'><span class='metric-label'>Hotspot name:</span><span class='metric-value' id='m-name'>-</span></div>"
          "<div class='metric'><span class='metric-label'>Packets in / out:</span><span class='metric-value' id='m-pkts'>-</span></div>"
          "<div class='metric'><span class='metric-label'>Calls RF / network:</span><span class='metric-value' id='m-calls'>-</span></div>"
          "<div class='metric'><span class='metric-label'>Parrot test:</span><span class='metric-value' id='m-parrot'>-</span></div>"
          "<div class='action-buttons-vertical' style='margin-top:15px;'>";
  html += "<button class='btn btn-success' id='m-on' onclick='mMode(\"m17\")'" + String(on ? " style='display:none'" : "") + ">Make M17 the active mode</button>";
  html += "<button class='btn btn-secondary' id='m-off' onclick='mMode(\"dmr\")'" + String(on ? "" : " style='display:none'") + ">Back to DMR</button>";
  html += "<button class='btn btn-primary' onclick='mParrot()'>Parrot test</button>"
          "<button class='btn btn-danger' onclick='mUnlink()'>Unlink reflector</button>"
          "</div>"
          "<h4 style='margin-top:15px;'>Last callers</h4>"
          "<div id='m-callers' style='font-size:0.9em;'>-</div>"
          "</div>";

  // Card 2: reflector list
  html += R"MLIST(
<div class='card'>
<h3>Reflector</h3>
<div class='metric'><span class='metric-label'>Module:</span><select id='m-mod'></select></div>
<div class='metric'><input id='m-q' type='text' placeholder='Search name or host' style='width:100%' oninput='mFilter()'></div>
<p id='m-liststate' style='font-size:0.85em;opacity:0.8;'>Loading the reflector list...</p>
<div id='m-list' style='max-height:320px;overflow-y:auto;'></div>
<h4 style='margin-top:15px;'>Reflector typed by hand</h4>
<div class='metric'><span class='metric-label'>Name:</span><input id='m-name-t' type='text' maxlength='7' placeholder='M17-XXX' style='width:7em'></div>
<div class='metric'><span class='metric-label'>Host:</span><input id='m-host-t' type='text' maxlength='39' placeholder='host or IP (empty = from the list)' style='width:14em'></div>
<div class='metric'><span class='metric-label'>Port:</span><input id='m-port-t' type='text' maxlength='5' placeholder='17000' style='width:5em'></div>
<button class='btn btn-success' type='button' onclick='mLinkTyped()'>Link</button>
<p style='font-size:0.85em;opacity:0.8;margin-top:10px;'>The list comes from pistar.uk and is kept for a week. The Link buttons use the module chosen above.</p>
</div>
)MLIST";

  // Card 3: settings
  char sfx[2] = {m17Settings.suffix, 0};
  html += "<div class='card'>"
          "<h3>M17 Settings</h3>";
  html += "<div class='metric'><span class='metric-label'>Hotspot suffix:</span><input id='m-suffix' type='text' maxlength='1' style='width:3em' value='" + String(sfx) + "'></div>"
          "<p style='font-size:0.85em;opacity:0.8;'>The reflector sees the hotspot as your callsign with this letter in the 9th place (H on Pi-Star).</p>";
  html += "<div class='metric'><span class='metric-label'>TX level (0 = global):</span><input id='m-txl' type='text' maxlength='3' value='" + String(m17Settings.txLevel) + "'></div>";
  html += "<div class='metric'><span class='metric-label'>Link the saved reflector at start:</span><label class='switch'><input type='checkbox' id='m-auto'" + String(m17Settings.autoLink ? " checked" : "") + "><span class='slider'></span></label></div>";
  html += "<button class='btn btn-success' type='button' onclick='mSave()'>Save</button>"
          "<h4 style='margin-top:15px;'>Commands from the radio (destination)</h4>"
          "<div style='font-size:0.9em;'><div><code>M17-XOR C</code> link M17-XOR module C</div><div><code>UNLINK</code> unlink</div><div><code>ECHO</code> echo test: the reflector plays back what you say</div><div>Any other destination talks on the linked reflector.</div></div>"
          "</div>";

  html += "</div>";  // admin-grid

  html += R"MJS(
<script>
var mItems=[];
function showAlert(m){var e=document.getElementById('m-msg');e.textContent=m;e.style.display='';clearTimeout(e._t);e._t=setTimeout(function(){e.style.display='none';},6000);}
function post(u,b){return fetch(u,{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:b||''});}
function esc(s){return String(s).replace(/[&<>"']/g,function(c){return{'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c];});}
function mMod(){return document.getElementById('m-mod').value;}
function mMode(m){post('/api/mode-select','mode='+m).then(function(r){return r.text();}).then(function(t){showAlert(t);setTimeout(mStatus,1500);});}
function mUnlink(){post('/api/m17-unlink').then(function(){setTimeout(mStatus,800);});}
function mParrot(){post('/api/m17-parrot').then(function(r){return r.text();}).then(function(t){showAlert(t);setTimeout(mStatus,1500);});}
function mLink(n,h,p){post('/api/m17-link','name='+encodeURIComponent(n)+'&module='+mMod()+'&host='+encodeURIComponent(h||'')+'&port='+(p||'')).then(function(r){return r.text();}).then(function(t){showAlert(t);setTimeout(mStatus,1500);});}
function mLinkTyped(){var n=document.getElementById('m-name-t').value.trim();if(!n){showAlert('Enter a reflector name, e.g. M17-XXX');return;}
  mLink(n,document.getElementById('m-host-t').value.trim(),document.getElementById('m-port-t').value.trim());}
function mFilter(){
  var q=document.getElementById('m-q').value.trim().toLowerCase(),out=[],n=0;
  for(var i=0;i<mItems.length&&n<200;i++){var r=mItems[i];
    if(q&&(r.name+' '+r.host).toLowerCase().indexOf(q)<0)continue;
    n++;out.push('<div class="metric"><span class="metric-label"><b>'+esc(r.name)+'</b> <span style="opacity:0.7">'+esc(r.host)+(r.port!=17000?':'+r.port:'')+'</span></span><button class="btn btn-success" style="padding:2px 10px" onclick="mLink(\''+esc(r.name)+'\')">Link</button></div>');}
  document.getElementById('m-list').innerHTML=out.join('');
}
function mLoadList(){
  fetch('/api/m17-reflectors').then(function(r){return r.json();}).then(function(j){
    var st=document.getElementById('m-liststate');
    if(j.state!=='ready'){st.textContent=j.state==='failed'?'The reflector list could not be downloaded.':'Loading the reflector list...';setTimeout(mLoadList,3000);return;}
    mItems=j.items;st.textContent='';mFilter();
  }).catch(function(){setTimeout(mLoadList,5000);});
}
function mStatus(){
  fetch('/api/mode-core').then(function(r){return r.json();}).then(function(j){
    document.getElementById('m-mode').textContent=j.active_name+(j.switching?' ...':'');
    var on=j.active==='m17';
    document.getElementById('m-on').style.display=on?'none':'';
    document.getElementById('m-off').style.display=on?'':'none';
  }).catch(function(){});
  fetch('/api/m17-status').then(function(r){return r.json();}).then(function(d){
    document.getElementById('m-refl').textContent=d.reflector?d.reflector+' '+d.reflector_module:'-';
    document.getElementById('m-host').textContent=d.host?d.host+':'+d.port:'-';
    document.getElementById('m-state').textContent=d.state;
    document.getElementById('m-name').textContent=d.name||'-';
    document.getElementById('m-pkts').textContent=d.pkt_in+' / '+d.pkt_out;
    document.getElementById('m-calls').textContent=d.rf_calls+' / '+d.net_calls;
    document.getElementById('m-parrot').textContent=d.parrot_back+' / '+d.parrot_sent+(d.parrot?' ...':'');
    var s=document.getElementById('m-mod');
    if(!s.options.length){for(var c=65;c<=90;c++){var o=document.createElement('option');o.textContent=String.fromCharCode(c);s.appendChild(o);}s.value=d.reflector_module||'A';}
    var now=Date.now()/1000,h=[];
    d.callers.forEach(function(c){var ago=c.epoch>1e9?Math.max(0,Math.round(now-c.epoch)):0;
      h.push('<div>'+(c.rf?'RF':'NET')+' <b>'+esc(c.call)+'</b>'+(c.dst?' &gt; '+esc(c.dst):'')+' '+(ago<120?ago+'s':Math.round(ago/60)+'m')+(c.secs?', '+c.secs+'s':'')+'</div>');});
    document.getElementById('m-callers').innerHTML=h.length?h.join(''):'-';
  }).catch(function(){});
}
function mSave(){
  var b='suffix='+encodeURIComponent(document.getElementById('m-suffix').value)+'&txl='+encodeURIComponent(document.getElementById('m-txl').value)+
    '&autolink='+document.getElementById('m-auto').checked;
  post('/api/m17-settings',b).then(function(r){return r.text();}).then(function(){showAlert('M17 settings saved.');});
}
mLoadList();mStatus();setInterval(mStatus,3000);
</script>
)MJS";

  html += "</div>";
  html += getFooter();
  html += "</body></html>";
  return html;
}

#endif // WEB_MODE_M17_H
