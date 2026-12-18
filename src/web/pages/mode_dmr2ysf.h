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
 * DMR > YSF cross mode page: the mode bar, state and counters, the YSF reflector (the YSF page's: search
 * and link here or there), the talkgroup the radio hears the reflector on, and the radio setup.
 * Uses /api/mode-bar, /api/mode-select, /api/dmr2ysf-* (web_handlers_dmr2ysf.cpp), /api/ysf-reflectors
 * and /api/ysf-link (web_handlers_modes.cpp).
 * The AMBE+2 conversion behind it is fernandofatech's (ysf2dmr_codec, from his CE fork).
 */
#ifndef WEB_MODE_DMR2YSF_H
#define WEB_MODE_DMR2YSF_H

#include <Arduino.h>
#include "src/web/include/html_out.h"
#include "src/web/include/styles.h"
#include "src/web/include/navigation.h"
#include "src/web/include/utils.h"
#include "src/web/include/mode_bar.h"
#include "src/mmdvm/mmdvm_mode.h"
#include "src/mmdvm/mmdvm_dmr2ysf.h"

String getModeDmr2YsfPageHTML()
{
  HtmlOut html;
  html.reserve(10000);
  html = "<!DOCTYPE html><html lang='en'><head>";
  html += "<meta charset='UTF-8'>"
          "<meta name='viewport' content='width=device-width, initial-scale=1.0'>"
          "<title>DMR &gt; YSF</title>";
  html += getSharedStyles();
  html += "</head><body>";
  html += getNavigation("mode-dmr2ysf");

  html += "<div class='container'>"
          "<h1>DMR &gt; YSF (cross mode)</h1>"
          "<p>Your DMR radio on a YSF reflector (or FCS room), both ways. No DMR network login is used while it runs. "
          "Stations on the reflector in DN are heard; VW / FR (full rate) needs a vocoder and stays silent.</p>"
          "<div id='x-msg' class='info' style='display:none;margin-bottom:15px;'></div>";
  html += getModeBarHTML("dmr2ysf", "DMR > YSF");
  html += "<div class='admin-grid'>";

  // Card 1: status
  html += "<div class='card'>"
          "<h3>Cross mode status</h3>"
          "<div class='metric'><span class='metric-label'>Reflector:</span><span class='metric-value' id='x-refl'>-</span></div>"
          "<div class='metric'><span class='metric-label'>Link:</span><span class='metric-value' id='x-link'>-</span></div>"
          "<div class='metric'><span class='metric-label'>Radio hears it on:</span><span class='metric-value' id='x-rtg'>-</span></div>"
          "<div class='metric'><span class='metric-label'>Now:</span><span class='metric-value' id='x-now'>-</span></div>"
          "<div class='metric'><span class='metric-label'>Calls (radio / reflector):</span><span class='metric-value' id='x-calls'>-</span></div>"
          "<div class='metric'><span class='metric-label'>Reflector frames not in DN:</span><span class='metric-value' id='x-notdn'>-</span></div>"
          "<div class='metric'><span class='metric-label'>Note:</span><span class='metric-value' id='x-note'>-</span></div>"
          "</div>";

  // Card 2: reflector (as on the YSF page: the whole list, country, favourites, a host by hand)
  html += R"XR(
<div class='card'>
<h3>YSF reflector</h3>
<p style='font-size:0.85em;opacity:0.8;'>The same reflector as the YSF page (FCS rooms are picked there).</p>
<div class='metric'><input id='x-q' type='text' placeholder='Search name, description or number' style='width:100%' oninput='xFilter()'></div>
<div class='metric'><span class='metric-label'>Country:</span><select id='x-cc' onchange='xFilter()'><option value='*'>All</option></select></div>
<div class='metric'><span class='metric-label'>Favourites only:</span><label class='switch'><input type='checkbox' id='x-fav' onchange='xFilter()'><span class='slider'></span></label></div>
<p id='x-liststate' style='font-size:0.85em;opacity:0.8;'>Loading the reflector list...</p>
<div id='x-list' style='max-height:320px;overflow-y:auto;'></div>
<h4 style='margin-top:15px;'>Reflector not in the list</h4>
<div class='metric'><span class='metric-label'>Host:</span><input id='x-host' type='text' maxlength='47' placeholder='ysf.example.org'></div>
<div class='metric'><span class='metric-label'>Port:</span><input id='x-port' type='text' maxlength='5' value='42000'></div>
<div class='metric'><span class='metric-label'>Name:</span><input id='x-name' type='text' maxlength='16' placeholder='optional'></div>
<button class='btn btn-success' type='button' onclick='xLinkHost()'>Link</button>
</div>
)XR";

  // Card 3: talkgroup on the radio + setup
  html += "<div class='card'>"
          "<h3>Radio setup</h3>"
          "<p>1. Pick the reflector here and make DMR &gt; YSF the active mode (the bar at the top).</p>"
          "<p>2. Call a talkgroup on time slot 2 with your DMR radio: the call goes to the reflector with your callsign.</p>"
          "<p>3. The reflector comes back on the talkgroup you called last (TG 9 until then):</p>";
  html += "<div class='metric'><span class='metric-label'>Talkgroup:</span><input id='x-tg' type='text' maxlength='8' inputmode='numeric' value='" +
          String(dmr2ysfRadioTg) + "'></div>";
  html += "<button class='btn btn-success' type='button' onclick='xSetTg()'>Use this talkgroup</button>"
          "<p style='font-size:0.85em;opacity:0.8;'>Put it in the radio's RX group list. A YSF caller shows with their DMR ID when "
          "radioid.net knows the callsign (from their second call), else with the hotspot's ID; the Talker Alias shows the callsign.</p>"
          "</div>";

  html += "</div>";  // admin-grid

  html += R"XJS(
