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
 * live_js.h - the Live View page's script (src/web/pages/live.h), served as /js/live.js.
 *
 * Kept out of the page itself so the browser caches it: the device sends it with a one-year
 * "immutable" cache header and the page links it as /js/live.js?v=<hash of this text>, so it is
 * downloaded once and again only when the script changes (a new firmware with an edited script
 * gets a new hash, an unchanged one keeps the cached copy). Same for the map (/js/worldmap.js,
 * worldmap_svg.h). Idea from fernandofatech's Community Edition fork
 * (github.com/fernandofatech/esp32-mmdvm-hotspot-ce) - his /live page does the same with
 * web/js/live.js and web/js/worldmap.js - credited here with thanks.
 *
 * Needs, loaded before it: countryPaths (/js/worldmap.js) and countryISO/countryFlag()
 * (getCountryFlagJS(), inline on the page). Plain JavaScript, edit freely - no build step.
 */

#ifndef WEB_LIVE_JS_H
#define WEB_LIVE_JS_H

#include <Arduino.h>

static const char LIVE_JS[] PROGMEM = R"JS(
// World map: one path per country (ISO alpha-2 -> path). Concatenated together once at load,
// it's both the land fill and the borders (a shared edge between two countries reads as a
// line) - and any one country's own path can be redrawn on top, highlighted. Technique from
// fernandofatech's Community Edition fork (github.com/fernandofatech/esp32-mmdvm-hotspot-ce).
// countryPaths (ISO alpha-2 -> SVG path) comes from /js/worldmap.js, loaded just before this script
function rebuildLand(){ sameCache={}; var all=''; for(var k in countryPaths) all+=countryPaths[k]; document.getElementById('live-land').setAttribute('d',all); }
rebuildLand();
// Optional hi-res upgrade: the same per-country paths from a sharper (50m instead of 110m)
// dataset - coastlines/borders are quite blocky once auto-zoom focuses on one country at the
// embedded 110m resolution, but the 50m version is ~10x bigger, so it isn't shipped in the
// firmware at all. Only the viewer's *browser* ever needs it, so it fetches it directly from
// GitHub - best-effort, nothing to configure, nothing stored or served by the device: silently
// keeps the embedded low-res data already drawn above if this fails (offline viewer, blocked,
// no DecompressionStream support, whatever).
if(window.DecompressionStream){
  fetch('https://raw.githubusercontent.com/javastraat/esp32_mmdvm_hotspot/main/images/worldmap_hd.json.gz')
    .then(function(r){ if(!r.ok) throw 0; return r.blob(); })
    .then(function(blob){ return new Response(blob.stream().pipeThrough(new DecompressionStream('gzip'))).json(); })
    .then(function(hd){ countryPaths=hd; rebuildLand(); })
    .catch(function(){});
}
function lightCountry(country,isRf){
  var hl=document.getElementById('live-hl');
  var iso=window.countryISO && countryISO[country];
  var d=iso && countryPaths[iso];
  if(d){
    hl.setAttribute('d',d);
    var col=isRf?'#28a745':'#e67e22';
    hl.setAttribute('fill',col); hl.setAttribute('fill-opacity','0.24');
    hl.setAttribute('stroke',col); hl.setAttribute('stroke-opacity','0.85');
    hl.style.opacity='1';
  } else hl.style.opacity='0';
}
// Bounding box of a country's significant pieces (>=20% of its largest piece's area), shifted by
// whole-world-width steps to sit next to lonRef - so a split/wrapping country (Alaska, Russia)
// isn't cut off when the camera zooms to it. Same idea as Fernando's countryBox().
function countryBox(country,lonRef){
  var iso=window.countryISO && countryISO[country];
  var d=iso && countryPaths[iso];
  if(!d) return null;
  var re=/M([^M]*)Z/g, m, polys=[], big=0;
  while((m=re.exec(d))){
    var n=m[1].match(/-?\d+\.?\d*/g);
    if(!n||n.length<4) continue;
    var minX=Infinity,minY=Infinity,maxX=-Infinity,maxY=-Infinity,area=0,px=null,py=null,fx=0,fy=0;
    for(var i=0;i+1<n.length;i+=2){
      var x=+n[i], y=+n[i+1];
      if(px===null){ fx=x; fy=y; } else area += px*y - x*py;
      px=x; py=y;
      if(x<minX)minX=x; if(y<minY)minY=y; if(x>maxX)maxX=x; if(y>maxY)maxY=y;
    }
    area += px*fy - fx*py; area = Math.abs(area)/2;
    if(area>big) big=area;
    polys.push([area,[minX,minY,maxX,maxY]]);
  }
  var box=null;
  polys.forEach(function(p){
    if(p[0] < big*0.2) return;
    var b=p[1], k=Math.round((lonRef-(b[0]+b[2])/2)/360)*360;
    box = box ? [Math.min(box[0],b[0]+k), Math.min(box[1],b[1]), Math.max(box[2],b[2]+k), Math.max(box[3],b[3])]
              : [b[0]+k, b[1], b[2]+k, b[3]];
  });
  return box;
}

