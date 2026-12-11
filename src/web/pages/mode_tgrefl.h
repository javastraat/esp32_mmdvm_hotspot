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
 * mode_tgrefl.h - the page P25 and NXDN share: make the mode active, pick a talkgroup (list, search,
 * favourites, a number or a host typed by hand), settings, live link state and last callers.
 * mode_p25.h and mode_nxdn.h pass the texts that differ. Uses /api/mode-core, /api/mode-select and
 * /api/<key>-* (web_handlers_p25nxdn.cpp).
 * Ported from fernandofatech's Community Edition fork (9a98529), all credit to him.
 */
#ifndef WEB_MODE_TGREFL_H
#define WEB_MODE_TGREFL_H

#include <Arduino.h>
#include "src/web/include/html_out.h"
#include "src/web/include/styles.h"
#include "src/web/include/navigation.h"
#include "src/web/include/utils.h"
#include "src/mmdvm/mmdvm_mode.h"
#include "src/mmdvm/tgrefl_link.h"

struct TgReflPage {
  const char *key;          // "p25" / "nxdn": page id, API prefix, mode name for /api/mode-select
  uint8_t mode;             // MMDVM_MODE_*
  const char *title;        // the title element
  const char *heading;      // page heading (h1) and intro (p)
  const char *statusTitle;  // status card heading (h3)
  const char *makeActive;   // button text (HTML)
  const char *codeRow;      // label of the code field (span)
  const char *codeHelp;     // help under the code field (p)
  const char *settingsTitle;
  String codeValue;
  int codeMaxLen;
  uint16_t defaultPort;
};

