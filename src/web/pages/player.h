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
  html += ".pl-title{font-weight:bold;letter-spacing:2px;color:var(--text-primary);display:flex;align-items:center;gap:8px;min-width:0}";
  // Back: closes the popup window, or goes back to the page before, or to the dashboard (home-screen app on
  // an iPhone has no browser back button)
  html += ".pl-back{background:none;border:1px solid var(--border-color);color:var(--text-primary);border-radius:8px;"
          "font-size:1.3em;line-height:1;padding:2px 10px 4px 8px;cursor:pointer;flex:none}";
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
  // min-width:0: a range input does not shrink below its own default width (~130 px on iOS) without it,
  // and on a narrow phone the speaker icon on the right then sticks out of the card
  html += ".pl-vol{flex:1;min-width:0;display:flex;align-items:center;gap:8px;color:var(--text-secondary)}";
  html += ".pl-vol input{flex:1;min-width:0;width:100%}";
  html += "@media(max-width:400px){.pl-wrap{padding:10px}.pl-controls{gap:10px}#pl-play{width:56px;height:56px;font-size:1.4em}"
          ".pl-vol{gap:4px;font-size:0.9em}}";
  html += "#pl-meter{height:6px;border-radius:3px;background:var(--border-color);overflow:hidden;margin-top:14px}";
  html += "#pl-level{height:100%;width:0;background:#28a745;transition:width 0.1s}";
  html += ".pl-agc{display:flex;align-items:center;gap:6px;margin-top:12px;font-size:0.85em;color:var(--text-secondary);cursor:pointer}";
  html += ".pl-agc select{font-size:1em;padding:2px 6px;border-radius:4px;border:1px solid var(--border-color);"
          "background:var(--card-bg);color:var(--text-primary)}";
  // Custom sound: four vertical sliders like a graphic equalizer (up = louder), a line at 0 dB behind each
  html += "#pl-eqc{display:none;grid-template-columns:repeat(4,1fr);gap:8px;margin-top:12px;font-size:0.75em;color:var(--text-secondary);text-align:center}"
          "#pl-eqc label{display:flex;flex-direction:column;align-items:center;gap:4px}"
          "#pl-eqc .eqs{position:relative;height:90px;width:100%;display:flex;justify-content:center}"
          "#pl-eqc .eqs::before{content:'';position:absolute;top:50%;left:50%;width:30px;margin-left:-15px;border-top:1px solid var(--border-color)}"
          "#pl-eqc input{writing-mode:vertical-lr;direction:rtl;width:24px;height:90px;margin:0;position:relative}";
  html += "#pl-viz{display:block;width:100%;height:64px;margin-top:12px;border-radius:6px;background:#000;cursor:pointer}";
  html += "#pl-status{font-size:0.85em;color:var(--text-secondary);margin-top:10px;min-height:1.2em}";
  html += ".pl-note{font-size:0.75em;color:var(--text-secondary);line-height:1.4;text-align:center}"
          ".pl-note a{color:inherit;text-decoration:underline}";
  html += "#pl-talk{width:100%;padding:18px;border-radius:12px;border:none;font-size:1.15em;font-weight:bold;cursor:pointer;"
          "background:#1f6feb;color:#fff;touch-action:none;user-select:none;-webkit-user-select:none}";
  html += "#pl-talk.on{background:#dc3545}";
  html += "#pl-talk:disabled{background:#6c757d;cursor:not-allowed}";
  html += "#pl-mic{height:6px;border-radius:3px;background:var(--border-color);overflow:hidden;margin-top:12px}";
  html += "#pl-miclevel{height:100%;width:0;background:#dc3545;transition:width 0.1s}";
  html += "#pl-talk-status{font-size:0.85em;color:var(--text-secondary);margin-top:10px;min-height:1.2em}";
  html += "</style>";
  html += "<script>document.documentElement.setAttribute('data-theme',localStorage.getItem('theme')||'light');</script>";
  html += "</head><body>";

  html += "<div class='pl-wrap'>";
  html += "<div class='pl-top'><span class='pl-title'><button class='pl-back' onclick='plBack()' title='Back'>&#8249;</button>&#128266; " + userCallsign + "</span><span id='pl-badge'>IDLE</span></div>";

  html += "<div class='pl-card'><div class='pl-now'>";
  html += "<div id='pl-flag'></div>";
  html += "<div><div id='pl-call'>&mdash;</div><div id='pl-sub'>Waiting for a call</div><div id='pl-route'></div></div>";
  html += "</div>";
  html += "<canvas id='pl-viz' width='600' height='64' onclick='vizNext()' title='Click: waterfall / bars / off'></canvas>";
  html += "</div>";

  html += "<div class='pl-card'>";
  html += "<div class='pl-controls'>";
  html += "<button id='pl-play' onclick='plToggle()' title='Play / Stop'>&#9654;</button>";
  html += "<div class='pl-vol'>&#128264;<input type='range' id='pl-vol' min='0' max='200' value='100' oninput='plVolume(this.value)'>&#128266;</div>";
  html += "</div>";
  html += "<div id='pl-meter'><div id='pl-level'></div></div>";
  html += "<label class='pl-agc' title='Brings soft and loud stations to the same comfortable level'>"
          "<input type='checkbox' id='pl-agc' onchange='plAgc(this.checked)'> Auto volume</label>";
  html += "<label class='pl-agc' title='Radio: 300-3000 Hz, less hum and hiss. Clear: a little more presence, good with earbuds.'>Sound "
          "<select id='pl-eq' onchange='eqSet(this.value)'><option value='flat'>Flat</option>"
          "<option value='radio'>Radio voice</option><option value='clear'>Clear</option><option value='custom'>Custom</option></select></label>";
  html += "<div id='pl-eqc'>";
  { const char *band[] = {"Low", "Mid", "Presence", "High"};
    for (int i = 0; i < 4; i++)
      html += String("<label><span><span id='pl-eqv") + i + "'>0</span> dB</span><span class='eqs'>"
              "<input type='range' min='-12' max='12' step='1' value='0' oninput='eqBand(" + i + ",this.value)'></span>" + band[i] + "</label>"; }
  html += "</div>";
  html += "<div id='pl-status'>Press play to listen</div>";
  html += "</div>";

  // Talk (M17): shown while the hotspot is in M17 mode and linked to a reflector
  html += "<div class='pl-card' id='pl-talk-card' style='display:none'>";
  html += "<button id='pl-talk' title='Hold to talk (or the space bar)'>&#127908; <span id='pl-talk-label'>Hold to talk</span></button>";
  html += "<div id='pl-mic'><div id='pl-miclevel'></div></div>";
  html += "<label class='pl-agc' title='The headset or earbuds button starts and stops talking while the player plays'>"
          "<input type='checkbox' id='pl-talk-toggle' onchange='talkToggleMode(this.checked)'> Tap to start, tap to stop</label>";
  html += "<div id='pl-talk-status'></div>";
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
var DEC_NEED=['_codec2_create','_codec2_encode','_imbe_decode','_dstar_decode','_ambe_decode'];
var decOld=false, hotspotOld=false;
function decComplete(m){ return DEC_NEED.every(function(f){ return typeof m[f]==='function'; }); }
// Listening needs only the decoders: a voice.js without the Codec 2 encoder (voice-3) still plays every mode, only the
// talk button needs the encoder (it says so itself). decOld is about listening, so it does not claim "no sound" then.
var PLAY_NEED=['_codec2_create','_imbe_decode','_dstar_decode','_ambe_decode'];
function decPlays(m){ return PLAY_NEED.every(function(f){ return typeof m[f]==='function'; }); }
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
    dec=m; decOld=!decPlays(m); c2In=m._malloc(16); c2Out=m._malloc(320*2);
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

