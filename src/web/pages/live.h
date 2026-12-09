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
 * live.h - Live View page: the TFT caller screen (world map, great-circle arc, caller panel),
 * redrawn in the browser from the same data (/api/dmr-activity) instead of mirroring pixels —
 * so it looks sharp at any size and also works on OLED-only boards, which have no map today.
 * Layout mirrors drawCallView() in src/display/tft_display.cpp.
 */

#ifndef WEB_LIVE_H
#define WEB_LIVE_H

#include <Arduino.h>
#include "src/web/include/html_out.h"
#include "src/web/include/styles.h"
#include "src/web/include/navigation.h"
#include "src/web/include/utils.h"
#include "src/web/include/country_codes.h"
#include "src/web/include/worldmap_svg.h"

String getLivePageHTML()
{
  extern String userCallsign;
  HtmlOut html;
  html.reserve(14000);
  html = "<!DOCTYPE html><html><head><meta charset='UTF-8'><meta name='viewport' content='width=device-width, initial-scale=1.0'><title>Live View - " + userCallsign + "</title>";
  html += getSharedStyles();

  html += "<style>";
  html += "body{overflow-x:hidden}";
  html += ".live-wrap{display:flex;flex-direction:column;gap:12px;padding:24px 3vw 12px;width:100%;box-sizing:border-box}";
  html += ".live-topbar{display:flex;align-items:center;justify-content:space-between;background:var(--bg-secondary);border:1px solid var(--border-color);border-radius:8px;padding:10px 16px}";
  html += ".live-call{font-size:1.4em;font-weight:bold;letter-spacing:2px;color:var(--text-primary)}";
  html += "#live-badge{font-size:1em;padding:6px 18px;border-radius:14px;color:#fff;background:#555;font-weight:bold}";
  html += ".live-body{display:flex;gap:12px;flex-wrap:wrap;min-height:64vh}";
  html += ".live-map-card{display:flex;flex-direction:column;flex:3 1 480px;background:var(--bg-secondary);border:1px solid var(--border-color);border-radius:8px;padding:10px;min-width:280px}";
  html += "#live-map{flex:1;min-height:0;width:100%;display:block;background:#0b1620;border-radius:4px}";
  html += "#live-map path{fill:#2d4b5a}";
  html += "#live-route{margin-top:8px;font-size:0.95em;color:var(--text-secondary)}";
  html += ".live-fs-btn{background:var(--bg-secondary);border:1px solid var(--border-color);color:var(--text-primary);border-radius:6px;padding:4px 10px;cursor:pointer}";
  // Right sidebar: recent-callers feed (narrow column, so a stacked list reads better than a table)
  html += ".live-sidebar{display:flex;flex-direction:column;flex:1 1 260px;background:var(--bg-secondary);border:1px solid var(--border-color);border-radius:8px;padding:12px 16px;min-width:220px;overflow-y:auto}";
  html += ".live-sidebar h3{margin:0 0 8px 0;font-size:0.8em;letter-spacing:1px;text-transform:uppercase;color:var(--text-secondary)}";
  html += ".live-hist-row{padding:7px 0;border-top:1px solid var(--border-color)}";
  html += ".live-hist-row:first-child{border-top:none}";
  html += ".live-hist-time{color:var(--text-secondary);font-size:0.8em;float:right}";
  html += ".live-hist-call{font-weight:bold}";
  html += ".live-hist-sub{color:var(--text-secondary);font-size:0.85em;margin-top:2px}";
  // Full-width strip under the map: the single current/last-heard caller, spread across the width
  html += ".live-caller-card{display:flex;align-items:center;gap:22px;flex-wrap:wrap;background:var(--bg-secondary);border:1px solid var(--border-color);border-radius:8px;padding:14px 20px}";
  html += "#live-panel-flag{font-size:2.4em;line-height:1}";
  html += "#live-panel-call{font-size:1.6em;font-weight:bold;color:var(--text-primary)}";
  html += "#live-panel-sub{color:var(--text-secondary);margin-top:4px;line-height:1.4}";
  html += "#live-panel-bottom{margin-left:auto;font-size:1.2em;font-weight:bold}";
  // Fullscreen: hide the nav bar (requestFullscreen() targets <html>, so its descendants match
  // :fullscreen) but keep the footer/copyright — body itself becomes the 100vh flex column (topbar,
  // map, caller-card, footer), with live-wrap+live-body as the flexible remainder, so everything
  // (footer included) always fits in the viewport with no scrolling, however tall the other pieces
  // happen to render.
  html += ":fullscreen .navbar,:-webkit-full-screen .navbar{display:none}";
  // body{padding-top:50px} (shared styles.h) reserves space for the fixed navbar — still applies
  // even though the navbar itself is hidden above, so it must be cleared here too or fullscreen
  // ends up 50px taller than the viewport and scrolls
  html += ":fullscreen body,:-webkit-full-screen body{padding-top:0;height:100vh;display:flex;flex-direction:column;overflow:hidden}";
  html += ":fullscreen .live-wrap,:-webkit-full-screen .live-wrap{flex:1;min-height:0;overflow:hidden}";
  html += ":fullscreen .live-body,:-webkit-full-screen .live-body{flex:1;min-height:0}";
  html += "</style>";
  html += "</head><body>";

  html += getNavigation("live");

  html += "<div class='live-wrap'>";
  html += "<div class='live-topbar'>";
  html += "<span class='live-call'>" + userCallsign + "</span>";
  html += "<span id='live-badge'>LISTENING</span>";
  html += "<button id='live-fs-btn' class='live-fs-btn' onclick='liveFullscreen()'>&#x26F6; Fullscreen</button>";
  html += "</div>";

  html += "<div class='live-body'>";
  html += "<div class='live-map-card'>";
  html += "<svg id='live-map' viewBox='" + String(WORLDMAP_SVG_VIEWBOX) + "' preserveAspectRatio='xMidYMid meet'>";
  html += "<path d='" + String(WORLDMAP_SVG_PATH) + "' fill-rule='evenodd'/>";
  html += "<path id='live-borders' d='" + String(WORLDMAP_SVG_BORDERS) + "' fill='none' stroke='rgba(255,255,255,0.22)' stroke-width='0.15'/>";
  html += "<g id='live-arc'></g>";
  html += "<circle id='live-own-dot' r='1.8' fill='#2ecc71' visibility='hidden'></circle>";
  html += "<circle id='live-caller-pulse' r='3' fill='none' stroke='#e67e22' stroke-width='0.6' visibility='hidden'></circle>";
  html += "<circle id='live-caller-dot' r='1.8' fill='#e67e22' visibility='hidden'></circle>";
  html += "</svg>";
  html += "<div id='live-route'></div>";
  html += "</div>";

  html += "<div class='live-sidebar'>";
  html += "<h3>Recent Callers</h3>";
  html += "<div id='live-history-list'><div style='color:var(--text-secondary);padding:6px 0;'>No calls yet</div></div>";
  html += "</div>"; // live-sidebar
  html += "</div>"; // live-body

  html += "<div class='live-caller-card'>";
  html += "<div id='live-panel-flag'></div>";
  html += "<div>";
  html += "<div id='live-panel-call'>LISTENING</div>";
  html += "<div id='live-panel-sub'>Waiting for the first call</div>";
  html += "</div>";
  html += "<div id='live-panel-bottom'></div>";
  html += "</div>"; // live-caller-card
  html += "</div>"; // live-wrap

  html += getFooter();

  html += "<script>";
  html += getCountryFlagJS();

  // Great-circle arc: same vector-slerp sampling as drawGreatCircle() in tft_display.cpp,
  // split into separate segments across the +/-180 longitude seam
  html += "function greatCircleSegments(lat1,lon1,lat2,lon2){";
  html += "  function toVec(lat,lon){var la=lat*Math.PI/180,lo=lon*Math.PI/180;return [Math.cos(la)*Math.cos(lo),Math.cos(la)*Math.sin(lo),Math.sin(la)];}";
  html += "  var va=toVec(lat1,lon1), vb=toVec(lat2,lon2);";
  html += "  var dot=Math.max(-1,Math.min(1, va[0]*vb[0]+va[1]*vb[1]+va[2]*vb[2]));";
  html += "  var omega=Math.acos(dot);";
  html += "  if(omega<1e-4) return [];";
  html += "  var STEPS=48, segs=[[]], prevLon=null;";
  html += "  for(var i=0;i<=STEPS;i++){";
  html += "    var t=i/STEPS;";
  html += "    var s1=Math.sin((1-t)*omega)/Math.sin(omega), s2=Math.sin(t*omega)/Math.sin(omega);";
  html += "    var v=[s1*va[0]+s2*vb[0], s1*va[1]+s2*vb[1], s1*va[2]+s2*vb[2]];";
  html += "    var lat=Math.asin(Math.max(-1,Math.min(1,v[2])))*180/Math.PI;";
  html += "    var lon=Math.atan2(v[1],v[0])*180/Math.PI;";
  html += "    if(prevLon!==null && Math.abs(lon-prevLon)>180) segs.push([]);";
  html += "    segs[segs.length-1].push(lon+','+(-lat));";
  html += "    prevLon=lon;";
  html += "  }";
  html += "  return segs;";
  html += "}";

  html += "var SVGNS='http://www.w3.org/2000/svg';";
  // Markers/strokes are drawn in the same degree-space as the map, so at a given screen size their
  // apparent pixel size is proportional to how many degrees the current viewBox spans — scale them
  // down by (currentSpan / fullWorldSpan) so a zoomed-in view doesn't blow a 1.8deg dot up to 75px.
  html += "function zoomScale(){ return curViewBox[2]/dvb[2]; }";
  html += "function updateArc(ownLat,ownLon,callerLat,callerLon,live){";
  html += "  var g=document.getElementById('live-arc'); g.innerHTML='';";
  html += "  if(ownLat===null||ownLon===null||callerLat===null||callerLon===null) return;";
  html += "  var segs=greatCircleSegments(ownLat,ownLon,callerLat,callerLon);";
  html += "  var sc=zoomScale(), sw=0.6*sc, d1=2*sc, d2=1.5*sc;";
  html += "  for(var i=0;i<segs.length;i++){";
  html += "    if(segs[i].length<2) continue;";
  html += "    var pl=document.createElementNS(SVGNS,'polyline');";
  html += "    pl.setAttribute('points',segs[i].join(' '));";
  html += "    pl.setAttribute('fill','none');";
  html += "    pl.setAttribute('stroke', live?'#e67e22':'#8a6a3a');";
  html += "    pl.setAttribute('stroke-width',sw);";
  html += "    pl.setAttribute('stroke-dasharray',d1+','+d2);";
  html += "    g.appendChild(pl);";
  html += "  }";
  html += "}";

  // Auto-zoom: when own + caller are close together (same region), a whole-world view puts their
  // dots right next to each other with nothing useful around them, so zoom the viewBox to fit both
  // instead — but only when they're close; a long-distance call still shows the full arc.
  html += "var DEFAULT_VIEWBOX='" + String(WORLDMAP_SVG_VIEWBOX) + "';";
  html += "var dvb=DEFAULT_VIEWBOX.split(' ').map(Number);";
  html += "var mapAspect=dvb[2]/dvb[3];";
  html += "var ZOOM_THRESHOLD_DEG=14;";  // ~1550 km at the equator; farther apart, show the whole world
  html += "var ZOOM_MIN_SPAN_LON=12;";   // never zoom in tighter than this (land outline has no finer detail)
  html += "var ZOOM_PADDING=2.4;";       // margin around the two points, as a multiple of their raw span
  html += "var curViewBox=dvb.slice(), zoomTarget=dvb.slice(), zoomKey=null, zoomAnim=null;";
  html += "function angularSepDeg(lat1,lon1,lat2,lon2){";
  html += "  function toVec(lat,lon){var la=lat*Math.PI/180,lo=lon*Math.PI/180;return [Math.cos(la)*Math.cos(lo),Math.cos(la)*Math.sin(lo),Math.sin(la)];}";
  html += "  var va=toVec(lat1,lon1), vb=toVec(lat2,lon2);";
  html += "  return Math.acos(Math.max(-1,Math.min(1, va[0]*vb[0]+va[1]*vb[1]+va[2]*vb[2])))*180/Math.PI;";
  html += "}";
  html += "function computeZoomBox(ownLat,ownLon,callerLat,callerLon){";
  html += "  var lon2=callerLon; if(Math.abs(lon2-ownLon)>180) lon2 += (lon2<ownLon?360:-360);";
  html += "  var minX=Math.min(ownLon,lon2), maxX=Math.max(ownLon,lon2);";
  html += "  var minY=Math.min(-ownLat,-callerLat), maxY=Math.max(-ownLat,-callerLat);";
  html += "  var cx=(minX+maxX)/2, cy=(minY+maxY)/2;";
  // Both the longitude gap and the latitude gap must fit inside the box — deriving spanY from
  // spanX alone (ignoring the actual lat delta) can leave a point outside the box vertically when
  // the two sites are mostly north-south apart (e.g. same longitude, very different latitude)
  html += "  var spanXFromLon=Math.max(maxX-minX, ZOOM_MIN_SPAN_LON)*ZOOM_PADDING;";
  html += "  var spanXFromLat=Math.max(maxY-minY, ZOOM_MIN_SPAN_LON/mapAspect)*ZOOM_PADDING*mapAspect;";
  html += "  var spanX=Math.max(spanXFromLon, spanXFromLat);";
  html += "  var spanY=spanX/mapAspect;";
  html += "  return [cx-spanX/2, cy-spanY/2, spanX, spanY];";
  html += "}";
  html += "function setViewBoxTarget(vb){";
  html += "  zoomTarget=vb;";
  html += "  if(zoomAnim) return;";
  html += "  var start=curViewBox.slice(), t0=performance.now(), DUR=700;";
  html += "  function step(now){";
  html += "    var t=Math.min(1,(now-t0)/DUR), e=t<0.5?2*t*t:-1+(4-2*t)*t;";
  html += "    for(var i=0;i<4;i++) curViewBox[i]=start[i]+(zoomTarget[i]-start[i])*e;";
  html += "    var m=document.getElementById('live-map'); if(m) m.setAttribute('viewBox',curViewBox.join(' '));";
  html += "    var sc=zoomScale();";
  html += "    var od=document.getElementById('live-own-dot'); if(od) od.setAttribute('r',1.8*sc);";
  html += "    var cd=document.getElementById('live-caller-dot'); if(cd) cd.setAttribute('r',1.8*sc);";
  html += "    var bd=document.getElementById('live-borders'); if(bd) bd.setAttribute('stroke-width',0.15*sc);";
  html += "    if(t<1){ zoomAnim=requestAnimationFrame(step); } else { zoomAnim=null; }";
  html += "  }";
  html += "  zoomAnim=requestAnimationFrame(step);";
  html += "}";
  html += "function updateZoom(ownLat,ownLon,callerLat,callerLon,key){";
  html += "  if(key===zoomKey) return;";
  html += "  zoomKey=key;";
  html += "  if(ownLat===null||ownLon===null||callerLat===null||callerLon===null||callerLat===undefined){ setViewBoxTarget(dvb.slice()); return; }";
  html += "  var sep=angularSepDeg(ownLat,ownLon,callerLat,callerLon);";
  html += "  setViewBoxTarget(sep<=ZOOM_THRESHOLD_DEG ? computeZoomBox(ownLat,ownLon,callerLat,callerLon) : dvb.slice());";
  html += "}";

  html += "function fmtSec(s) { return Math.floor(s/60)+':'+(s%60<10?'0':'')+(s%60); }";
  html += "var pulsePhase=0;";
  html += "setInterval(function(){";
  html += "  pulsePhase=(pulsePhase+1)%8;";
  html += "  var p=document.getElementById('live-caller-pulse');";
  html += "  if(p && p.getAttribute('visibility')==='visible'){";
  html += "    var sc=zoomScale();";
  html += "    p.setAttribute('r', (2.5+Math.abs(4-pulsePhase)*0.5)*sc);";
  html += "    p.setAttribute('stroke-width', 0.6*sc);";
  html += "  }";
  html += "}, 250);";

  html += "function liveFullscreen(){";
  html += "  if(!document.fullscreenElement && document.documentElement.requestFullscreen) document.documentElement.requestFullscreen();";
  html += "  else if(document.fullscreenElement && document.exitFullscreen) document.exitFullscreen();";
  html += "}";
  html += "document.addEventListener('fullscreenchange', function(){";
  html += "  var btn=document.getElementById('live-fs-btn');";
  html += "  if(btn) btn.innerHTML = document.fullscreenElement ? '&#x26F6; Exit fullscreen' : '&#x26F6; Fullscreen';";
  html += "});";

  // Recent-callers feed in the sidebar, from the same history[] the Home page uses
  html += "function renderLiveHistory(history){";
  html += "  var list=document.getElementById('live-history-list');";
  html += "  if(!history || !history.length){ list.innerHTML='<div style=\"color:var(--text-secondary);padding:6px 0;\">No calls yet</div>'; return; }";
  html += "  var rows='';";
  html += "  for(var i=0;i<Math.min(history.length,6);i++){";
  html += "    var h=history[i];";
  html += "    var flag=countryFlag(h.country||'');";
  html += "    var dir = h.rf ? '<span style=\"background:#28a745;color:#fff;border-radius:3px;padding:0 4px;font-size:0.7em;\">RF</span>' : '<span style=\"background:#6c757d;color:#fff;border-radius:3px;padding:0 4px;font-size:0.7em;\">NET</span>';";
  html += "    var tg = (h.mode && h.mode!=='dmr') ? (h.mode.toUpperCase()+' '+(h.dest||'')) : (h.tg ? ((h.group?'TG ':'')+h.tg) : '');";
  html += "    rows += '<div class=\"live-hist-row\">';";
  html += "    rows += '<span class=\"live-hist-time\">'+(h.time||'').substring(0,5)+'</span>';";
  html += "    rows += '<span class=\"live-hist-call\">'+(flag?flag+' ':'')+(h.callsign||'')+'</span>';";
  html += "    rows += '<div class=\"live-hist-sub\">'+[h.name,[h.city,h.country].filter(Boolean).join(', ')].filter(Boolean).join(' &middot; ')+'</div>';";
  html += "    rows += '<div class=\"live-hist-sub\">'+tg+' '+dir+'</div>';";
  html += "    rows += '</div>';";
  html += "  }";
  html += "  list.innerHTML=rows;";
  html += "}";

  html += "function pollLive(){";
  html += "  if(document.hidden){ setTimeout(pollLive,1000); return; }";
  html += "  var ac=new AbortController(); var to=setTimeout(function(){ac.abort();},8000);";
  html += "  fetch('/api/dmr-activity',{signal:ac.signal}).then(function(r){if(!r.ok) throw new Error('HTTP '+r.status); return r.json();}).then(function(d){";
  html += "    var h0 = (d.history && d.history.length) ? d.history[0] : null;";
  html += "    var live = !!d.active;";
  html += "    var cur = live ? d.current : h0;";
  html += "    var empty = !live && !h0;";
  html += "    var badge=document.getElementById('live-badge');";
  html += "    if(live && d.current.rf){ badge.textContent='RF → NET'; badge.style.background='#28a745'; }";
  html += "    else if(live){ badge.textContent='ON AIR'; badge.style.background='#dc3545'; }";
  html += "    else { badge.textContent='IDLE'; badge.style.background='#555'; }";
  html += "    var callEl=document.getElementById('live-panel-call');";
  html += "    var subEl=document.getElementById('live-panel-sub');";
  html += "    var botEl=document.getElementById('live-panel-bottom');";
  html += "    var flagEl=document.getElementById('live-panel-flag');";
  html += "    var routeEl=document.getElementById('live-route');";
  html += "    if(empty){";
  html += "      callEl.textContent='LISTENING'; callEl.style.color='var(--text-secondary)';";
  html += "      subEl.textContent='Waiting for the first call'; botEl.textContent=''; flagEl.textContent='';";
  html += "      routeEl.textContent=''; routeEl.style.opacity='1';";
  html += "    } else {";
  html += "      callEl.textContent=cur.callsign||'?'; callEl.style.color = live ? '#28a745' : 'var(--text-primary)';";
  html += "      var loc=[cur.city,cur.state,cur.country].filter(Boolean).join(', ');";
  html += "      subEl.innerHTML=[cur.name,loc].filter(Boolean).join('<br>');";
  html += "      flagEl.textContent=countryFlag(cur.country||'');";
  html += "      if(live){ botEl.textContent=fmtSec(d.elapsed||0); botEl.style.color='#28a745'; }";
  html += "      else { botEl.textContent='LAST HEARD '+((cur.time||'').substring(0,5)); botEl.style.color='var(--text-secondary)'; }";
  html += "      var route = (cur.mode && cur.mode!=='dmr') ? (cur.mode.toUpperCase()+' '+(cur.dest||'')) : ((cur.group?'TG ':'PRIV ')+(cur.tg||'')+(cur.slot?'  TS'+cur.slot:''));";
  html += "      routeEl.textContent = (live?'':'Last: ')+route;";
  html += "      routeEl.style.opacity = live ? '1' : '0.55';";
  html += "    }";
  html += "    var ownLat=(d.ownLat!==undefined && d.ownLat!==null)?d.ownLat:null;";
  html += "    var ownLon=(d.ownLon!==undefined && d.ownLon!==null)?d.ownLon:null;";
  html += "    var callerLat = (!empty && cur.lat!==undefined) ? cur.lat : null;";
  html += "    var callerLon = (!empty && cur.lon!==undefined) ? cur.lon : null;";
  html += "    var ownDot=document.getElementById('live-own-dot');";
  html += "    var callerDot=document.getElementById('live-caller-dot');";
  html += "    var callerPulse=document.getElementById('live-caller-pulse');";
  html += "    if(ownLat!==null){ ownDot.setAttribute('cx',ownLon); ownDot.setAttribute('cy',-ownLat); ownDot.setAttribute('visibility','visible'); }";
  html += "    else ownDot.setAttribute('visibility','hidden');";
  html += "    if(callerLat!==null && callerLat!==undefined){";
  html += "      callerDot.setAttribute('cx',callerLon); callerDot.setAttribute('cy',-callerLat); callerDot.setAttribute('visibility','visible');";
  html += "      callerPulse.setAttribute('cx',callerLon); callerPulse.setAttribute('cy',-callerLat);";
  html += "      callerPulse.setAttribute('visibility', live ? 'visible' : 'hidden');";
  html += "    } else { callerDot.setAttribute('visibility','hidden'); callerPulse.setAttribute('visibility','hidden'); }";
  html += "    if(!empty && ownLat!==null && callerLat!==null && callerLat!==undefined){";
  // Approximate — great-circle distance between the hotspot's set location and the caller's
  // country centroid (not the caller's actual city), for fun rather than precision
  html += "      var distKm=Math.round(angularSepDeg(ownLat,ownLon,callerLat,callerLon)*Math.PI/180*6371);";
  html += "      routeEl.textContent += ' · ≈'+distKm.toLocaleString()+' km';";
  html += "    }";
  html += "    updateArc(ownLat,ownLon,callerLat,callerLon,live);";
  html += "    var zkey = empty ? 'empty' : (live ? ('L:'+(cur.callsign||'')+':'+(cur.tg||'')+':'+(cur.dest||'')) : ('H:'+(cur.time||'')));";
  html += "    updateZoom(ownLat,ownLon,callerLat,callerLon,zkey);";
  html += "    renderLiveHistory(d.history);";
  html += "  }).catch(function(){}).then(function(){ clearTimeout(to); setTimeout(pollLive,1000); });";
  html += "}";
  html += "pollLive();";
  html += "</script>";

  html += "</body></html>";
  return html;
}

#endif // WEB_LIVE_H
