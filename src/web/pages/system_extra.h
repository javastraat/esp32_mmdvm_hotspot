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
 * system_extra.h - Extra System Tools
 *
 * Provides interface for:
 * - Bootlogos package installer (LittleFS and SD card)
 * - Boot Screen Maker: callsign or picture boot logo made in the browser (TFT colour / OLED 1-bit)
 */

#ifndef WEB_SYSTEM_EXTRA_H
#define WEB_SYSTEM_EXTRA_H

#include <Arduino.h>
#include "src/web/include/html_out.h"
#include "src/web/include/styles.h"
#include "src/web/include/navigation.h"
#include "src/web/include/utils.h"

extern bool sdcardEnabled;
extern String userCallsign;
extern String firmwareVersion;

// Text safe inside a JS single-quoted string in the page (callsign, version)
static String blJsSafe(const String &s)
{
  String out;
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (isalnum((unsigned char)c) || c == '-' || c == '_' || c == '/' || c == '.' || c == ' ') out += c;
  }
  return out;
}
String getSystemExtraPageHTML()
{
  HtmlOut html;
  html.reserve(32000);
  html = "<!DOCTYPE html><html lang='en'><head>";
  html += "<meta charset='UTF-8'>";
  html += "<meta name='viewport' content='width=device-width, initial-scale=1.0'>";
  html += "<title>System Extras</title>";
  html += getSharedStyles();
  html += "</head><body>";
  html += getNavigation("system-extra");

  html += "<div class='container'>";
  html += "<h1>System Extras</h1>";
  html += "<p>Extra tools and packages for the ESP32 MMDVM hotspot.</p>";
  html += "<div class='admin-grid'>";

  // Card: Bootlogos installer (OLED mono pack or TFT colour pack, picked at compile time)
  html += "<div class='card'>";
#if BOARD_HAS_TFT
  html += "<h3>Colour Bootlogos Package</h3>";
  html += "<p style='font-size:0.85em;color:var(--text-muted);margin-bottom:12px;'>Download the official colour bootlogos package from GitHub and extract it to <code>/bootlogos_tft</code> on the target filesystem. Existing files are overwritten. "
          "<a href='https://github.com/javastraat/esp32_mmdvm_hotspot/tree/main/images/bootlogos_tft' target='_blank' style='color:var(--link-color);'>Preview available logos &rarr;</a></p>";
#else
  html += "<h3>Bootlogos Package</h3>";
  html += "<p style='font-size:0.85em;color:var(--text-muted);margin-bottom:12px;'>Download the official bootlogos package from GitHub and extract it to <code>/bootlogos</code> on the target filesystem. Existing files are overwritten. "
          "<a href='https://github.com/javastraat/esp32_mmdvm_hotspot/tree/main/images/bootlogos' target='_blank' style='color:var(--link-color);'>Preview available logos &rarr;</a></p>";
#endif

  html += "<button class='btn btn-primary' id='bl-lfs-btn' onclick='blInstall(\"littlefs\")' style='margin-right:8px;margin-bottom:8px;'>Install to Flash (LittleFS)</button>";
  if (sdcardEnabled) {
    html += "<button class='btn btn-primary' id='bl-sd-btn' onclick='blInstall(\"sdcard\")' style='margin-bottom:8px;'>Install to SD Card</button>";
  }

  html += "<div id='bl-progress' style='display:none;margin-top:12px;'>";
  html += "  <div class='progress-bar'>";
  html += "    <div id='bl-progress-fill' class='progress-fill'></div>";
  html += "    <div id='bl-progress-text' class='progress-text'>0%</div>";
  html += "  </div>";
  html += "</div>";
  html += "<div id='bl-status' style='margin-top:10px;font-size:0.9em;color:var(--text-muted);'></div>";
  html += "</div>";

  // Card: Boot Screen Maker. The browser draws the logo (callsign or picture) on a canvas and uploads
  // the finished file to /api/bootlogo-maker: TFT = TL01 colour logo (320x170, the bottom 20 px stay the
  // firmware's credits strip), OLED = 128x64 1-bit /bootlogo.bin. TFT version from fernandofatech's
  // CE fork; OLED version added here.
  html += "<div class='card' style='grid-column:1/-1;'>";
  html += "<h3>Boot Screen Maker</h3>";
#if BOARD_HAS_TFT
  html += "<p style='font-size:0.85em;color:var(--text-muted);margin-top:0;'>Make your own boot screen: your callsign or a picture. The strip at the bottom (credits and version) always stays.</p>";
#else
  html += "<p style='font-size:0.85em;color:var(--text-muted);margin-top:0;'>Make your own OLED boot logo (128x64, black and white): your callsign or a picture.</p>";
#endif
  html += R"BL(<div style='display:flex;flex-wrap:wrap;gap:20px;align-items:flex-start;'>
<div style='flex:1;min-width:260px;'>
<div class='metric'><span class='metric-label'>Show:</span><span>
<label><input type='radio' name='blMode' value='txt' checked onchange='bmDraw()'> Callsign / text</label>
<label style='margin-left:12px;'><input type='radio' name='blMode' value='img' onchange='bmDraw()'> Image</label></span></div>
<div id='bmTxtBox'>
<div class='metric'><span class='metric-label'>Text:</span><input type='text' id='bmT1' maxlength='16' placeholder='Callsign' oninput='bmAutoName();bmDraw()' style='width:160px;'></div>
<div class='metric'><span class='metric-label'>Second line:</span><input type='text' id='bmT2' maxlength='24' placeholder='optional' oninput='bmDraw()' style='width:160px;'></div>
<div class='metric bm-tft'><span class='metric-label'>Text colour:</span><input type='color' id='bmFg' value='#ffffff' oninput='bmDraw()'></div>
<div class='metric bm-tft'><span class='metric-label'>Background:</span><input type='color' id='bmTxtBg' value='#08141e' oninput='bmDraw()'></div>
</div>
<div id='bmImgBox' style='display:none;'>
<div class='metric'><span class='metric-label'>Image file:</span><input type='file' id='bmFile' accept='image/png,image/jpeg,image/gif,image/webp' onchange='bmLoad(this)'></div>
<div class='metric bm-tft'><span class='metric-label'>Background:</span><input type='color' id='bmImgBg' value='#08141e' oninput='bmDraw()'></div>
<div class='metric'><span class='metric-label'>Fill the area:</span><span><input type='checkbox' id='bmFill' onchange='bmDraw()'> crop to fill (no borders)</span></div>
<div class='metric bm-oled'><span class='metric-label'>Dither:</span><span><input type='checkbox' id='bmDither' checked onchange='bmDraw()'> shades as dots (photos)</span></div>
</div>
<div class='metric'><span class='metric-label'>Name:</span><input type='text' id='bmName' maxlength='24' placeholder='name in the logo list' oninput='bmNameEdited=true' style='width:160px;'></div>
<div class='metric bm-oled'><span class='metric-label'>Invert:</span><span><input type='checkbox' id='bmInv' onchange='bmDraw()'> black on white</span></div>
<div class='action-buttons-vertical' style='margin-top:15px;'>
<button class='btn btn-success' onclick='bmSave()'>Save to hotspot</button>
<button class='btn btn-danger' onclick='bmReset()'>Back to the default</button>
</div>
<p id='bmStatus' style='font-size:0.85em;margin-top:8px;'></p>
</div>
<div style='flex:0 1 640px;'>
<div style='font-size:0.85em;color:var(--text-muted);margin-bottom:4px;'>Preview (what the screen shows)</div>
<canvas id='bmPrev' style='width:100%;max-width:640px;image-rendering:pixelated;border:1px solid var(--border-color);border-radius:4px;background:#000;'></canvas>
</div></div>)BL";
  html += "</div>";