// ---- Sound presets (EQ): high pass, presence peak at 2 kHz, low pass, after the volume. The voice is 8 kHz (up to
// 4 kHz), so Flat leaves it as it is; Radio cuts hum and the codecs' hiss; Clear adds a little presence.
// Custom: four bands of +-12 dB (low shelf 300 Hz, peaks at 1 and 2 kHz, high shelf 3.2 kHz); more would only move
// empty bands, the voice stops at 4 kHz. The presets leave the four at 0 dB.
var EQ={flat:[20,0,16000],radio:[300,0,3000],clear:[200,4,3600],custom:[20,0,16000]};   // [high pass Hz, peak dB, low pass Hz]
var EQ_BANDS=[['lowshelf',300],['peaking',1000],['peaking',2000],['highshelf',3200]];
var eqName=localStorage.getItem('plEq')||'flat', eqHP=null, eqPk=null, eqLP=null, eqB=[];
var eqC=(function(){ try{ var a=JSON.parse(localStorage.getItem('plEqC')); if(a&&a.length===4) return a; }catch(e){} return [0,0,0,0]; })();
function eqSet(name){
  if(!EQ[name]) name='flat';
  eqName=name; localStorage.setItem('plEq',name);
  document.getElementById('pl-eqc').style.display=name==='custom'?'grid':'none';
  setTimeout(plFit,50);
  if(!eqHP) return;
  var e=EQ[name]; eqHP.frequency.value=e[0]; eqPk.gain.value=e[1]; eqLP.frequency.value=e[2];
  for(var i=0;i<4;i++) eqB[i].gain.value=name==='custom'?eqC[i]:0;
}
function eqBand(i,db){
  eqC[i]=+db; localStorage.setItem('plEqC',JSON.stringify(eqC));
  document.getElementById('pl-eqv'+i).textContent=(db>0?'+':'')+db;
  if(eqB[i] && eqName==='custom') eqB[i].gain.value=+db;
}
function eqBuild(){
  eqHP=ctx.createBiquadFilter(); eqHP.type='highpass'; eqHP.Q.value=0.707;
  eqPk=ctx.createBiquadFilter(); eqPk.type='peaking'; eqPk.frequency.value=2000; eqPk.Q.value=1;
  eqLP=ctx.createBiquadFilter(); eqLP.type='lowpass'; eqLP.Q.value=0.707;
  gain.connect(eqHP); eqHP.connect(eqPk); eqPk.connect(eqLP);
  var last=eqLP; eqB=[];
  EQ_BANDS.forEach(function(b){
    var f=ctx.createBiquadFilter(); f.type=b[0]; f.frequency.value=b[1]; f.Q.value=1;
    last.connect(f); last=f; eqB.push(f);
  });
  eqOut=last;
  eqSet(eqName);
}