// Great-circle arc: same vector-slerp sampling as drawGreatCircle() in tft_display.cpp,
// split into separate segments across the +/-180 longitude seam
function greatCircleSegments(lat1,lon1,lat2,lon2){
  function toVec(lat,lon){var la=lat*Math.PI/180,lo=lon*Math.PI/180;return [Math.cos(la)*Math.cos(lo),Math.cos(la)*Math.sin(lo),Math.sin(la)];}
  var va=toVec(lat1,lon1), vb=toVec(lat2,lon2);
  var dot=Math.max(-1,Math.min(1, va[0]*vb[0]+va[1]*vb[1]+va[2]*vb[2]));
  var omega=Math.acos(dot);
  if(omega<1e-4) return [];
  var STEPS=48, segs=[[]], prevLon=null;
  for(var i=0;i<=STEPS;i++){
    var t=i/STEPS;
    var s1=Math.sin((1-t)*omega)/Math.sin(omega), s2=Math.sin(t*omega)/Math.sin(omega);
    var v=[s1*va[0]+s2*vb[0], s1*va[1]+s2*vb[1], s1*va[2]+s2*vb[2]];
    var lat=Math.asin(Math.max(-1,Math.min(1,v[2])))*180/Math.PI;
    var lon=Math.atan2(v[1],v[0])*180/Math.PI;
    if(prevLon!==null && Math.abs(lon-prevLon)>180) segs.push([]);
    segs[segs.length-1].push(lon+','+(-lat));
    prevLon=lon;
  }
  return segs;
}

var SVGNS='http://www.w3.org/2000/svg';
// Markers/strokes are drawn in the same degree-space as the map, so at a given screen size their
// apparent pixel size is proportional to how many degrees the current viewBox spans — scale them
// down by (currentSpan / fullWorldSpan) so a zoomed-in view doesn't blow a 1.8deg dot up to 75px.
function zoomScale(){ return curViewBox[2]/dvb[2]; }
var ARC_SEGS=3;
// rf=true: our own radio is the source, so the packet travels outward (own -> caller, TX).
// rf=false: the network/caller is the source, so it travels inward (caller -> own, RX) - just
// segment 0's point order reversed; the visual dashed line looks the same either way.
var lastArcSig=null;
function updateArc(ownLat,ownLon,callerLat,callerLon,live,rf){
  var pkt=document.getElementById('live-pkt');
  if(ownLat===null||ownLon===null||callerLat===null||callerLon===null){
    for(var i=0;i<ARC_SEGS;i++) document.getElementById('live-arc-'+i).removeAttribute('d');
    pkt.setAttribute('r',0); lastArcSig=null;
    return;
  }
  var segs=greatCircleSegments(ownLat,ownLon,callerLat,callerLon);
  var sc=zoomScale(), sw=0.6*sc, d1=2*sc, d2=1.5*sc, seg0d=null;
  for(var i=0;i<ARC_SEGS;i++){
    var seg=segs[i], el=document.getElementById('live-arc-'+i);
    if(!seg || seg.length<2){ el.removeAttribute('d'); continue; }
    var pts=seg.slice(); if(i===0 && !rf) pts.reverse();
    var dAttr='M'+pts.join('L'); el.setAttribute('d',dAttr);
    if(i===0) seg0d=dAttr;
    el.setAttribute('fill','none');
    el.setAttribute('stroke', live?'#e67e22':'#8a6a3a');
    el.setAttribute('stroke-width',sw);
    el.setAttribute('stroke-dasharray',d1+','+d2);
  }
  pkt.setAttribute('r', (segs[0]&&segs[0].length>=2) ? 1.1*sc : 0);
  pkt.setAttribute('fill', live?'#fff':'#c9b89a');
  pkt.setAttribute('data-live', live?'1':'0');   // light theme picks its own dot colours from this (live.h)
// Only restart the packet's trip when the arc genuinely changes (a new call, or own/caller moved) -
// not on every ~1s poll of the same ongoing call, which would reset it before the 1.8s lap ever
// finishes (always stuck around the 1000/1800 ~= 55% mark)
  if(seg0d && seg0d!==lastArcSig){
    lastArcSig=seg0d;
    var motion=document.getElementById('live-pkt-motion');
    if(motion.beginElement) try{ motion.beginElement(); }catch(e){}
  }
}

