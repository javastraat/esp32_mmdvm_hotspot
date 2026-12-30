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
 * mode_bar.h - the bar at the top of every voice mode page (DMR, YSF, D-Star, M17, P25, NXDN)
 *
 * The same piece everywhere: is this page's mode the active one, and what is it doing.
 *   not active: "Active mode: YSF"                      [Make D-Star active]
 *   active:     "D-Star is active - linked to DCS001 C"  [Turn off]  (green / orange / red dot)
 * No mode is "home": switching to another mode is done on that mode's page or on the main page.
 * "Turn off" asks first: with no mode active the hotspot is silent.
 * Uses GET /api/mode-bar?mode=<key> and POST /api/mode-select (web_handlers_modes.cpp).
 */

#ifndef WEB_MODE_BAR_H
#define WEB_MODE_BAR_H

#include <Arduino.h>

// key: "dmr", "ysf", "dstar", "m17", "p25", "nxdn" (as /api/mode-select); name: shown to the user
inline String getModeBarHTML(const char *key, const char *name)
{
  String k = key, n = name;
  String html;
  html += "<div class='card' id='mb' style='margin:0 0 20px 0;display:flex;align-items:center;justify-content:space-between;"
          "gap:12px;flex-wrap:wrap;'>";
  html += "<div style='display:flex;align-items:center;gap:10px;flex-wrap:wrap;'>"
          "<span id='mb-dot' style='display:inline-block;width:14px;height:14px;border-radius:50%;background:#777;'></span>"
          "<b id='mb-title'>...</b><span id='mb-state'></span></div>";
  html += "<div><button class='btn btn-success' id='mb-on' style='display:none' onclick='mbSet(true)'>Make " + n +
          " active</button><button class='btn btn-danger' id='mb-off' style='display:none' onclick='mbSet(false)'>Turn off</button></div>";
  html += "</div>";
  html += "<script>(function(){var K='" + k + "',N='" + n + "';";
  html += R"MB(
var C={ok:'var(--ok-color)',warn:'var(--warn-color)',bad:'var(--bad-color)'};
function g(i){return document.getElementById(i);}
function upd(){
  fetch('/api/mode-bar?mode='+K).then(function(r){return r.json();}).then(function(j){
    var t,s='',dot='#777';
    if(j.switching){t='Switching mode...';}
    else if(j.on){t=N+' is active';s=j.state?' – '+j.state:'';dot=C[j.level]||C.warn;}
    else{t='Active mode: '+(j.active==='off'?'none (the hotspot is silent)':j.active_name);}
    g('mb-title').textContent=t;
    var st=g('mb-state');st.textContent=s;st.style.color=j.on&&j.level==='bad'?C.bad:'';st.style.fontWeight=j.on&&j.level==='bad'?'bold':'';
    g('mb-dot').style.background=dot;
    g('mb-on').style.display=j.on||j.switching?'none':'';
    g('mb-off').style.display=j.on&&!j.switching?'':'none';
  }).catch(function(){});
}
window.mbSet=function(on){
  function go(){
    fetch('/api/mode-select',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:'mode='+(on?K:'off')})
      .then(function(){upd();setTimeout(upd,1500);setTimeout(upd,4000);});
  }
  if(on)go();
  else uiConfirm('Turn off '+N+'?\n\nThe hotspot will be silent until you choose a mode again.',go);
};
upd();setInterval(upd,3000);
})();</script>)MB";
  return html;
}

#endif // WEB_MODE_BAR_H