#if BOARD_HAS_TFT
  html += "<script>var BM={tft:1,w:320,h:170,a:150,";
#else
  html += "<script>var BM={tft:0,w:128,h:64,a:64,";
#endif
  html += "ver:'" + blJsSafe(firmwareVersion) + "',call:'" + blJsSafe(userCallsign) + "'};</script>";
  html += R"BL(<script>
(function(){
var W=BM.w,H=BM.h,A=BM.a,img=null;
var lc=document.createElement('canvas');lc.width=W;lc.height=H;
var pv=document.getElementById('bmPrev');pv.width=W;pv.height=H;
document.querySelectorAll(BM.tft?'.bm-oled':'.bm-tft').forEach(function(e){e.style.display='none';});
if(BM.call)document.getElementById('bmT1').value=BM.call;
function $(i){return document.getElementById(i);}
// Name of the copy in the logo folder: from the callsign / first line, or the image file name,
// until the user types one
var imgName='';window.bmNameEdited=false;
function clean(t){return t.toLowerCase().replace(/[ .]+/g,'_').replace(/[^a-z0-9_-]/g,'').replace(/^_+|_+$/g,'').slice(0,24);}
window.bmAutoName=function(){if(bmNameEdited)return;$('bmName').value=mode()==='img'?imgName:clean($('bmT1').value.trim());};
function mode(){return document.querySelector('input[name=blMode]:checked').value;}
window.bmLoad=function(el){var f=el.files&&el.files[0];if(!f)return;imgName=clean(f.name.replace(/\.[^.]*$/,''));bmAutoName();var im=new Image();
im.onload=function(){img=im;if(BM.tft){var c=document.createElement('canvas');c.width=c.height=1;var x=c.getContext('2d');x.drawImage(im,0,0);
var p=x.getImageData(0,0,1,1).data;$('bmImgBg').value='#'+[p[0],p[1],p[2]].map(function(v){return ('0'+v.toString(16)).slice(-2);}).join('');}bmDraw();};
im.onerror=function(){$('bmStatus').textContent='This image could not be read.';};
im.src=URL.createObjectURL(f);};
function fit(x,t,max,w){var s=max;x.font='bold '+s+'px sans-serif';while(s>6&&x.measureText(t).width>w){s--;x.font='bold '+s+'px sans-serif';}return s;}
// OLED: canvas to black/white (threshold or Floyd-Steinberg), in place; returns the 1-bit pixels
function mono(x,dither,inv){var id=x.getImageData(0,0,W,H),d=id.data,g=new Float32Array(W*H),bits=new Uint8Array(W*H);
for(var i=0;i<W*H;i++)g[i]=0.299*d[i*4]+0.587*d[i*4+1]+0.114*d[i*4+2];
for(var y=0;y<H;y++)for(var x0=0;x0<W;x0++){var i=y*W+x0,o=g[i]>=128?255:0,e=g[i]-o;bits[i]=o?1:0;
if(dither){if(x0+1<W)g[i+1]+=e*7/16;if(y+1<H){if(x0>0)g[i+W-1]+=e*3/16;g[i+W]+=e*5/16;if(x0+1<W)g[i+W+1]+=e/16;}}}
for(var i=0;i<W*H;i++){if(inv)bits[i]^=1;var v=bits[i]?255:0;d[i*4]=d[i*4+1]=d[i*4+2]=v;d[i*4+3]=255;}
x.putImageData(id,0,0);return bits;}
var bits=null;
window.bmDraw=function(){var m=mode();bmAutoName();$('bmImgBox').style.display=m==='img'?'':'none';$('bmTxtBox').style.display=m==='txt'?'':'none';
var x=lc.getContext('2d');x.imageSmoothingQuality='high';
var bg=BM.tft?$(m==='img'?'bmImgBg':'bmTxtBg').value:'#000';x.fillStyle=bg;x.fillRect(0,0,W,H);
if(m==='img'){if(img){var cov=$('bmFill').checked,iw=img.naturalWidth,ih=img.naturalHeight;
var sc=cov?Math.max(W/iw,A/ih):Math.min(W/iw,A/ih),w=iw*sc,h=ih*sc;
x.save();x.beginPath();x.rect(0,0,W,A);x.clip();x.drawImage(img,(W-w)/2,(A-h)/2,w,h);x.restore();}}
else{var t1=$('bmT1').value.trim(),t2=$('bmT2').value.trim(),pad=BM.tft?16:4;
x.fillStyle=BM.tft?$('bmFg').value:'#fff';x.textAlign='center';x.textBaseline='middle';
if(t1){fit(x,t1,t2?A*0.5:A*0.75,W-pad);x.fillText(t1,W/2,t2?A*0.38:A/2+2);}
if(t2){fit(x,t2,t1?A*0.2:A*0.4,W-pad);x.fillText(t2,W/2,t1?A*0.82:A/2);}}
if(!BM.tft)bits=mono(x,m==='img'&&$('bmDither').checked,$('bmInv').checked);
var p=pv.getContext('2d');p.drawImage(lc,0,0);
if(BM.tft){p.fillStyle='rgb(8,20,30)';p.fillRect(0,H-20,W,20);p.textAlign='center';p.textBaseline='top';
p.fillStyle='rgb(255,190,60)';p.font='8px monospace';p.fillText('PD2EMC & PD8JO  '+BM.ver,W/2,H-14);}};
// TFT: TL01 RLE RGB565, fewer colour bits until it fits in the 120000 byte limit
function encTft(){var d=lc.getContext('2d').getImageData(0,0,W,H).data,masks=[0xFFFF,0xF7DE,0xE79C,0xC718,0x8610],out;
for(var q=0;q<masks.length;q++){var mk=masks[q];out=[84,76,48,49,W&255,W>>8,H&255,H>>8];var prev=-1,run=0;
for(var i=0;i<W*H;i++){var c=(((d[i*4]>>3)<<11)|((d[i*4+1]>>2)<<5)|(d[i*4+2]>>3))&mk;
if(c===prev&&run<255)run++;else{if(run)out.push(run,prev&255,prev>>8);prev=c;run=1;}}
out.push(run,prev&255,prev>>8);if(out.length<118000)break;}
return out.length<118000?new Uint8Array(out):null;}
// OLED: 128x64, 1 bit per pixel, MSB first, row by row (1024 bytes, same as /bootlogo.bin)
function encOled(){var out=new Uint8Array(W*H/8);for(var i=0;i<W*H;i++)if(bits[i])out[i>>3]|=0x80>>(i&7);return out;}
window.bmSave=function(){var st=$('bmStatus');
if(mode()==='img'&&!img){st.textContent='Choose an image first.';return;}
if(mode()==='txt'&&!$('bmT1').value.trim()&&!$('bmT2').value.trim()){st.textContent='Type a text first.';return;}
var nm=clean($('bmName').value);$('bmName').value=nm;
if(!nm){st.textContent='Give the logo a name first (it is kept under that name in the logo list).';return;}
bmDraw();var b=BM.tft?encTft():encOled();
if(!b){st.textContent='This image has too much detail for the screen memory. Try a simpler image.';return;}
var fd=new FormData();fd.append('file',new Blob([b],{type:'application/octet-stream'}),BM.tft?'bootlogo_tft.bin':'bootlogo.bin');
st.textContent='Saving...';
fetch('/api/bootlogo-maker?name='+encodeURIComponent(nm),{method:'POST',body:fd}).then(function(r){return r.text().then(function(t){if(!r.ok)throw t;st.textContent=t.replace(/^OK: /,'');});})
.catch(function(e){st.textContent=String(e);});};
window.bmReset=function(){var st=$('bmStatus');
fetch('/api/bootlogo-maker/reset',{method:'POST'}).then(function(r){if(!r.ok)throw r.status;st.textContent='Default boot screen restored.';})
.catch(function(e){st.textContent='Error: '+e;});};
bmDraw();
})();
</script>)BL";

  html += "</div>"; // Close admin-grid

  html += "<script>";
  html += "window.showModal = function(contentFn) { var overlay = document.createElement('div'); overlay.className = 'modal-overlay'; var box = document.createElement('div'); box.className = 'modal-box'; contentFn(box, function() { document.body.removeChild(overlay); }); overlay.appendChild(box); overlay.addEventListener('click', function(e) { if (e.target === overlay) document.body.removeChild(overlay); }); document.body.appendChild(overlay); return overlay; };";
  html += "window.showAlert = function(msg) { showModal(function(box, close) { box.innerHTML = '<h4>' + msg + '</h4>'; var btns = document.createElement('div'); btns.className = 'modal-buttons'; var ok = document.createElement('button'); ok.textContent = 'OK'; ok.className = 'btn btn-primary'; ok.onclick = close; btns.appendChild(ok); box.appendChild(btns); }); };";

  // Bootlogos installer JS
  html += "var blPollTimer = null;";
  html += "function blSetBusy(busy) {";
  html += "  var lfsBtn = document.getElementById('bl-lfs-btn');";
  html += "  if (lfsBtn) lfsBtn.disabled = busy;";
  html += "  var sdBtn = document.getElementById('bl-sd-btn');";
  html += "  if (sdBtn) sdBtn.disabled = busy;";
  html += "  document.getElementById('bl-progress').style.display = busy ? 'block' : 'none';";
  html += "}";
  html += "function blUpdateStatus(data) {";
  html += "  var fill = document.getElementById('bl-progress-fill');";
  html += "  var txt  = document.getElementById('bl-progress-text');";
  html += "  var stat = document.getElementById('bl-status');";
  html += "  if (fill) fill.style.width = data.progress + '%';";
  html += "  if (txt)  txt.textContent  = data.progress + '%';";
  html += "  if (stat) stat.textContent = data.status + (data.active && data.files > 0 ? ' (' + data.files + ' files)' : '');";
  html += "  if (!data.active) {";
  html += "    if (blPollTimer) { clearInterval(blPollTimer); blPollTimer = null; }";
  html += "    blSetBusy(false);";
  html += "    var isDone = data.status && data.status.indexOf('Done') === 0;";
  html += "    if (stat) stat.style.color = isDone ? 'var(--ok-color)' : 'var(--bad-color)';";
  html += "  }";
  html += "}";
  html += "function blPoll() {";
  html += "  fetch('/api/bootlogos/status').then(function(r){return r.json();}).then(blUpdateStatus).catch(function(){});";
  html += "}";
  html += "function blInstall(target) {";
  html += "  var dest = target === 'sdcard' ? 'SD Card' : 'Flash (LittleFS)';";
  html += "  showModal(function(box, close) {";
  html += "    box.innerHTML = '<h4>Install Bootlogos Package?</h4><p style=\"margin:8px 0 16px;font-size:0.9em;color:var(--text-muted);\">This will download the bootlogos package from GitHub and extract it to <b>' + dest + '</b>. Existing files will be overwritten.</p>';";
  html += "    var btns = document.createElement('div'); btns.className = 'modal-buttons';";
  html += "    var ok = document.createElement('button'); ok.textContent = 'Install'; ok.className = 'btn btn-primary';";
  html += "    var cancel = document.createElement('button'); cancel.textContent = 'Cancel'; cancel.className = 'btn btn-secondary'; cancel.style.marginLeft = '8px';";
  html += "    ok.onclick = function() { close(); blDoInstall(target); };";
  html += "    cancel.onclick = close;";
  html += "    btns.appendChild(ok); btns.appendChild(cancel); box.appendChild(btns);";
  html += "  });";
  html += "}";
  html += "function blDoInstall(target) {";
  html += "  blSetBusy(true);";
  html += "  document.getElementById('bl-status').textContent = 'Starting...';";
  html += "  document.getElementById('bl-status').style.color = 'var(--text-muted)';";
  html += "  document.getElementById('bl-progress-fill').style.width = '0%';";
  html += "  document.getElementById('bl-progress-text').textContent = '0%';";
  html += "  fetch('/api/bootlogos/install?target=' + target, {method:'POST'})";
  html += "    .then(function(r){return r.json();})";
  html += "    .then(function(d){";
  html += "      if (d.status === 'started') {";
  html += "        if (blPollTimer) clearInterval(blPollTimer);";
  html += "        blPollTimer = setInterval(blPoll, 1000);";
  html += "      } else {";
  html += "        blSetBusy(false);";
  html += "        document.getElementById('bl-status').textContent = d.message || d.status;";
  html += "        document.getElementById('bl-status').style.color = 'var(--bad-color)';";
  html += "      }";
  html += "    })";
  html += "    .catch(function(){";
  html += "      blSetBusy(false);";
  html += "      document.getElementById('bl-status').textContent = 'Network error';";
  html += "      document.getElementById('bl-status').style.color = 'var(--bad-color)';";
  html += "    });";
  html += "}";

  html += "</script>";

  html += "</div>"; // Close container
  html += getFooter();
  html += "</body></html>";
  return html;
}

#endif // WEB_SYSTEM_EXTRA_H
