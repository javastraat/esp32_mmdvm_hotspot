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
 * player.h - web player (/player): listen to the current call in the browser
 *
 * A small page meant for its own window (the 🔊 button in the top bar opens it as a popup), so it keeps playing while
 * other pages are used. The hotspot only hands over the coded voice frames (/api/voice, see
 * src/system/voice_tap.h); the browser decodes them and plays the sound:
 *   - M17: Codec 2 (3200 and 1600), the official Codec 2 library (LGPL-2.1). Codec 2 (C) David Rowe and
 *     contributors, Perens LLC; Kiss FFT (C) Mark Borgerding (BSD-3-Clause).
 *   - P25: IMBE, RadioFoundry's decoder (core/mbe, (C) The RadioFoundry Authors, MIT; parts from mbelib, ISC).
 *   - YSF wide mode (VW): IMBE, the same decoder as P25 (the hotspot takes the frames out of the YSF frames).
 *   - YSF normal mode (DN): AMBE+2; the hotspot re-packs the frames as DMR frames (fernandofatech's ysf2dmr_codec),
 *     so the DMR decoder plays them.
 *   - NXDN: AMBE+2; the hotspot re-codes the frames into the 72-bit air form, the same layout as DMR.
 *   - D-Star: RadioFoundry's 2400 bit/s MBE decoder (core/mbe/mbe2400 + core/fec/golay, same authors and licences).
 *   - DMR: AMBE+2, VA3BPF's dmr-vocoder (Junqiang Shi VA3BPF / BG8AM, made for OpenDMR; BSD with a non-commercial
 *     clause, decoder ported from mbelib, ISC). Used with his written permission for amateur radio:
 *     https://github.com/va3bpf/OpenDMR/issues/572. Commercial use, also hardware sold with it on, needs his separate
 *     written permission. No patent rights: AMBE+2 is DVSI's technology.
 *   All are in one file, voice.js (WebAssembly, tools/voice-wasm/): from the hotspot's LittleFS, else from the
 *   project's GitHub (jsDelivr). Notices in tools/voice-wasm/dist/NOTICE.md and THIRD_PARTY_NOTICES.md.
 *   - Same approach as the M17 Project's M17Web browser listener (no code from it).
 * Other modes plug in later: a decoder per codec number (VoiceCodec in voice_tap.h).
 * Caller, flag and mode come from /api/dmr-activity, the same data as Live View.
 */

#ifndef WEB_PLAYER_H
#define WEB_PLAYER_H

#include <Arduino.h>
#include "src/web/include/html_out.h"
#include "src/web/include/styles.h"
#include "src/web/include/country_codes.h"
#include "src/system/player_decoder.h"