// ---- Waterfall / bars under the caller: what the speakers get (after volume and sound), 0-4 kHz, low at the
// bottom. The browser's own analyser, nothing on the hotspot. Click the strip: waterfall / bars / off.
var VIZ=['waterfall','bars','off'], vizMode=VIZ.indexOf(localStorage.getItem('plViz'))<0?'waterfall':localStorage.getItem('plViz');
var eqOut=null, ana=null, anaBuf=null, vizRaf=0;
function vizNext(){
  vizMode=VIZ[(VIZ.indexOf(vizMode)+1)%VIZ.length]; localStorage.setItem('plViz',vizMode);
  vizClear(); if(vizMode!=='off') vizClear(vizMode);
}
function vizClear(label){
  var c=document.getElementById('pl-viz'), g=c.getContext('2d');
  g.fillStyle='#000'; g.fillRect(0,0,c.width,c.height);
  if(label){ g.fillStyle='#666'; g.font='14px sans-serif'; g.textAlign='center'; g.fillText(label,c.width/2,c.height/2+5); }
}
function vizColor(v){                               // 0..1 -> black, blue, cyan, yellow, red (SDR style)
  var s=[[0,0,0],[0,0,160],[0,200,255],[255,230,0],[255,40,0]], x=Math.min(0.999,Math.max(0,v))*4, i=Math.floor(x), f=x-i;
  return 'rgb('+[0,1,2].map(function(k){ return Math.round(s[i][k]+(s[i+1][k]-s[i][k])*f); }).join(',')+')';
}
function vizStart(){
  ana=ctx.createAnalyser(); ana.fftSize=2048; ana.smoothingTimeConstant=0.3; ana.minDecibels=-100; ana.maxDecibels=-25;
  eqOut.connect(ana); anaBuf=new Uint8Array(ana.frequencyBinCount);
  vizClear(); cancelAnimationFrame(vizRaf); vizRaf=requestAnimationFrame(vizDraw);
}
function vizDraw(){
  if(!ana) return;
  vizRaf=requestAnimationFrame(vizDraw);
  if(vizMode==='off') return;
  var c=document.getElementById('pl-viz'), g=c.getContext('2d'), W=c.width, H=c.height;
  ana.getByteFrequencyData(anaBuf);
  var top=Math.min(anaBuf.length,Math.round(4000/(ctx.sampleRate/2)*anaBuf.length));   // bins up to 4 kHz
  function at(y){ var b=anaBuf[Math.floor((H-1-y)/H*top)]; return b/255; }               // y: 0 top = 4 kHz
  if(vizMode==='waterfall'){
    g.drawImage(c,-2,0);                            // scroll left, the newest column on the right
    for(var y=0;y<H;y++){ g.fillStyle=vizColor(at(y)); g.fillRect(W-2,y,2,1); }
  }else{
    g.fillStyle='#000'; g.fillRect(0,0,W,H);
    var n=48, bw=W/n;
    for(var i=0;i<n;i++){
      var v=anaBuf[Math.floor(i/n*top)]/255;
      g.fillStyle=vizColor(0.25+v*0.75); g.fillRect(i*bw+1,H-v*H,bw-2,v*H);
    }
  }
}
function vizStop(){ ana=null; cancelAnimationFrame(vizRaf); vizClear(vizMode==='off'?'':vizMode); }