<script>
function showAlert(m){var e=document.getElementById('x-msg');e.textContent=m;e.style.display='';clearTimeout(e._t);e._t=setTimeout(function(){e.style.display='none';},6000);}
function post(u,b){return fetch(u,{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:b||''});}
function esc(s){return String(s).replace(/[&<>"']/g,function(c){return{'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c];});}
function txt(r){return r.text().then(function(t){if(!r.ok)throw t;return t;});}
function xLink(id){post('/api/ysf-link','id='+id).then(txt).then(function(t){showAlert(t);setTimeout(xStatus,1500);}).catch(showAlert);}
function xSetTg(){post('/api/dmr2ysf-tg','tg='+encodeURIComponent(document.getElementById('x-tg').value.trim())).then(txt).then(function(t){showAlert(t);setTimeout(xStatus,800);}).catch(showAlert);}
var xItems=[];
function pad5(n){return ('0000'+n).slice(-5);}
function xLinkHost(){
  var h=document.getElementById('x-host').value.trim(),p=document.getElementById('x-port').value.trim(),n=document.getElementById('x-name').value.trim();
  if(!h){showAlert('Enter the host of the reflector');return;}
  post('/api/ysf-link','host='+encodeURIComponent(h)+'&port='+encodeURIComponent(p)+'&name='+encodeURIComponent(n)).then(txt).then(function(t){showAlert(t);setTimeout(xStatus,1500);}).catch(showAlert);
}
function xFav(id,el){post('/api/ysf-fav','id='+id).then(function(r){return r.json();}).then(function(j){
  for(var i=0;i<xItems.length;i++)if(xItems[i].id==id)xItems[i].fav=j.fav;el.textContent=j.fav?'★':'☆';});}
function xFilter(){
  var q=document.getElementById('x-q').value.trim().toLowerCase(),cc=document.getElementById('x-cc').value,fo=document.getElementById('x-fav').checked;
  var out=[],n=0;
  for(var i=0;i<xItems.length&&n<150;i++){var r=xItems[i];
    if(fo&&!r.fav)continue;
    if(cc!=='*'){var p=/^[A-Za-z]{2}-/.test(r.name)?r.name.slice(0,2).toUpperCase():'';if(p!==cc)continue;}
    if(q&&(r.name+' '+r.desc+' '+pad5(r.id)).toLowerCase().indexOf(q)<0)continue;
    n++;out.push('<div class="metric"><span class="metric-label"><a href="#" onclick="xFav('+r.id+',this);return false;" style="text-decoration:none">'+(r.fav?'★':'☆')+'</a> '+pad5(r.id)+' <b>'+esc(r.name)+'</b> <span style="opacity:0.7">'+esc(r.desc)+'</span></span><button class="btn btn-success" style="padding:2px 10px" onclick="xLink('+r.id+')">Link</button></div>');}
  document.getElementById('x-list').innerHTML=out.length?out.join(''):(xItems.length?'<p style="opacity:0.7">No reflector found.</p>':'');
}
function xLoadList(off){
  fetch('/api/ysf-reflectors?off='+(off||0)).then(function(r){return r.json();}).then(function(j){
    var st=document.getElementById('x-liststate');
    if(j.state!=='ready'){st.textContent=j.state==='failed'?'The reflector list could not be downloaded.':'Loading the reflector list...';setTimeout(xLoadList,3000);return;}
    if(!off){
      xItems=[];
      var s=document.getElementById('x-cc');
      j.countries.forEach(function(c){var o=document.createElement('option');o.value=c.cc;o.textContent=(c.cc||'?')+' ('+c.n+')';s.appendChild(o);});
    }
    xItems=xItems.concat(j.items);
    xFilter();
    if(j.next>0)xLoadList(j.next);else st.textContent='';
  }).catch(function(){setTimeout(function(){xLoadList(off);},5000);});
}
function xStatus(){
  fetch('/api/dmr2ysf-status').then(function(r){return r.json();}).then(function(x){
    document.getElementById('x-refl').textContent=x.reflector||'none chosen yet';
    document.getElementById('x-link').textContent=x.active?(x.linked?'Linked':x.state):'Standby (links when this mode is active)';
    document.getElementById('x-rtg').textContent='TG '+x.radio_tg+' (TS2)';
    document.getElementById('x-now').textContent=x.rf?'radio talking (DMR > YSF)':x.net?(x.net_call+' on the radio (YSF > DMR)'):'idle';
    document.getElementById('x-calls').textContent=x.rf_calls+' / '+x.net_calls;
    document.getElementById('x-notdn').textContent=x.not_dn;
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

#endif // WEB_MODE_DMR2YSF_H
