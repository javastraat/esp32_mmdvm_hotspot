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
 * YSF/Fusion mode page: make YSF the active mode, pick a reflector (list, search, country,
 * favourites or a host typed by hand) or an FCS room (from fernandofatech's Community Edition fork),
 * YSF settings, live link state and last callers.
 * Uses /api/mode-core, /api/mode-select, /api/ysf-* and /api/fcs-* (web_handlers_modes.cpp).
 */

#ifndef WEB_MODE_YSF_H
#define WEB_MODE_YSF_H

#include <Arduino.h>
#include "src/web/include/html_out.h"
#include "src/web/include/styles.h"
#include "src/web/include/navigation.h"
#include "src/web/include/utils.h"
#include "src/mmdvm/mmdvm_mode.h"
#include "src/mmdvm/mmdvm_ysf.h"

String getModeYsfPageHTML()
{
  HtmlOut html;
  html.reserve(16000);
  html = "<!DOCTYPE html><html lang='en'><head>";
  html += "<meta charset='UTF-8'>";
  html += "<meta name='viewport' content='width=device-width, initial-scale=1.0'>";
  html += "<title>YSF / C4FM Configuration</title>";
  html += getSharedStyles();
  html += "</head><body>";
  html += getNavigation("mode-ysf");

  html += "<div class='container'>";
  html += "<h1>YSF / C4FM Configuration</h1>";
  html += "<div id='y-msg' class='info' style='display:none;margin-bottom:15px;'></div>";
  html += "<p>Yaesu System Fusion (C4FM) through a YSF reflector. One mode is active at a time: switching between DMR and YSF needs no reboot.</p>";
  html += "<div class='admin-grid'>";

  // Card 1: status and the active mode
  bool ysfOn = mmdvmActiveMode == MMDVM_MODE_YSF;
  html += "<div class='card'>";
  html += "<h3>YSF Status</h3>";
  html += "<div class='metric'><span class='metric-label'>Active mode:</span><span class='metric-value' id='y-mode'>" + String(mmdvmModeName(mmdvmActiveMode)) + "</span></div>";
  html += "<div class='metric'><span class='metric-label'>Reflector:</span><span class='metric-value' id='y-refl'>-</span></div>";
  html += "<div class='metric'><span class='metric-label'>Link:</span><span class='metric-value' id='y-state'>-</span></div>";
  html += "<div class='metric'><span class='metric-label'>Gateway callsign:</span><span class='metric-value' id='y-gw'>-</span></div>";
  html += "<div class='metric'><span class='metric-label'>Packets in / out:</span><span class='metric-value' id='y-pkts'>-</span></div>";
  html += "<div class='action-buttons-vertical' style='margin-top:15px;'>";
  html += "<button class='btn btn-success' id='y-on' onclick='ysfMode(\"ysf\")'" + String(ysfOn ? " style='display:none'" : "") + ">Make YSF the active mode</button>";
  html += "<button class='btn btn-secondary' id='y-off' onclick='ysfMode(\"dmr\")'" + String(ysfOn ? "" : " style='display:none'") + ">Back to DMR</button>";
  html += "<button class='btn btn-danger' onclick='ysfUnlink()'>Unlink reflector</button>";
  html += "</div>";
  html += "<h4 style='margin-top:15px;'>Last callers</h4>";
  html += "<div id='y-callers' style='font-size:0.9em;'>-</div>";
  html += "</div>";

  // Card 2: reflector list
  html += R"YSFLIST(
<div class='card'>
<h3>Reflector</h3>
<div class='metric'><input id='y-q' type='text' placeholder='Search name, description or number' style='width:100%' oninput='ysfFilter()'></div>
<div class='metric'><span class='metric-label'>Country:</span><select id='y-cc' onchange='ysfFilter()'><option value='*'>All</option></select></div>
<div class='metric'><span class='metric-label'>Favourites only:</span><label class='switch'><input type='checkbox' id='y-favonly' onchange='ysfFilter()'><span class='slider'></span></label></div>
<p id='y-liststate' style='font-size:0.85em;opacity:0.8;'>Loading the reflector list...</p>
<div id='y-list' style='max-height:320px;overflow-y:auto;'></div>
<h4 style='margin-top:15px;'>Reflector not in the list</h4>
<div class='metric'><span class='metric-label'>Host:</span><input id='y-host' type='text' maxlength='47' placeholder='ysf.example.org'></div>
<div class='metric'><span class='metric-label'>Port:</span><input id='y-port' type='text' maxlength='5' value='42000'></div>
<div class='metric'><span class='metric-label'>Name:</span><input id='y-name' type='text' maxlength='16' placeholder='optional'></div>
<button class='btn btn-success' type='button' onclick='ysfLinkHost()'>Link</button>
</div>
<div class='card'>
<h3>FCS rooms</h3>
<p style='font-size:0.85em;opacity:0.8;'>FCS is the other System Fusion reflector network. Link one room at a time, instead of a YSF reflector.</p>
<div class='metric'><span class='metric-label'>Room number:</span><input id='f-room' type='text' maxlength='9' placeholder='00450 or FCS004-50'></div>
<button class='btn btn-success' type='button' onclick='fcsLinkTyped()'>Link room</button>
<div class='metric' style='margin-top:15px;'><input id='f-q' type='text' placeholder='Search room name or number' style='width:100%' oninput='fcsSearchSoon()'></div>
<div class='metric'><span class='metric-label'>Server:</span><select id='f-srv' onchange='fcsSearch()'><option value=''>All</option></select></div>
<div class='metric'><span class='metric-label'>Favourites only:</span><label class='switch'><input type='checkbox' id='f-favonly' onchange='fcsSearch()'><span class='slider'></span></label></div>
<p id='f-liststate' style='font-size:0.85em;opacity:0.8;'>Loading the room list...</p>
<div id='f-list' style='max-height:320px;overflow-y:auto;'></div>
</div>
)YSFLIST";

  // Card 3: settings
  html += "<div class='card'>";
  html += "<h3>YSF Settings</h3>";
  html += "<div class='metric'><span class='metric-label'>Callsign suffix:</span><input id='y-suffix' type='text' maxlength='4' placeholder='optional, e.g. ND' value='" + String(ysfSettings.suffix) + "'></div>";   // letters and digits only (web_handlers_modes.cpp)
  html += "<p style='font-size:0.85em;opacity:0.8;'>Sent to the reflector as CALLSIGN-SUFFIX. Leave empty unless your reflector asks for one.</p>";
  html += "<div class='metric'><span class='metric-label'>Hang time (s):</span><input id='y-hang' type='text' maxlength='2' value='" + String(ysfSettings.hang) + "'></div>";
  html += "<div class='metric'><span class='metric-label'>TX level (0 = global):</span><input id='y-txl' type='text' maxlength='3' value='" + String(ysfSettings.txLevel) + "'></div>";
  html += "<div class='metric'><span class='metric-label'>Low deviation:</span><label class='switch'><input type='checkbox' id='y-lodev'" + String(ysfSettings.lowDev ? " checked" : "") + "><span class='slider'></span></label></div>";
  html += "<div class='metric'><span class='metric-label'>Link the saved reflector at start:</span><label class='switch'><input type='checkbox' id='y-auto'" + String(ysfSettings.autoLink ? " checked" : "") + "><span class='slider'></span></label></div>";
  html += "<button class='btn btn-success' type='button' onclick='ysfSave()'>Save</button>";
  html += "<p style='font-size:0.85em;opacity:0.8;margin-top:10px;'>Wires-X commands from the radio are not supported: choose the reflector here or on the screen.</p>";
  html += "</div>";

  html += "</div>";  // admin-grid

  html += R"YSFJS(
<script>
var yItems=[];
function showAlert(m){var e=document.getElementById('y-msg');e.textContent=m;e.style.display='';clearTimeout(e._t);e._t=setTimeout(function(){e.style.display='none';},6000);}
function post(u,b){return fetch(u,{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:b||''});}
function esc(s){return String(s).replace(/[&<>"']/g,function(c){return{'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c];});}
function pad5(n){return ('0000'+n).slice(-5);}
function ysfMode(m){post('/api/mode-select','mode='+m).then(function(r){return r.text();}).then(function(t){showAlert(t);setTimeout(ysfStatus,1500);});}
function ysfUnlink(){post('/api/ysf-unlink').then(function(){setTimeout(ysfStatus,800);});}
function ysfLink(id){post('/api/ysf-link','id='+id).then(function(r){return r.text();}).then(function(t){document.getElementById('y-state').textContent=t;setTimeout(ysfStatus,1500);});}
function ysfLinkHost(){
  var h=document.getElementById('y-host').value.trim(),p=document.getElementById('y-port').value.trim(),n=document.getElementById('y-name').value.trim();
  if(!h){showAlert('Enter the host of the reflector');return;}
  post('/api/ysf-link','host='+encodeURIComponent(h)+'&port='+encodeURIComponent(p)+'&name='+encodeURIComponent(n)).then(function(r){return r.text();}).then(showAlert);
}
function ysfFav(id,el){post('/api/ysf-fav','id='+id).then(function(r){return r.json();}).then(function(j){
  for(var i=0;i<yItems.length;i++)if(yItems[i].id==id)yItems[i].fav=j.fav;el.textContent=j.fav?'★':'☆';});}
function ysfFilter(){
  var q=document.getElementById('y-q').value.trim().toLowerCase(),cc=document.getElementById('y-cc').value,fo=document.getElementById('y-favonly').checked;
  var out=[],n=0;
  for(var i=0;i<yItems.length&&n<150;i++){var r=yItems[i];
    if(fo&&!r.fav)continue;
    if(cc!=='*'){var p=/^[A-Za-z]{2}-/.test(r.name)?r.name.slice(0,2).toUpperCase():'';if(p!==cc)continue;}
    if(q&&(r.name+' '+r.desc+' '+pad5(r.id)).toLowerCase().indexOf(q)<0)continue;
    n++;out.push('<div class="metric"><span class="metric-label"><a href="#" onclick="ysfFav('+r.id+',this);return false;" style="text-decoration:none">'+(r.fav?'★':'☆')+'</a> '+pad5(r.id)+' <b>'+esc(r.name)+'</b> <span style="opacity:0.7">'+esc(r.desc)+'</span></span><button class="btn btn-success" style="padding:2px 10px" onclick="ysfLink('+r.id+')">Link</button></div>');}
  document.getElementById('y-list').innerHTML=out.join('');
}
function ysfLoadList(off){
  fetch('/api/ysf-reflectors?off='+(off||0)).then(function(r){return r.json();}).then(function(j){
    var st=document.getElementById('y-liststate');
    if(j.state!=='ready'){st.textContent=j.state==='failed'?'The reflector list could not be downloaded.':'Loading the reflector list...';setTimeout(ysfLoadList,3000);return;}
    if(!off){
      yItems=[];
      var s=document.getElementById('y-cc');
      j.countries.forEach(function(c){var o=document.createElement('option');o.value=c.cc;o.textContent=(c.cc||'?')+' ('+c.n+')';s.appendChild(o);});
    }
    yItems=yItems.concat(j.items);
    ysfFilter();
    if(j.next>0)ysfLoadList(j.next);else st.textContent='';
  }).catch(function(){setTimeout(function(){ysfLoadList(off);},5000);});
}
function ysfStatus(){
  fetch('/api/mode-core').then(function(r){return r.json();}).then(function(j){
    document.getElementById('y-mode').textContent=j.active_name+(j.switching?' ...':'');
    var on=j.active==='ysf';
    document.getElementById('y-on').style.display=on?'none':'';
    document.getElementById('y-off').style.display=on?'':'none';
  }).catch(function(){});
  fetch('/api/ysf-status').then(function(r){return r.json();}).then(function(y){
    document.getElementById('y-refl').textContent=y.reflector?(y.net==='fcs'?'':(y.id?pad5(y.id)+' ':''))+y.reflector:'-';
    document.getElementById('y-state').textContent=y.state;
    document.getElementById('y-gw').textContent=y.gateway||'-';
    document.getElementById('y-pkts').textContent=y.pkt_in+' / '+y.pkt_out;
    var now=Date.now()/1000,h=[];
    y.callers.forEach(function(c){var ago=c.epoch>1e9?Math.max(0,Math.round(now-c.epoch)):0;
      h.push('<div>'+(c.rf?'RF':'NET')+' <b>'+esc(c.call)+'</b> '+(ago<120?ago+'s':Math.round(ago/60)+'m')+(c.secs?', '+c.secs+'s':'')+'</div>');});
    document.getElementById('y-callers').innerHTML=h.length?h.join(''):'-';
  }).catch(function(){});
}
function ysfSave(){
  var b='suffix='+encodeURIComponent(document.getElementById('y-suffix').value)+'&hang='+encodeURIComponent(document.getElementById('y-hang').value)+
    '&txl='+encodeURIComponent(document.getElementById('y-txl').value)+'&lodev='+document.getElementById('y-lodev').checked+'&autolink='+document.getElementById('y-auto').checked;
  post('/api/ysf-settings',b).then(function(r){return r.text();}).then(function(){showAlert('YSF settings saved.');});
}
var fT=0,fSrvDone=false;
function fcsLink(room){post('/api/fcs-link','room='+encodeURIComponent(room)).then(function(r){return r.text();}).then(function(t){showAlert(t);setTimeout(ysfStatus,1500);});}
function fcsLinkTyped(){var v=document.getElementById('f-room').value.trim();if(!v){showAlert('Enter a room number, e.g. 00450');return;}fcsLink(v);}
function fcsFav(room,el){post('/api/fcs-fav','room='+room).then(function(r){return r.json();}).then(function(j){el.textContent=j.fav?'★':'☆';});}
function fcsSearchSoon(){clearTimeout(fT);fT=setTimeout(fcsSearch,400);}
function fcsSearch(){
  var q=document.getElementById('f-q').value.trim(),sv=document.getElementById('f-srv').value,fo=document.getElementById('f-favonly').checked;
  fetch('/api/fcs-rooms?q='+encodeURIComponent(q)+(sv?'&server='+sv:'')+(fo?'&fav=1':'')).then(function(r){return r.json();}).then(function(j){
    var st=document.getElementById('f-liststate');
    if(!fSrvDone&&j.servers.length){fSrvDone=true;var s=document.getElementById('f-srv');
      j.servers.forEach(function(x){var o=document.createElement('option');o.value=x.s;o.textContent='FCS'+('00'+x.s).slice(-3)+(x.n?' ('+x.n+')':'');s.appendChild(o);});}
    if(j.state==='loading'){st.textContent='Loading the room list...';setTimeout(fcsSearch,3000);}
    else if(j.state==='failed')st.textContent='The room list could not be downloaded: type the room number above.';
    else st.textContent=j.matched>j.items.length?j.items.length+' / '+j.matched:'';
    var out=[];
    j.items.forEach(function(r){out.push('<div class="metric"><span class="metric-label"><a href="#" onclick="fcsFav('+r.room+',this);return false;" style="text-decoration:none">'+(r.fav?'★':'☆')+'</a> <b>'+esc(r.name)+'</b> <span style="opacity:0.7">'+esc(r.desc)+'</span></span><button class="btn btn-success" style="padding:2px 10px" onclick="fcsLink('+r.room+')">Link</button></div>');});
    document.getElementById('f-list').innerHTML=out.join('');
  }).catch(function(){setTimeout(fcsSearch,5000);});
}
function ysfSave(){
  var b='suffix='+encodeURIComponent(document.getElementById('y-suffix').value)+'&hang='+encodeURIComponent(document.getElementById('y-hang').value)+
    '&txl='+encodeURIComponent(document.getElementById('y-txl').value)+'&lodev='+document.getElementById('y-lodev').checked+'&autolink='+document.getElementById('y-auto').checked;
  post('/api/ysf-settings',b).then(function(r){return r.text();}).then(function(){showAlert('YSF settings saved.');});
}
ysfLoadList(0);fcsSearch();ysfStatus();setInterval(ysfStatus,3000);
</script>
)YSFJS";

  html += "</div>";
  html += getFooter();
  html += "</body></html>";
  return html;
}

#endif // WEB_MODE_YSF_H