// "Now playing": the sound itself goes straight to the speakers (WebAudio), but browsers only show a page in the lock
// screen, notification area and media controls (Media Session below) while a real media element plays a file; a live
// WebAudio stream through an <audio> element does not count (it is treated like a video call). So a hidden <audio>
// loops 6 s of silence while the player plays. The WAV is made here (8 kHz, 8 bit, about 48 KB), nothing to download.
var plAudio=null;
function silentWav(){
  var n=8000*6, b=new Uint8Array(44+n), v=new DataView(b.buffer);
  function str(o,t){ for(var i=0;i<t.length;i++) b[o+i]=t.charCodeAt(i); }
  str(0,'RIFF'); v.setUint32(4,36+n,true); str(8,'WAVEfmt '); v.setUint32(16,16,true); v.setUint16(20,1,true);
  v.setUint16(22,1,true); v.setUint32(24,8000,true); v.setUint32(28,8000,true); v.setUint16(32,1,true);
  v.setUint16(34,8,true); str(36,'data'); v.setUint32(40,n,true);
  b.fill(128,44);                                  // 8 bit PCM: 128 is silence
  return URL.createObjectURL(new Blob([b],{type:'audio/wav'}));
}
function outConnect(){
  eqOut.connect(ctx.destination);
  if(!plAudio){
    plAudio=document.createElement('audio'); plAudio.loop=true; plAudio.setAttribute('playsinline','');
    plAudio.src=silentWav(); document.body.appendChild(plAudio);
  }
  var p=plAudio.play();                             // from the click: allowed
  if(p&&p.catch) p.catch(function(){});             // refused: the sound plays anyway, only no "now playing"
}