// Auto-zoom: when own + caller are close together (same region), a whole-world view puts their
// dots right next to each other with nothing useful around them, so zoom the viewBox to fit both
// instead — but only when they're close; a long-distance call still shows the full arc.
var DEFAULT_VIEWBOX=document.getElementById('live-map').getAttribute('viewBox');
var dvb=DEFAULT_VIEWBOX.split(' ').map(Number);
var mapAspect=dvb[2]/dvb[3];
var ZOOM_THRESHOLD_DEG=40;  // ~4450 km: all of Europe/N-Africa/Middle East zooms; farther apart, show the whole world
var ZOOM_MIN_SPAN_LON=12;  // never zoom in tighter than this (land outline has no finer detail)
var ZOOM_PADDING=2.4;  // margin around the two points, as a multiple of their raw span
// Caller from the hotspot's own country: the two dots are a country apart at most, so the view fits that
// country (a small margin, at least 3 degrees) instead of the regional minimum of ~29 degrees above.
// "Own country" = the hotspot's position lies in the caller country's bounding box (good enough here).
var ZOOM_SAME_PADDING=1.3, ZOOM_SAME_MIN_SPAN=3;
var sameCache={};   // country -> same as the hotspot's? (parsing a country path every poll adds up)
function sameCountry(ownLat,ownLon,country){
  if(!country || ownLat===null || ownLon===null) return false;
  var k=country+'|'+ownLat+'|'+ownLon;
  if(k in sameCache) return sameCache[k];
  var cb=countryBox(country,ownLon);
  return sameCache[k] = !!cb && ownLon>=cb[0] && ownLon<=cb[2] && -ownLat>=cb[1] && -ownLat<=cb[3];
}
// " · ≈850 km" from the hotspot to the caller's country centre (not the caller's city: approximate,
// for fun). Nothing for a caller from the hotspot's own country: every one of them would show the same
// distance to the middle of the country, which says nothing.
function distText(ownLat,ownLon,lat,lon,country){
  if(ownLat===null||ownLon===null||lat===null||lat===undefined||lon===null||lon===undefined) return '';
  if(sameCountry(ownLat,ownLon,country)) return '';
  return ' &middot; &asymp;'+Math.round(angularSepDeg(ownLat,ownLon,lat,lon)*Math.PI/180*6371).toLocaleString()+' km';
}
var curViewBox=dvb.slice(), zoomTarget=dvb.slice(), zoomKey=null, zoomAnim=null;
function angularSepDeg(lat1,lon1,lat2,lon2){
  function toVec(lat,lon){var la=lat*Math.PI/180,lo=lon*Math.PI/180;return [Math.cos(la)*Math.cos(lo),Math.cos(la)*Math.sin(lo),Math.sin(la)];}
  var va=toVec(lat1,lon1), vb=toVec(lat2,lon2);
  return Math.acos(Math.max(-1,Math.min(1, va[0]*vb[0]+va[1]*vb[1]+va[2]*vb[2])))*180/Math.PI;
}
function computeZoomBox(ownLat,ownLon,callerLat,callerLon,country){
  var lon2=callerLon; if(Math.abs(lon2-ownLon)>180) lon2 += (lon2<ownLon?360:-360);
  var minX=Math.min(ownLon,lon2), maxX=Math.max(ownLon,lon2);
  var minY=Math.min(-ownLat,-callerLat), maxY=Math.max(-ownLat,-callerLat);
// Include the caller's whole country (its significant pieces), not just the two points - a large
// or date-line-split country (Alaska, Russia) would otherwise get its top cut off when zoomed in
  var cb=countryBox(country,lon2);
  if(cb){ minX=Math.min(minX,cb[0]); minY=Math.min(minY,cb[1]); maxX=Math.max(maxX,cb[2]); maxY=Math.max(maxY,cb[3]); }
  var cx=(minX+maxX)/2, cy=(minY+maxY)/2;
  if(sameCountry(ownLat,ownLon,country)){
    var sx=Math.max(Math.max(maxX-minX, ZOOM_SAME_MIN_SPAN)*ZOOM_SAME_PADDING,
                    Math.max(maxY-minY, ZOOM_SAME_MIN_SPAN/mapAspect)*ZOOM_SAME_PADDING*mapAspect);
    return [cx-sx/2, cy-sx/mapAspect/2, sx, sx/mapAspect];
  }
// Both the longitude gap and the latitude gap must fit inside the box — deriving spanY from
// spanX alone (ignoring the actual lat delta) can leave a point outside the box vertically when
// the two sites are mostly north-south apart (e.g. same longitude, very different latitude)
  var spanXFromLon=Math.max(maxX-minX, ZOOM_MIN_SPAN_LON)*ZOOM_PADDING;
  var spanXFromLat=Math.max(maxY-minY, ZOOM_MIN_SPAN_LON/mapAspect)*ZOOM_PADDING*mapAspect;
  var spanX=Math.max(spanXFromLon, spanXFromLat);
  var spanY=spanX/mapAspect;
  return [cx-spanX/2, cy-spanY/2, spanX, spanY];
}
function setViewBoxTarget(vb){
  zoomTarget=vb;
  if(zoomAnim) return;
  var start=curViewBox.slice(), t0=performance.now(), DUR=700;
  function step(now){
    var t=Math.min(1,(now-t0)/DUR), e=t<0.5?2*t*t:-1+(4-2*t)*t;
    for(var i=0;i<4;i++) curViewBox[i]=start[i]+(zoomTarget[i]-start[i])*e;
    var m=document.getElementById('live-map'); if(m) m.setAttribute('viewBox',curViewBox.join(' '));
    var sc=zoomScale();
    var od=document.getElementById('live-own-dot'); if(od) od.setAttribute('r',1.8*sc);
    var cd=document.getElementById('live-caller-dot'); if(cd) cd.setAttribute('r',1.8*sc);
    var pk=document.getElementById('live-pkt'); if(pk && +pk.getAttribute('r')>0) pk.setAttribute('r',1.1*sc);
    if(t<1){ zoomAnim=requestAnimationFrame(step); } else { zoomAnim=null; }
  }
  zoomAnim=requestAnimationFrame(step);
}
function updateZoom(ownLat,ownLon,callerLat,callerLon,key,country){
  if(key===zoomKey) return;
  zoomKey=key;
  if(ownLat===null||ownLon===null||callerLat===null||callerLon===null||callerLat===undefined){ setViewBoxTarget(dvb.slice()); return; }
  var sep=angularSepDeg(ownLat,ownLon,callerLat,callerLon);
  setViewBoxTarget(sep<=ZOOM_THRESHOLD_DEG ? computeZoomBox(ownLat,ownLon,callerLat,callerLon,country) : dvb.slice());
}