String getTgReflPageHTML(const TgReflPage &p, TgReflLink &l)
{
  String k = p.key;
  HtmlOut html;
  html.reserve(16000);
  html = "<!DOCTYPE html><html lang='en'><head>";
  html += "<meta charset='UTF-8'>"
          "<meta name='viewport' content='width=device-width, initial-scale=1.0'>";
  html += p.title;
  html += getSharedStyles();
  html += "</head><body>";
  html += getNavigation(("mode-" + k).c_str());

  html += "<div class='container'>";
  html += p.heading;
  html += "<div id='t-msg' class='info' style='display:none;margin-bottom:15px;'></div>"
          "<div class='admin-grid'>";

  // Card 1: status and the active mode
  bool on = mmdvmActiveMode == p.mode;
  html += "<div class='card'>";
  html += p.statusTitle;
  html += "<div class='metric'><span class='metric-label'>Active mode:</span><span class='metric-value' id='t-mode'>" + String(mmdvmModeName(mmdvmActiveMode)) + "</span></div>";
  html += "<div class='metric'><span class='metric-label'>Talkgroup:</span><span class='metric-value' id='t-tg'>-</span></div>"
          "<div class='metric'><span class='metric-label'>Link:</span><span class='metric-value' id='t-state'>-</span></div>"
          "<div class='metric'><span class='metric-label'>Gateway callsign:</span><span class='metric-value' id='t-gw'>-</span></div>"
          "<div class='metric'><span class='metric-label'>Packets in / out:</span><span class='metric-value' id='t-pkts'>-</span></div>"
          "<div class='metric'><span class='metric-label'>Calls (radio / network):</span><span class='metric-value' id='t-calls'>-</span></div>"
          "<div class='action-buttons-vertical' style='margin-top:15px;'>";
  html += "<button class='btn btn-success' id='t-on' onclick='tMode(\"" + k + "\")'" + String(on ? " style='display:none'" : "") + ">" + p.makeActive + "</button>";
  html += "<button class='btn btn-secondary' id='t-off' onclick='tMode(\"dmr\")'" + String(on ? "" : " style='display:none'") + ">Back to DMR</button>";
  html += "<button class='btn btn-danger' onclick='tUnlink()'>Unlink talkgroup</button>"
          "</div>"
          "<h4 style='margin-top:15px;'>Last callers</h4>"
          "<div id='t-callers' style='font-size:0.9em;'>-</div>"
          "</div>";

  // Card 2: talkgroup list
  html += R"TGLIST(
<div class='card'>
<h3>Talkgroup</h3>
<div class='metric'><input id='t-q' type='text' placeholder='Search number or host' style='width:100%' oninput='tFilter()'></div>
<div class='metric'><span class='metric-label'>Favourites only:</span><label class='switch'><input type='checkbox' id='t-favonly' onchange='tFilter()'><span class='slider'></span></label></div>
<p id='t-liststate' style='font-size:0.85em;opacity:0.8;'>Loading the reflector list...</p>
<div id='t-list' style='max-height:320px;overflow-y:auto;'></div>
<h4 style='margin-top:15px;'>Talkgroup not in the list</h4>
<div class='metric'><span class='metric-label'>Talkgroup:</span><input id='t-num' type='text' maxlength='5' placeholder='number'></div>
<div class='metric'><span class='metric-label'>Host:</span><input id='t-host' type='text' maxlength='47' placeholder='reflector.example.org'></div>
)TGLIST";
  html += "<div class='metric'><span class='metric-label'>Port:</span><input id='t-port' type='text' maxlength='5' value='" + String(p.defaultPort) + "'></div>";
  html += "<button class='btn btn-success' type='button' onclick='tLinkHost()'>Link</button>"
          "</div>";

  // Card 3: settings
  html += "<div class='card'>";
  html += p.settingsTitle;
  html += "<div class='metric'>" + String(p.codeRow) + "<input id='t-code' type='text' maxlength='" + String(p.codeMaxLen) + "' value='" + htmlEscape(p.codeValue) + "'></div>";
  html += p.codeHelp;
  html += "<div class='metric'><span class='metric-label'>Hang time (s):</span><input id='t-hang' type='text' maxlength='2' value='" + String(l.s.hang) + "'></div>";
  html += "<div class='metric'><span class='metric-label'>TX level (0 = global):</span><input id='t-txl' type='text' maxlength='3' value='" + String(l.s.txLevel) + "'></div>";
  html += "<div class='metric'><span class='metric-label'>Link the saved talkgroup at start:</span><label class='switch'><input type='checkbox' id='t-auto'" + String(l.s.autoLink ? " checked" : "") + "><span class='slider'></span></label></div>";
  html += "<div class='metric'><span class='metric-label'>Follow the talkgroup of the radio:</span><label class='switch'><input type='checkbox' id='t-follow'" + String(l.s.followRf ? " checked" : "") + "><span class='slider'></span></label></div>";
  html += "<p style='font-size:0.85em;opacity:0.8;'>On: a call from the radio to another talkgroup of the list links that talkgroup, and TG 9999 unlinks.</p>"
          "<button class='btn btn-success' type='button' onclick='tSave()'>Save</button>"
          "</div>";

  html += "</div>";  // admin-grid
  html += "<script>var TK='" + k + "';</script>";

  html += R"TGJS(