// Media Session: the caller as "now playing" (lock screen, notification area, Bluetooth headset / car display)
var metaKey='';
function plMeta(cur,live,route){
  if(!('mediaSession' in navigator) || typeof MediaMetadata==='undefined') return;
  var key=(cur?cur.callsign+'|'+cur.name:'')+'|'+live+'|'+route;
  if(key===metaKey) return;
  metaKey=key;
  try{
    navigator.mediaSession.metadata=new MediaMetadata({
      title: cur ? (cur.callsign||'?')+(cur.name?' - '+cur.name:'') : 'Waiting for a call',
      artist: route+(live ? ' · ON AIR' : (cur&&cur.time ? ' · last heard '+cur.time.substring(0,5) : '')),
      album: 'ESP32 MMDVM Hotspot '+document.title.replace(/^Player - /,''),
      artwork: [{src:'/pwa-icon-192.png',sizes:'192x192',type:'image/png'},{src:'/pwa-icon-512.png',sizes:'512x512',type:'image/png'}]
    });
  }catch(e){}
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
  if(plAudio) plAudio.pause();
  if(ctx){ ctx.close(); ctx=null; }
  eqHP=eqPk=eqLP=eqOut=null; eqB=[]; vizStop();
  if('mediaSession' in navigator) try{ navigator.mediaSession.playbackState='paused'; }catch(e){}
  document.getElementById('pl-level').style.width='0';
  plStatus(msg);
}

