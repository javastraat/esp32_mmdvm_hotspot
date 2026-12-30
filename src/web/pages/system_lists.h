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
 * system_lists.h - Server Lists page (/system-lists): every list the hotspot downloads (DMR masters,
 * BrandMeister talkgroups, XLX, YSF, FCS, M17, P25, NXDN) with its size, age and state, and a
 * Refresh button per list and for all. Downloads only run while the radio is quiet and enough RAM
 * is free (system_dirgate.h); the line above the table says why one is waiting. Optional: pause DMR
 * (log out of the network) while a list downloads.
 */
#ifndef WEB_SYSTEM_LISTS_H
#define WEB_SYSTEM_LISTS_H

#include <Arduino.h>
#include "src/web/include/html_out.h"
#include "src/web/include/styles.h"
#include "src/web/include/navigation.h"

String getSystemListsPageHTML()
{
  HtmlOut html;
  html.reserve(6000);
  html = "<!DOCTYPE html><html lang='en'><head>";
  html += "<meta charset='UTF-8'>"
          "<meta name='viewport' content='width=device-width, initial-scale=1.0'>";
  html += "<title>Server Lists</title>";
  html += getSharedStyles();
  html += "</head><body>";
  html += getNavigation("system-lists");
  html += "<div class='container'>";
  html += "<h1>Server Lists</h1>"
          "<p>The lists the hotspot downloads: DMR masters, BrandMeister talkgroup names and the reflectors of "
          "the other modes. Each is kept in LittleFS and refreshed after 7 days (band conditions, when they are on: every 3 hours). A download only runs while "
          "the radio is quiet and enough memory is free, one list at a time; after a failed download the "
          "next try waits 10 min, 30 min, 1 h, 3 h, then 6 h.</p>";
  html += "<div id='l-msg' class='info' style='display:none;margin-bottom:15px;'></div>";
  html += R"LISTS(
<div class='card'>
<h3>Lists</h3>
<div class='metric'><span class='metric-label'>Downloads now:</span><span class='metric-value' id='l-gate'>-</span></div>
<div style='overflow-x:auto;'>
<table style='width:100%;border-collapse:collapse;font-size:0.9em;'>
<thead><tr style='text-align:left;border-bottom:1px solid rgba(128,128,128,0.4);'>
<th style='padding:6px;'>List</th><th style='padding:6px;'>Entries</th><th style='padding:6px;'>Downloaded</th>
<th style='padding:6px;'>Status</th><th style='padding:6px;'></th></tr></thead>
<tbody id='l-rows'><tr><td colspan='5' style='padding:6px;'>Loading...</td></tr></tbody>
</table>
</div>
<button class='btn btn-success' onclick='lRefresh("all")'>Refresh all</button>
</div>
<div class='card'>
<h3>DMR during downloads</h3>
<div class='metric'><span class='metric-label'>Pause DMR during list downloads:</span><label class='switch'><input type='checkbox' id='l-pause' onchange='lPause(this.checked)'><span class='slider'></span></label></div>
<div class='metric'><span class='metric-label'>DMR right now:</span><span class='metric-value' id='l-paused'>-</span></div>
<p style='font-size:0.85em;opacity:0.8;'>On: the hotspot logs out of the DMR network before the first download and logs in again a few seconds after the last one (at most 3 minutes). Calls are missed during that time, but the download has the memory and the network to itself. Off by default. Not used with UniversalMesh as the DMR source or when another mode is active.</p>
</div>
<script>
function le(s){return String(s).replace(/[&<>"']/g,function(c){return{'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c];});}
function lDate(e){
  if(!e) return '-';
  var d=new Date(e*1000), p=function(n){return (n<10?'0':'')+n;};
  return d.getFullYear()+'-'+p(d.getMonth()+1)+'-'+p(d.getDate())+' '+p(d.getHours())+':'+p(d.getMinutes());
}
function lMin(s){ return s>=3600 ? Math.round(s/360)/10+' h' : Math.max(1,Math.round(s/60))+' min'; }
var lWhy='';
function lStatus(it){
  if(it.running) return '<span style="color:var(--link-color);">&#8987; downloading</span>';
  if(it.waiting) return '<span style="color:var(--warn-color);">&#9208; waiting</span>'+(lWhy?'<br><small>'+le(lWhy)+'</small>':'<br><small>next in the queue</small>');
  if(it.fails && it.retry>0){
    var t='<span style="color:var(--bad-color);">&#10060; failed'+(it.http?' (HTTP '+it.http+')':'')+'</span>';
    return t+'<br><small>next try in '+lMin(it.retry)+(it.count?', the saved list stays':'')+'</small>';
  }
  if(it.state=='loading') return '<span style="color:var(--link-color);">&#8987; asked</span>';
  if(it.state=='ready') return '<span style="color:var(--ok-color);">&#9989; ok</span>';
  if(it.state=='built-in') return '<span style="opacity:0.8;">built-in list</span>';
  if(it.state=='failed') return '<span style="color:var(--bad-color);">&#10060; failed'+(it.http?' (HTTP '+it.http+')':'')+'</span>';
  return '<span style="opacity:0.7;">not loaded (loads when its page or mode is used)</span>';
}
function lLoad(){
  fetch('/api/lists-status').then(function(r){return r.json();}).then(function(j){
    lWhy=j.why||'';
    var g=document.getElementById('l-gate');
    g.textContent = j.why ? 'waiting: '+j.why : 'allowed (radio quiet, memory ok)';
    g.style.color = j.why ? 'var(--warn-color)' : 'var(--ok-color)';
    var pz=document.getElementById('l-pause'); if(document.activeElement!==pz) pz.checked=j.pause;
    var pd=document.getElementById('l-paused'); pd.textContent=j.paused?'paused for a download':'connected as usual'; pd.style.color=j.paused?'var(--warn-color)':'';
    var h='';
    j.items.forEach(function(it){
      h+='<tr style="border-bottom:1px solid rgba(128,128,128,0.2);">'
        +'<td style="padding:6px;">'+le(it.name)+'</td>'
        +'<td style="padding:6px;">'+(it.count?it.count.toLocaleString():'-')+'</td>'
        +'<td style="padding:6px;">'+lDate(it.epoch)+'</td>'
        +'<td style="padding:6px;">'+lStatus(it)+'</td>'
        +'<td style="padding:6px;"><button class="btn btn-secondary" style="padding:3px 10px;margin:0;" onclick="lRefresh('+it.id+')"'
        +(it.running?' disabled':'')+'>Refresh</button></td></tr>';
    });
    document.getElementById('l-rows').innerHTML=h;
  }).catch(function(){});
}
function lRefresh(id){
  var b=new URLSearchParams(); b.append('id',id);
  fetch('/api/lists-refresh',{method:'POST',body:b}).then(function(r){return r.text();}).then(function(t){
    var m=document.getElementById('l-msg'); m.textContent=t; m.style.display='block';
    setTimeout(function(){m.style.display='none';},5000);
    lLoad();
  });
}
function lPause(on){
  var b=new URLSearchParams(); b.append('on',on?'1':'0');
  fetch('/api/lists-pause',{method:'POST',body:b}).then(function(r){return r.text();}).then(function(t){
    var m=document.getElementById('l-msg'); m.textContent=t; m.style.display='block';
    setTimeout(function(){m.style.display='none';},5000);
  });
}
lLoad(); setInterval(lLoad,3000);
</script>
)LISTS";
  html += "</div>";
  html += getFooter();
  html += "</body></html>";
  return html;
}

#endif // WEB_SYSTEM_LISTS_H