<script>
var tItems=[];
function showAlert(m){var e=document.getElementById('t-msg');e.textContent=m;e.style.display='';clearTimeout(e._t);e._t=setTimeout(function(){e.style.display='none';},6000);}
function post(u,b){return fetch(u,{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:b||''});}
function esc(s){return String(s).replace(/[&<>"']/g,function(c){return{'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c];});}
function txt(r){return r.text().then(function(t){if(!r.ok)throw t;return t;});}
function tMode(m){post('/api/mode-select','mode='+m).then(function(r){return r.text();}).then(function(t){showAlert(t);setTimeout(tStatus,1500);});}
function tUnlink(){post('/api/'+TK+'-unlink').then(function(){setTimeout(tStatus,800);});}
function tLink(tg){post('/api/'+TK+'-link','tg='+tg).then(txt).then(function(t){document.getElementById('t-state').textContent=t;setTimeout(tStatus,1500);}).catch(showAlert);}
function tLinkHost(){
  var n=document.getElementById('t-num').value.trim(),h=document.getElementById('t-host').value.trim(),p=document.getElementById('t-port').value.trim();
  if(!n){showAlert('Enter the talkgroup number');return;}
  post('/api/'+TK+'-link','tg='+encodeURIComponent(n)+'&host='+encodeURIComponent(h)+'&port='+encodeURIComponent(p)).then(txt).then(showAlert).catch(showAlert);
}
function tFav(tg,el){post('/api/'+TK+'-fav','tg='+tg).then(function(r){return r.json();}).then(function(j){
  for(var i=0;i<tItems.length;i++)if(tItems[i].tg==tg)tItems[i].fav=j.fav;el.textContent=j.fav?'★':'☆';});}
function tFilter(){
  var q=document.getElementById('t-q').value.trim().toLowerCase(),fo=document.getElementById('t-favonly').checked;
  var out=[],n=0;
  for(var i=0;i<tItems.length&&n<200;i++){var r=tItems[i];
    if(fo&&!r.fav)continue;
    if(q&&(r.tg+' '+r.host).toLowerCase().indexOf(q)<0)continue;
    n++;out.push('<div class="metric"><span class="metric-label"><a href="#" onclick="tFav('+r.tg+',this);return false;" style="text-decoration:none">'+(r.fav?'★':'☆')+'</a> <b>TG '+r.tg+'</b> <span style="opacity:0.7">'+esc(r.host)+'</span></span><button class="btn btn-success" style="padding:2px 10px" onclick="tLink('+r.tg+')">Link</button></div>');}
  document.getElementById('t-list').innerHTML=out.join('');
}
function tLoadList(off){
  fetch('/api/'+TK+'-reflectors?off='+(off||0)).then(function(r){return r.json();}).then(function(j){
    var st=document.getElementById('t-liststate');
    if(j.state!=='ready'){st.textContent=j.state==='failed'?'The reflector list could not be downloaded.':'Loading the reflector list...';setTimeout(tLoadList,3000);return;}
    if(!off)tItems=[];
    tItems=tItems.concat(j.items);
    tFilter();
    if(j.next>0)tLoadList(j.next);else st.textContent='';
  }).catch(function(){setTimeout(function(){tLoadList(off);},5000);});
}
function tStatus(){
  fetch('/api/mode-core').then(function(r){return r.json();}).then(function(j){
    document.getElementById('t-mode').textContent=j.active_name+(j.switching?' ...':'');
    var on=j.active===TK;
    document.getElementById('t-on').style.display=on?'none':'';
    document.getElementById('t-off').style.display=on?'':'none';
  }).catch(function(){});
  fetch('/api/'+TK+'-status').then(function(r){return r.json();}).then(function(y){
    document.getElementById('t-tg').textContent=y.tg?'TG '+y.tg+' ('+y.host+')':'-';
    document.getElementById('t-state').textContent=y.state;
    document.getElementById('t-gw').textContent=y.gateway||'-';
    document.getElementById('t-pkts').textContent=y.pkt_in+' / '+y.pkt_out;
    document.getElementById('t-calls').textContent=y.rf_calls+' / '+y.net_calls;
    var now=Date.now()/1000,h=[];
    y.callers.forEach(function(c){var ago=c.epoch>1e9?Math.max(0,Math.round(now-c.epoch)):0;
      h.push('<div>'+(c.rf?'RF':'NET')+' <b>'+esc(c.call||c.id)+'</b> '+(c.call?c.id+' ':'')+'TG '+c.dst+' '+(ago<120?ago+'s':Math.round(ago/60)+'m')+(c.secs?', '+c.secs+'s':'')+'</div>');});
    document.getElementById('t-callers').innerHTML=h.length?h.join(''):'-';
  }).catch(function(){});
}
function tSave(){
  var b='code='+encodeURIComponent(document.getElementById('t-code').value.trim())+'&hang='+encodeURIComponent(document.getElementById('t-hang').value)+
    '&txl='+encodeURIComponent(document.getElementById('t-txl').value)+'&autolink='+document.getElementById('t-auto').checked+'&follow='+document.getElementById('t-follow').checked;
  post('/api/'+TK+'-settings',b).then(txt).then(function(){showAlert('Settings saved.');}).catch(showAlert);
}
tLoadList(0);tStatus();setInterval(tStatus,3000);
</script>
)TGJS";

  html += "</div>";
  html += getFooter();
  html += "</body></html>";
  return html;
}

#endif // WEB_MODE_TGREFL_H