function plToggle(){
  var btn=document.getElementById('pl-play');
  if(playing){ plStop('Stopped'); return; }
  ctx=new (window.AudioContext||window.webkitAudioContext)();   // must start from the click
  gain=ctx.createGain(); gain.gain.value=vol;
  eqBuild(); outConnect(); vizStart();             // volume -> sound -> speakers + waterfall; silent loop for "now playing"
  if('mediaSession' in navigator) try{ navigator.mediaSession.playbackState='playing'; }catch(e){}
  playAt=0; seq=0; playing=true; btn.classList.add('on'); btn.innerHTML='&#9632;';
  loadDecoder().then(function(){
      plStatus(decOld ? 'Listening - the voice decoder is older than this firmware (no DMR yet); try again later' : 'Listening');
      if(!polling) poll();
      console.log('Voice decoders from '+decFrom+(decComplete(dec)?'':' (older than '+DEC_VERSION+')'));
      // The hotspot has no copy (never had one, or /player was deleted), or an incomplete one: hand over the one
      // we have, usually from the browser's own cache, so nothing comes from the internet. Never an incomplete
      // one, and not a test build.
      if(decComplete(dec) && decFrom.indexOf('/player/')!==0 && decFrom!==localStorage.getItem('voiceUrl')){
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
// Back: a popup window (computer) closes; a page opened from the dashboard goes back to it; opened on its own
// (bookmark, home-screen app) it goes to the dashboard
function plBack(){
  if(window.opener && !window.opener.closed){ window.close(); return; }
  var ref=document.referrer;
  if(ref && ref.indexOf(location.origin+'/')===0 && history.length>1){ history.back(); return; }
  location.href='/';
}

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
    var XN={ysf2dmr:'C4FM > DMR',dmr2ysf:'DMR > YSF',nxdn2dmr:'NXDN > DMR',dmr2nxdn:'DMR > NXDN',ysf2nxdn:'C4FM > NXDN',nxdn2ysf:'NXDN > YSF'};   // cross modes: AMBE+2 like DMR
    var XI={ysf2p25:'C4FM > P25',p252ysf:'P25 > YSF'};   // cross modes: IMBE like P25 and YSF VW
    var route=mode!=='dmr' ? (XN[mode]||XI[mode]||mode.toUpperCase())+' '+(cur.dest||'') : ((cur.group?'TG ':'PRIV ')+(cur.tg||''));
    plMeta(cur,live,route+(mode==='dmr'?' · DMR':''));   // other modes have their name in the route already
    var amb=mode==='dmr'||mode==='nxdn'||!!XN[mode];
    if(live && playing && !amb && !XI[mode] && mode!=='m17' && mode!=='p25' && mode!=='dstar' && mode!=='ysf') route+='  ·  no sound for '+mode.toUpperCase()+' yet';
    if(live && playing && XI[mode] && Date.now()-lastFrameMs>3000) route+='  ·  no sound (caller in DN or encrypted?)';
    // DMR / NXDN: encrypted calls are left out by the hotspot; an old voice.js has no AMBE+2 decoder
    if(live && playing && amb && decOld) route+='  ·  no sound: the voice decoder is not updated yet';
    else if(live && playing && amb && Date.now()-lastFrameMs>3000) route+=XN[mode]&&mode!=='nxdn2dmr'&&mode!=='dmr2nxdn'&&mode!=='ysf2nxdn'?'  ·  no sound (caller in VW / FR?)':'  ·  no sound (encrypted call?)';
    // YSF: DN and VW play; no frames for 3 s during a live call means data or V/D mode 1 (or an old voice.js for DN)
    if(live && playing && mode==='ysf' && Date.now()-lastFrameMs>3000)
      route+=decOld ? '  ·  no sound: the voice decoder is not updated yet' : '  ·  no sound (YSF data or V/D mode 1?)';
    document.getElementById('pl-route').textContent=route;
    if(!plFitted){ plFitted=true; setTimeout(plFit,50); }
  }).catch(function(){}).then(function(){ setTimeout(info,1000); });
}

// ---- Talk (M17), from fernandofatech's (PU2TQF) CE fork (83e7eb8, CE PR #56): the mic is recorded and encoded here
// (Codec 2 3200, the same voice.js), the hotspot sends it to the
// reflector as your own call (network only, it does not transmit on RF). POST /api/m17-talk, a few frames each time.
var TALK_MAX_MS=180000, TALK_POST_MS=120;
var talkOn=false, talkSess=0, talkQ=[], talkBusy=false, talkEnding=false, talkStart=0, talkTimer=0, talkTick=0;
var mic=null, micCtx=null, micNode=null, rs=null, pcm8=[], c2Enc=0, encIn=0, encOut=0, talkLinked='';
var talkToggle=localStorage.getItem('plTalkToggle')==='1';
// The fixed text and the changing part in separate spans
function talkStatus(t,x){
  var el=document.getElementById('pl-talk-status'); el.textContent='';
  var a=document.createElement('span'); a.textContent=t; el.appendChild(a);
  if(x){ var b=document.createElement('span'); b.textContent=' '+x; el.appendChild(b); }
}
function talkToggleMode(on){ talkToggle=on; localStorage.setItem('plTalkToggle',on?'1':'0'); }

// 48 / 44.1 kHz from the mic -> 8 kHz for Codec 2: windowed-sinc low pass (3.6 kHz) at each output instant
function Resampler(fsIn){ this.r=fsIn/8000; this.pos=0; this.hist=new Float32Array(0); this.fc=3600/fsIn; }
Resampler.prototype.push=function(x){
  var h=this.hist, buf=new Float32Array(h.length+x.length), out=[], W=16, fc=this.fc;
  buf.set(h); buf.set(x,h.length);
  while(this.pos+W<buf.length){
    var c=this.pos, s=0;
    for(var i=Math.max(0,Math.ceil(c-W));i<=c+W;i++){
      var d=i-c, k=d===0?2*fc:Math.sin(2*Math.PI*fc*d)/(Math.PI*d);
      s+=buf[i]*k*(0.5+0.5*Math.cos(Math.PI*d/W));
    }
    out.push(s); this.pos+=this.r;
  }
  var keep=Math.max(0,Math.floor(this.pos)-W);
  this.hist=buf.slice(keep); this.pos-=keep;
  return out;
};

function encodeFrames(){                           // every 320 samples (40 ms): two Codec 2 frames = one M17 payload
  while(pcm8.length>=320){
    var hex='';
    for(var f=0;f<2;f++){
      var p=new Int16Array(dec.HEAPU8.buffer,encIn,160);
      for(var i=0;i<160;i++){ var v=pcm8[f*160+i]; p[i]=v>1?32767:v<-1?-32768:Math.round(v*32767); }
      dec._codec2_encode(c2Enc,encOut,encIn);
      for(var j=0;j<8;j++) hex+=(dec.HEAPU8[encOut+j]|256).toString(16).substr(1);
    }
    pcm8.splice(0,320);
    talkQ.push(hex);
  }
}

function micOpen(){
  if(mic) return Promise.resolve();
  if(!window.isSecureContext || !navigator.mediaDevices || !navigator.mediaDevices.getUserMedia)
    return Promise.reject(new Error('https'));
  return navigator.mediaDevices.getUserMedia({audio:{channelCount:1,echoCancellation:true,noiseSuppression:true,autoGainControl:true}})
    .then(function(st){
      mic=st;
      micCtx=new (window.AudioContext||window.webkitAudioContext)();
      var src=micCtx.createMediaStreamSource(st);
      micNode=micCtx.createScriptProcessor(1024,1,1);
      rs=new Resampler(micCtx.sampleRate);
      micNode.onaudioprocess=function(ev){
        if(!talkOn) return;
        var x=ev.inputBuffer.getChannelData(0), peak=0;
        for(var i=0;i<x.length;i++){ var a=Math.abs(x[i]); if(a>peak) peak=a; }
        document.getElementById('pl-miclevel').style.width=Math.min(100,peak*120)+'%';
        Array.prototype.push.apply(pcm8,rs.push(x));
        encodeFrames();
      };
      src.connect(micNode); micNode.connect(micCtx.destination);   // the node only runs when connected (it outputs silence)
    });
}

function talkSend(end){
  if(talkBusy) return;
  if(!talkQ.length && !end) return;
  talkBusy=true;
  var n=Math.min(25,talkQ.length), last=end&&n===talkQ.length;
  var body='s='+talkSess+'&d='+talkQ.splice(0,n).join('')+(last?'&e=1':'');
  if(last) talkEnding=false;
  fetch('/api/m17-talk',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:body})
    .then(function(r){ return r.json().catch(function(){ return {ok:r.ok}; }); })
    .then(function(d){
      if(!d.ok){
        talkStop();
        talkStatus(d.why==='busy' ? 'Busy: a call is on air, try again when it ends' :
                   d.why==='not linked' ? 'Not linked to an M17 reflector' :
                   d.why==='no callsign' ? 'Set your callsign first' : d.why==='mode' ? 'The hotspot is not in M17 mode' : 'Refused by the hotspot');
      }
    })
    .catch(function(){ talkStatus('No answer from the hotspot'); })
    .then(function(){ talkBusy=false; if(talkEnding) talkSend(true); });
}