String getPlayerPageHTML()
{
  extern String userCallsign;
  HtmlOut html;
  html.reserve(9000);
  html = "<!DOCTYPE html><html><head><meta charset='UTF-8'><meta name='viewport' content='width=device-width, initial-scale=1.0'><title>Player - " + userCallsign + "</title>";
  html += getSharedStyles();
  html += "<style>";
  html += "body{padding-top:0;margin:0}";
  html += ".pl-wrap{max-width:460px;margin:0 auto;padding:14px;box-sizing:border-box}";
  html += ".pl-top{display:flex;align-items:center;justify-content:space-between;margin-bottom:12px}";
  html += ".pl-title{font-weight:bold;letter-spacing:2px;color:var(--text-primary)}";
  html += "#pl-badge{font-size:0.85em;padding:4px 12px;border-radius:12px;color:#fff;background:#555;font-weight:bold}";
  html += ".pl-card{background:var(--bg-secondary);border:1px solid var(--border-color);border-radius:10px;padding:16px;margin-bottom:12px}";
  html += ".pl-now{display:flex;gap:14px;align-items:center;min-height:84px}";
  html += "#pl-flag{font-size:2.6em;line-height:1}";
  html += "#pl-call{font-size:1.7em;font-weight:bold;color:var(--text-primary)}";
  html += "#pl-sub{color:var(--text-secondary);font-size:0.95em;margin-top:2px}";
  html += "#pl-route{color:var(--text-secondary);font-size:0.9em;margin-top:6px;min-height:1.2em}";
  html += ".pl-controls{display:flex;align-items:center;gap:14px}";
  html += "#pl-play{width:64px;height:64px;border-radius:50%;border:none;font-size:1.6em;cursor:pointer;background:#28a745;color:#fff;flex:none}";
  html += "#pl-play.on{background:#dc3545}";
  html += ".pl-vol{flex:1;display:flex;align-items:center;gap:8px;color:var(--text-secondary)}";
  html += ".pl-vol input{flex:1}";
  html += "#pl-meter{height:6px;border-radius:3px;background:var(--border-color);overflow:hidden;margin-top:14px}";
  html += "#pl-level{height:100%;width:0;background:#28a745;transition:width 0.1s}";
  html += ".pl-agc{display:flex;align-items:center;gap:6px;margin-top:12px;font-size:0.85em;color:var(--text-secondary);cursor:pointer}";
  html += "#pl-status{font-size:0.85em;color:var(--text-secondary);margin-top:10px;min-height:1.2em}";
  html += ".pl-note{font-size:0.75em;color:var(--text-secondary);line-height:1.4;text-align:center}"
          ".pl-note a{color:inherit;text-decoration:underline}";
  html += "</style>";
  html += "<script>document.documentElement.setAttribute('data-theme',localStorage.getItem('theme')||'light');</script>";
  html += "</head><body>";

  html += "<div class='pl-wrap'>";
  html += "<div class='pl-top'><span class='pl-title'>&#128266; " + userCallsign + "</span><span id='pl-badge'>IDLE</span></div>";

  html += "<div class='pl-card'><div class='pl-now'>";
  html += "<div id='pl-flag'></div>";
  html += "<div><div id='pl-call'>&mdash;</div><div id='pl-sub'>Waiting for a call</div><div id='pl-route'></div></div>";
  html += "</div></div>";

  html += "<div class='pl-card'>";
  html += "<div class='pl-controls'>";
  html += "<button id='pl-play' onclick='plToggle()' title='Play / Stop'>&#9654;</button>";
  html += "<div class='pl-vol'>&#128264;<input type='range' id='pl-vol' min='0' max='200' value='100' oninput='plVolume(this.value)'>&#128266;</div>";
  html += "</div>";
  html += "<div id='pl-meter'><div id='pl-level'></div></div>";
  html += "<label class='pl-agc' title='Brings soft and loud stations to the same comfortable level'>"
          "<input type='checkbox' id='pl-agc' onchange='plAgc(this.checked)'> Auto volume</label>";
  html += "<div id='pl-status'>Press play to listen</div>";
  html += "</div>";

  html += "<div class='pl-note'>&frac12; s behind &middot; AMBE+2: "
          "<a href='https://github.com/va3bpf/dmr-vocoder' target='_blank' rel='noopener'>dmr-vocoder</a> by VA3BPF "
          "(<a href='https://github.com/va3bpf/OpenDMR' target='_blank' rel='noopener'>OpenDMR</a>), with permission</div>";
  html += "</div>";

  html += "<script>";
  html += getCountryFlagJS();
  html += "var DEC_VERSION='" PLAYER_DECODER_VERSION "';";
  html += R"JS(
// Voice decoders (WebAssembly: Codec 2 + IMBE + D-Star + AMBE+2). Tried in this order: localStorage 'voiceUrl' (testing), the
// copy on this hotspot (LittleFS; when it has none yet it fetches one in the background), the project's GitHub.
var DEC_URLS=[localStorage.getItem('voiceUrl'),
  '/player/voice.js?v='+DEC_VERSION,
  // ?v=: the browser keeps jsDelivr's file for hours; a new decoder version must not get the cached older one
  'https://cdn.jsdelivr.net/gh/javastraat/esp32_mmdvm_hotspot@main/tools/voice-wasm/dist/voice.js?v='+DEC_VERSION].filter(Boolean);
var decFrom='';
// What this firmware's voice.js must have. A copy without them is older than DEC_VERSION (GitHub's CDN may serve the
// old file for hours after a release, and a player may have handed that over to the hotspot): then the next source
// is tried, and a complete one replaces the hotspot's copy.
var DEC_NEED=['_codec2_create','_imbe_decode','_dstar_decode','_ambe_decode'];
var decOld=false, hotspotOld=false;
function decComplete(m){ return DEC_NEED.every(function(f){ return typeof m[f]==='function'; }); }
var C2_MODE={1:0,2:2};            // our codec number -> Codec 2 mode (0 = 3200, 2 = 1600)
var CODEC_IMBE=3;                 // P25: 11 bytes -> 160 samples (20 ms)
var CODEC_DSTAR=4;                // D-Star: 9 bytes -> 160 samples (20 ms)
var CODEC_AMBE2=5;                // DMR / YSF DN / NXDN: AMBE+2 frames of 9 bytes (DMR 3, YSF DN 3 + 2, NXDN 2) -> 160 samples each
var dec=null, c2State={}, c2In=0, c2Out=0, imbeLastMs=0, dstarLastMs=0, ambeLastMs=0;
var PIECE=320;                    // samples per piece handed to the sound card (40 ms, what the auto volume expects)
var ctx=null, gain=null, playAt=0, playing=false, seq=0, polling=false, lastFrameMs=0, vol=1;
var PREBUFFER=0.35;               // seconds of sound kept ahead: covers the 250 ms between polls

// Auto volume (AGC): Codec 2 speech is soft (about -24 dBFS on average) and stations differ a lot (mic
// gain), so each 40 ms piece is brought towards one level. Fast down (no blast when a loud station
// starts), slow up (no pumping between words), silence keeps the gain (noise is not lifted), and a
// soft limiter catches what is left above 0.8. Only boosts (gain 1-8x); the volume slider comes on top.
var AGC_TARGET=0.13, AGC_FLOOR=0.004, AGC_MAX=8, AGC_START=2.5;
var agcOn=localStorage.getItem('plAgc')!=='0', agcGain=AGC_START;
function agc(x){
  var sum=0; for(var i=0;i<x.length;i++) sum+=x[i]*x[i];
  var rms=Math.sqrt(sum/x.length), g0=agcGain;
  if(rms>AGC_FLOOR){
    var want=Math.min(AGC_MAX,Math.max(1,AGC_TARGET/rms));
    agcGain+= (want-agcGain)*(want<agcGain ? 0.5 : 0.06);
  }
  for(var j=0;j<x.length;j++){
    var v=x[j]*(g0+(agcGain-g0)*j/x.length), a=Math.abs(v);   // gain glides over the piece: no clicks
    if(a>0.8) v=(v<0?-1:1)*(0.8+0.2*Math.tanh((a-0.8)/0.2));
    x[j]=v;
  }
  return x;
}
function plAgc(on){ agcOn=on; localStorage.setItem('plAgc',on?'1':'0'); }

function plStatus(t){ document.getElementById('pl-status').textContent=t; }

function loadScript(i){
  return new Promise(function(ok,fail){
    if(i>=DEC_URLS.length){ fail(new Error('decoder not found')); return; }
    window.VoiceModule=undefined;
    var s=document.createElement('script'); s.src=DEC_URLS[i];
    s.onload=function(){                           // loaded, but is it the decoder? (e.g. a login page)
      if(typeof VoiceModule==='function'){ decFrom=DEC_URLS[i]; ok(i); } else loadScript(i+1).then(ok,fail);
    };
    s.onerror=function(){ loadScript(i+1).then(ok,fail); };
    document.head.appendChild(s);
  });
}

// From source i on: the first complete decoder; an incomplete one only when nothing better comes (it still plays
// the modes it has)
function loadFrom(i){
  return loadScript(i).then(function(at){
    return VoiceModule().then(function(m){
      if(decComplete(m) || at+1>=DEC_URLS.length) return m;
      if(DEC_URLS[at].indexOf('/player/')===0) hotspotOld=true;
      console.log('Voice decoders from '+DEC_URLS[at]+' are older than '+DEC_VERSION+', trying the next source');
      var from=decFrom;
      return loadFrom(at+1).then(function(m2){ if(decComplete(m2)) return m2; decFrom=from; return m; },
                                 function(){ decFrom=from; return m; });
    });
  });
}

function loadDecoder(){
  if(dec) return Promise.resolve();
  plStatus('Loading the decoder...');
  return loadFrom(0).then(function(m){
    dec=m; decOld=!decComplete(m); c2In=m._malloc(16); c2Out=m._malloc(320*2);
  });
}

// The hotspot has no copy: hand it the file we loaded (gzipped by the browser), so next time it comes from
// the hotspot. url comes from the browser cache. Quietly skipped when the browser cannot compress.
function handOver(url,replace){
  if(typeof CompressionStream!=='function') return;
  fetch(url).then(function(r){ if(!r.ok) throw 0; return r.blob(); }).then(function(b){
    return new Response(b.stream().pipeThrough(new CompressionStream('gzip'))).blob();
  }).then(function(gz){
    var fd=new FormData(); fd.append('file',gz,'voice.js.gz');
    return fetch('/api/player/decoder?v='+encodeURIComponent(DEC_VERSION)+(replace?'&replace=1':''),{method:'POST',body:fd});
  }).then(function(r){ return r.text().then(function(t){ console.log('Decoder handed to the hotspot: '+t); }); })
    .catch(function(){});
}

function c2For(codec){
  var mode=C2_MODE[codec]; if(mode===undefined) return 0;
  if(!c2State[codec]) c2State[codec]=dec._codec2_create(mode);
  return c2State[codec];
}

// P25: one IMBE frame (11 bytes hex) -> 160 samples. The decoder predicts from the frame before, so it starts
// afresh with each call (a second without P25 frames).
function decodeImbe(hex){
  if(hex.length!==22) return null;
  if(Date.now()-imbeLastMs>1000) dec._imbe_reset();
  imbeLastMs=Date.now();
  var p=dec._imbe_in();
  for(var i=0;i<11;i++) dec.HEAPU8[p+i]=parseInt(hex.substr(i*2,2),16);
  dec._imbe_decode(0);                              // 0: the network carries no FEC error count
  var ns=dec._imbe_samples(), pcm=new Int16Array(dec.HEAPU8.buffer,dec._imbe_out(),ns), out=new Float32Array(ns);
  for(var j=0;j<ns;j++) out[j]=pcm[j]/32768;
  return out;
}

// D-Star: one voice frame (9 bytes hex, as on air) -> 160 samples. Like P25: afresh with each call.
function decodeDstar(hex){
  if(hex.length!==18 || !dec._dstar_decode) return null;   // an older voice.js has no D-Star
  if(Date.now()-dstarLastMs>1000) dec._dstar_reset();
  dstarLastMs=Date.now();
  var p=dec._dstar_in();
  for(var i=0;i<9;i++) dec.HEAPU8[p+i]=parseInt(hex.substr(i*2,2),16);
  dec._dstar_decode();
  var pcm=new Int16Array(dec.HEAPU8.buffer,dec._dstar_out(),160), out=new Float32Array(160);
  for(var j=0;j<160;j++) out[j]=pcm[j]/32768;
  return out;
}

// DMR / YSF DN: AMBE+2 frames of 9 bytes (a DMR voice burst has 3) -> 160 samples each. VA3BPF's decoder; afresh
// with each call (a second without AMBE+2 voice)
function decodeAmbe(hex){
  var n=hex.length/18;
  if(!n || n!==Math.floor(n) || !dec._ambe_decode) return null;   // an older voice.js has no AMBE+2
  if(Date.now()-ambeLastMs>1000) dec._ambe_reset();
  ambeLastMs=Date.now();
  var out=new Float32Array(n*160), p=dec._ambe_in();
  for(var k=0;k<n;k++){
    for(var i=0;i<9;i++) dec.HEAPU8[p+i]=parseInt(hex.substr((k*9+i)*2,2),16);
    dec._ambe_decode();
    var pcm=new Int16Array(dec.HEAPU8.buffer,dec._ambe_out(),160);
    for(var j=0;j<160;j++) out[k*160+j]=pcm[j]/32768;
  }
  return out;
}

// one frame (hex) -> Float32 samples at 8 kHz
function decode(codec,hex){
  if(codec===CODEC_IMBE) return decodeImbe(hex);
  if(codec===CODEC_DSTAR) return decodeDstar(hex);
  if(codec===CODEC_AMBE2) return decodeAmbe(hex);
  var st=c2For(codec); if(!st) return null;
  var nb=dec._codec2_bytes_per_frame(st), ns=dec._codec2_samples_per_frame(st);
  var bytes=hex.length/2, n=Math.floor(bytes/nb), out=new Float32Array(n*ns);
  for(var k=0;k<n;k++){
    for(var i=0;i<nb;i++) dec.HEAPU8[c2In+i]=parseInt(hex.substr((k*nb+i)*2,2),16);
    dec._codec2_decode(st,c2Out,c2In);
    var pcm=new Int16Array(dec.HEAPU8.buffer,c2Out,ns);
    for(var j=0;j<ns;j++) out[k*ns+j]=pcm[j]/32768;
  }
  return out;
}

function schedule(samples){
  var now=ctx.currentTime;
  if(playAt<now+0.05){ playAt=now+PREBUFFER; agcGain=AGC_START; }   // start of a call or a gap: cushion + gain afresh
  if(agcOn) agc(samples);
  var peak=0; for(var i=0;i<samples.length;i++){ var a=Math.abs(samples[i]); if(a>peak) peak=a; }
  document.getElementById('pl-level').style.width=Math.min(100,peak*110)+'%';
  var buf=ctx.createBuffer(1,samples.length,8000);
  buf.getChannelData(0).set(samples);
  var src=ctx.createBufferSource(); src.buffer=buf; src.connect(gain); src.start(playAt);
  playAt+=buf.duration;
}

function poll(){
  if(!playing){ polling=false; return; }
  polling=true;
  fetch('/api/voice?since='+seq,{cache:'no-store'}).then(function(r){
    if(r.status===401) throw new Error('login');
    return r.json();
  }).then(function(d){
    if(d.err){ plStatus('Hotspot: '+d.err); }
    if(seq && d.seq<seq) seq=0;                    // the hotspot restarted
    // Decoded sound is played in pieces of at least 40 ms (two P25 or D-Star frames, one M17 frame, one DMR burst)
    var got=0, acc=[], accN=0;
    function flush(){ if(!accN) return; var p=new Float32Array(accN), o=0; acc.forEach(function(a){ p.set(a,o); o+=a.length; }); schedule(p); acc=[]; accN=0; }
    (d.f||[]).forEach(function(f){ var s=decode(f[1],f[2]); if(s){ acc.push(s); accN+=s.length; got++; if(accN>=PIECE) flush(); } });
    flush();
    if(got){ lastFrameMs=Date.now(); plStatus('Playing'); }
    else if(Date.now()-lastFrameMs>1500){ document.getElementById('pl-level').style.width='0'; plStatus('Listening - no sound to play right now'); }
    seq=d.seq;
  }).catch(function(e){
    plStatus(e.message==='login' ? 'Log in to the hotspot in another tab first' : 'No answer from the hotspot');
  }).then(function(){ setTimeout(poll,250); });
}

// Stop playing; msg = what to show (the reason when it was not the user)
function plStop(msg){
  var btn=document.getElementById('pl-play');
  playing=false; btn.classList.remove('on'); btn.innerHTML='&#9654;';
  if(ctx){ ctx.close(); ctx=null; }
  document.getElementById('pl-level').style.width='0';
  plStatus(msg);
}

function plToggle(){
  var btn=document.getElementById('pl-play');
  if(playing){ plStop('Stopped'); return; }
  ctx=new (window.AudioContext||window.webkitAudioContext)();   // must start from the click
  gain=ctx.createGain(); gain.gain.value=vol; gain.connect(ctx.destination);
  playAt=0; seq=0; playing=true; btn.classList.add('on'); btn.innerHTML='&#9632;';
  loadDecoder().then(function(){
      plStatus(decOld ? 'Listening - the voice decoder is older than this firmware (no DMR yet); try again later' : 'Listening');
      if(!polling) poll();
      console.log('Voice decoders from '+decFrom+(decOld?' (older than '+DEC_VERSION+')':''));
      // The hotspot has no copy (never had one, or /player was deleted), or an incomplete one: hand over the one
      // we have, usually from the browser's own cache, so nothing comes from the internet. Never an incomplete
      // one, and not a test build.
      if(!decOld && decFrom.indexOf('/player/')!==0 && decFrom!==localStorage.getItem('voiceUrl')){
        fetch('/api/player/decoder-status',{cache:'no-store'}).then(function(r){ return r.json(); })
          .then(function(st){
            if(hotspotOld) handOver(decFrom,true);
            else if(!st.ready && st.room) handOver(decFrom,false);
          }).catch(function(){});
      }
    })
    .catch(function(){ plStop('Could not load the voice decoder (voice.js): no internet, or it is not on GitHub yet'); });
}

function plVolume(v){ vol=v/100; if(gain) gain.gain.value=vol; }

// Caller panel, once a second (same data as Live View)
function info(){
  fetch('/api/dmr-activity',{cache:'no-store'}).then(function(r){ if(!r.ok) throw 0; return r.json(); }).then(function(d){
    var live=!!d.active, cur=live?d.current:((d.history&&d.history[0])||null);
    var b=document.getElementById('pl-badge');
    b.textContent=live?'ON AIR':'IDLE'; b.style.background=live?'#dc3545':'#555';
    if(!cur){ return; }
    var mode=(cur.mode||'dmr');
    document.getElementById('pl-call').textContent=cur.callsign||'?';
    document.getElementById('pl-call').style.color=live?'#28a745':'var(--text-primary)';
    document.getElementById('pl-flag').innerHTML=countryFlag(cur.country||'');
    document.getElementById('pl-sub').textContent=[cur.name,[cur.city,cur.country].filter(Boolean).join(', ')].filter(Boolean).join(' · ')||(live?'':'Last heard '+(cur.time||'').substring(0,5));
    var XN={ysf2dmr:'C4FM > DMR',dmr2ysf:'DMR > YSF',nxdn2dmr:'NXDN > DMR',dmr2nxdn:'DMR > NXDN'};   // cross modes: AMBE+2 like DMR
    var route=mode!=='dmr' ? (XN[mode]||mode.toUpperCase())+' '+(cur.dest||'') : ((cur.group?'TG ':'PRIV ')+(cur.tg||''));
    var amb=mode==='dmr'||mode==='nxdn'||!!XN[mode];
    if(live && playing && !amb && mode!=='m17' && mode!=='p25' && mode!=='dstar' && mode!=='ysf') route+='  ·  no sound for '+mode.toUpperCase()+' yet';
    // DMR / NXDN: encrypted calls are left out by the hotspot; an old voice.js has no AMBE+2 decoder
    if(live && playing && amb && decOld) route+='  ·  no sound: the voice decoder is not updated yet';
    else if(live && playing && amb && Date.now()-lastFrameMs>3000) route+=XN[mode]&&mode!=='nxdn2dmr'&&mode!=='dmr2nxdn'?'  ·  no sound (caller in VW / FR?)':'  ·  no sound (encrypted call?)';
    // YSF: DN and VW play; no frames for 3 s during a live call means data or V/D mode 1 (or an old voice.js for DN)
    if(live && playing && mode==='ysf' && Date.now()-lastFrameMs>3000)
      route+=decOld ? '  ·  no sound: the voice decoder is not updated yet' : '  ·  no sound (YSF data or V/D mode 1?)';
    document.getElementById('pl-route').textContent=route;
    if(!plFitted){ plFitted=true; setTimeout(plFit,50); }
  }).catch(function(){}).then(function(){ setTimeout(info,1000); });
}
document.getElementById('pl-agc').checked=agcOn;
// The window opened from the top bar: make it exactly as tall as the player (browsers allow this for a popup).
// Measured on the player itself (the page's own height is never less than the window, so it could only grow),
// at load and again once the first call info is shown (it can add a line).
function plFit(){
  var dh=Math.ceil(document.querySelector('.pl-wrap').getBoundingClientRect().bottom)-window.innerHeight;
  if(window.opener && Math.abs(dh)>4){ try{ window.resizeBy(0,dh); }catch(e){} }
}
var plFitted=false;
window.addEventListener('load',plFit);
info();
)JS";
  html += "</script>";
  html += "</body></html>";
  return html;
}

#endif // WEB_PLAYER_H