function fmtSec(s) { return Math.floor(s/60)+':'+(s%60<10?'0':'')+(s%60); }
var pulsePhase=0;
setInterval(function(){
  pulsePhase=(pulsePhase+1)%8;
  var p=document.getElementById('live-caller-pulse');
  if(p && p.getAttribute('visibility')==='visible'){
    var sc=zoomScale();
    p.setAttribute('r', (2.5+Math.abs(4-pulsePhase)*0.5)*sc);
    p.setAttribute('stroke-width', 0.6*sc);
  }
}, 250);

function liveFullscreen(){
  if(!document.fullscreenElement && document.documentElement.requestFullscreen) document.documentElement.requestFullscreen();
  else if(document.fullscreenElement && document.exitFullscreen) document.exitFullscreen();
}
document.addEventListener('fullscreenchange', function(){
  var btn=document.getElementById('live-fs-btn');
  if(btn) btn.innerHTML = document.fullscreenElement ? '&#x26F6; Exit fullscreen' : '&#x26F6; Fullscreen';
});

// Recent-callers feed in the sidebar, from the same history[] the Home page uses
function renderLiveHistory(history,ownLat,ownLon){
  var list=document.getElementById('live-history-list');
  if(!history || !history.length){ list.innerHTML='<div style="color:var(--text-secondary);padding:6px 0;">No calls yet</div>'; return; }
  var rows='';
  for(var i=0;i<Math.min(history.length,6);i++){
    var h=history[i];
    var flag=countryFlag(h.country||'');
    var dir = h.rf ? '<span style="background:#28a745;color:#fff;border-radius:3px;padding:0 4px;font-size:0.7em;">RF</span>' : '<span style="background:#6c757d;color:#fff;border-radius:3px;padding:0 4px;font-size:0.7em;">NET</span>';
    var tg = (h.mode && h.mode!=='dmr') ? (h.mode.toUpperCase()+' '+(h.dest||'')) : (h.tg ? ((h.group?'TG ':'')+h.tg) : '');
    rows += '<div class="live-hist-row">';
    rows += '<span class="live-hist-time">'+(h.time||'').substring(0,5)+'</span>';
    rows += '<span class="live-hist-call">'+(flag?flag+' ':'')+(h.callsign||'')+'</span>';
    rows += '<div class="live-hist-sub">'+[h.name,[h.city,h.country].filter(Boolean).join(', ')].filter(Boolean).join(' &middot; ')+'</div>';
    // How long the station transmitted (" · ⏱ 1:44"), after the distance; nothing while the call is still on
    // air (duration 0). Idea from fernandofatech's Community Edition (CE commit ea842a6).
    var dur = h.duration>0 ? ' &middot; &#9201; '+fmtSec(h.duration) : '';
    rows += '<div class="live-hist-sub">'+tg+' '+dir+distText(ownLat,ownLon,h.lat,h.lon,h.country||'')+dur+'</div>';
    rows += '</div>';
  }
  list.innerHTML=rows;
}