function talkStart_(){
  if(talkOn) return;
  if(!talkLinked){ talkStatus('Not linked to an M17 reflector'); return; }
  var btn=document.getElementById('pl-talk');
  talkStatus('Opening the microphone...');
  loadDecoder().then(function(){
    if(!dec._codec2_encode) throw new Error('old');
    if(!c2Enc){ c2Enc=dec._codec2_create(0); encIn=dec._malloc(320); encOut=dec._malloc(8); }
    return micOpen();
  }).then(function(){
    if(micCtx.state==='suspended') micCtx.resume();
    talkSess=1+Math.floor(Math.random()*2000000000); talkQ=[]; pcm8=[]; talkEnding=false;
    talkOn=true; talkStart=Date.now();
    btn.classList.add('on'); document.getElementById('pl-talk-label').textContent=talkToggle?'Talking - tap to stop':'Talking - let go to stop';
    talkTimer=setInterval(function(){
      talkSend(false);
      var s=Math.round((Date.now()-talkStart)/1000);
      talkStatus('On air',s+' s → '+talkLinked);
      if(Date.now()-talkStart>TALK_MAX_MS) talkStop();
    },TALK_POST_MS);
  }).catch(function(e){
    talkStatus(e.message==='https' ? 'The browser opens the microphone only on an https page: use an https reverse proxy in front of the hotspot, or allow this address in Chrome (chrome://flags, Insecure origins treated as secure)' :
               e.message==='old' ? 'The voice decoder on this hotspot is older and cannot encode yet' :
               'No microphone:',String(e.message||e.name||e));
  });
}