function pollLive(){
  if(document.hidden){ setTimeout(pollLive,1000); return; }
  var ac=new AbortController(); var to=setTimeout(function(){ac.abort();},8000);
  fetch('/api/dmr-activity',{signal:ac.signal}).then(function(r){if(!r.ok) throw new Error('HTTP '+r.status); return r.json();}).then(function(d){
    var h0 = (d.history && d.history.length) ? d.history[0] : null;
    var live = !!d.active;
    var cur = live ? d.current : h0;
    var empty = !live && !h0;
    var badge=document.getElementById('live-badge');
    if(live && d.current.rf){ badge.textContent='RF → NET'; badge.style.background='#28a745'; }
    else if(live){ badge.textContent='ON AIR'; badge.style.background='#dc3545'; }
    else { badge.textContent='IDLE'; badge.style.background='#555'; }
    var callEl=document.getElementById('live-panel-call');
    var subEl=document.getElementById('live-panel-sub');
    var botEl=document.getElementById('live-panel-bottom');
    var flagEl=document.getElementById('live-panel-flag');
    var routeEl=document.getElementById('live-panel-route');
    var ownLat=(d.ownLat!==undefined && d.ownLat!==null)?d.ownLat:null;
    var ownLon=(d.ownLon!==undefined && d.ownLon!==null)?d.ownLon:null;
    if(empty){
      callEl.textContent='LISTENING'; callEl.style.color='var(--text-secondary)';
      subEl.textContent='Waiting for the first call'; botEl.textContent=''; flagEl.textContent='';
      routeEl.textContent=''; routeEl.style.opacity='1';
    } else {
      callEl.textContent=cur.callsign||'?'; callEl.style.color = live ? '#28a745' : 'var(--text-primary)';
      var loc=[cur.city,cur.state,cur.country].filter(Boolean).join(', ');
      var dt=distText(ownLat,ownLon,cur.lat,cur.lon,cur.country||'');
      subEl.innerHTML=[cur.name, loc ? loc+dt : dt.replace(/^ &middot; /,'')].filter(Boolean).join('<br>');
      flagEl.innerHTML=countryFlag(cur.country||'');
      if(live){ botEl.textContent=fmtSec(d.elapsed||0); botEl.style.color='#28a745'; }
      else { botEl.textContent='LAST HEARD '+((cur.time||'').substring(0,5)); botEl.style.color='var(--text-secondary)'; }
      var route = (cur.mode && cur.mode!=='dmr') ? (cur.mode.toUpperCase()+' '+(cur.dest||'')) : ((cur.group?'TG ':'PRIV ')+(cur.tg||'')+(cur.slot?'  TS'+cur.slot:''));
      routeEl.textContent = route;
      routeEl.style.opacity = live ? '1' : '0.55';
    }
    // BrandMeister Hoseline: listen to this talkgroup in the browser (BrandMeister decodes the voice on
    // their server). Only for a DMR group call on BrandMeister; Hoseline refuses TG 90 and below.
    var hoseEl=document.getElementById('live-hose');
    var hoseTg = (!empty && d.bm && (!cur.mode || cur.mode==='dmr') && cur.group) ? Number(cur.tg) : 0;
    if(hoseTg > 90){
      var hoseUrl='https://hose.brandmeister.network/?subscribe='+hoseTg;
      if(hoseEl.getAttribute('href')!==hoseUrl){ hoseEl.setAttribute('href',hoseUrl); hoseEl.innerHTML='&#128266; Listen to TG '+hoseTg+' on Hoseline'; hoseEl.title='BrandMeister Hoseline (hose.brandmeister.network), by the BrandMeister network'; }
      hoseEl.style.display='inline-block';
    } else hoseEl.style.display='none';
    var callerLat = (!empty && cur.lat!==undefined) ? cur.lat : null;
    var callerLon = (!empty && cur.lon!==undefined) ? cur.lon : null;
    var ownDot=document.getElementById('live-own-dot');
    var callerDot=document.getElementById('live-caller-dot');
    var callerPulse=document.getElementById('live-caller-pulse');
    if(ownLat!==null){ ownDot.setAttribute('cx',ownLon); ownDot.setAttribute('cy',-ownLat); ownDot.setAttribute('visibility','visible'); }
    else ownDot.setAttribute('visibility','hidden');
    if(callerLat!==null && callerLat!==undefined){
      callerDot.setAttribute('cx',callerLon); callerDot.setAttribute('cy',-callerLat); callerDot.setAttribute('visibility','visible');
      callerPulse.setAttribute('cx',callerLon); callerPulse.setAttribute('cy',-callerLat);
      callerPulse.setAttribute('visibility', live ? 'visible' : 'hidden');
    } else { callerDot.setAttribute('visibility','hidden'); callerPulse.setAttribute('visibility','hidden'); }
    updateArc(ownLat,ownLon,callerLat,callerLon,live,!empty && !!cur.rf);
    lightCountry(empty ? '' : (cur.country||''), !empty && !!cur.rf);
    var zkey = empty ? 'empty' : (live ? ('L:'+(cur.callsign||'')+':'+(cur.tg||'')+':'+(cur.dest||'')) : ('H:'+(cur.time||'')));
    updateZoom(ownLat,ownLon,callerLat,callerLon,zkey,empty?'':(cur.country||''));
    renderLiveHistory(d.history,ownLat,ownLon);
  }).catch(function(){}).then(function(){ clearTimeout(to); setTimeout(pollLive,1000); });
}
pollLive();
)JS";

// FNV-1a over the script text, as 8 hex digits, for the ?v= cache-buster. Worked out once on
// first use (a few microseconds), so it always matches the script actually in this firmware.
inline const String &liveJsHash()
{
  static String hash;
  if (!hash.length()) {
    uint32_t h = 2166136261u;
    for (const char *c = LIVE_JS; *c; c++) { h ^= (uint8_t)*c; h *= 16777619u; }
    char buf[9];
    snprintf(buf, sizeof(buf), "%08lx", (unsigned long)h);
    hash = buf;
  }
  return hash;
}

#endif // WEB_LIVE_JS_H