function talkStop(){
  if(!talkOn) return;
  talkOn=false; clearInterval(talkTimer);
  encodeFrames(); talkEnding=true; talkSend(true);
  var btn=document.getElementById('pl-talk'); btn.classList.remove('on');
  document.getElementById('pl-talk-label').textContent=talkToggle?'Tap to talk':'Hold to talk';
  document.getElementById('pl-miclevel').style.width='0';
  talkStatus('Ready','· '+talkLinked);
}
function talkTap(){ if(talkOn) talkStop(); else talkStart_(); }

(function(){
  var b=document.getElementById('pl-talk');
  b.addEventListener('pointerdown',function(e){ e.preventDefault(); if(talkToggle) talkTap(); else talkStart_(); });
  ['pointerup','pointercancel','pointerleave'].forEach(function(ev){ b.addEventListener(ev,function(){ if(!talkToggle) talkStop(); }); });
  b.addEventListener('contextmenu',function(e){ e.preventDefault(); });
  document.addEventListener('keydown',function(e){ if(e.code==='Space' && !e.repeat && e.target.tagName!=='INPUT'){ e.preventDefault(); if(talkToggle) talkTap(); else talkStart_(); } });
  document.addEventListener('keyup',function(e){ if(e.code==='Space' && !talkToggle){ e.preventDefault(); talkStop(); } });
  document.getElementById('pl-talk-toggle').checked=talkToggle;
  document.getElementById('pl-talk-label').textContent=talkToggle?'Tap to talk':'Hold to talk';
  // Headset / earbuds button (play / pause) while the player plays: start and stop talking
  if('mediaSession' in navigator){
    // Linked in M17: the headset button is the PTT (Fernando's); otherwise play / pause start and stop listening
    ['play','pause','stop'].forEach(function(a){ try{ navigator.mediaSession.setActionHandler(a,function(){
      if(talkLinked) talkTap();
      else if(a==='play'){ if(!playing) plToggle(); }
      else if(playing) plStop('Stopped');
    }); }catch(e){} });
  }
})();

// The talk card: only while the hotspot is in M17 mode and linked (other builds have no /api/m17-status: hidden)
function talkInfo(){
  fetch('/api/m17-status',{cache:'no-store'}).then(function(r){ if(!r.ok) throw 0; return r.json(); }).then(function(d){
    var card=document.getElementById('pl-talk-card'), was=card.style.display;
    talkLinked=d.linked ? (d.reflector+' '+d.reflector_module) : '';
    card.style.display=talkLinked||talkOn ? '' : 'none';
    if(!talkLinked && talkOn) talkStop();
    if(talkLinked && !talkOn && !document.getElementById('pl-talk-status').textContent) talkStatus('Ready','· '+talkLinked);
    if(was!==card.style.display) setTimeout(plFit,50);
  }).catch(function(){ document.getElementById('pl-talk-card').style.display='none'; })
    .then(function(){ setTimeout(talkInfo,3000); });
}
talkInfo();
document.getElementById('pl-agc').checked=agcOn;
document.getElementById('pl-eq').value=EQ[eqName]?eqName:'flat';
eqSet(document.getElementById('pl-eq').value);
document.querySelectorAll('#pl-eqc input').forEach(function(el,i){ el.value=eqC[i]; eqBand(i,eqC[i]); });
vizClear(vizMode==='off'?'':vizMode);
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
