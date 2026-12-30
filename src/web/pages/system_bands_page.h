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
 * system_bands_page.h - Band Conditions page: HF per band and solar data (system_bands.h). Filled by /api/bands.
 */
#pragma once
#include <Arduino.h>
#include "src/web/include/html_out.h"
#include "src/web/include/styles.h"
#include "src/web/include/navigation.h"
#include "src/web/include/utils.h"

String getSystemBandsPageHTML()
{
  HtmlOut html;
  html.reserve(24000);
  html = "<!DOCTYPE html><html lang='en'><head>";
  html += "<meta charset='UTF-8'>";
  html += "<meta name='viewport' content='width=device-width, initial-scale=1.0'>";
  html += "<title>Band Conditions</title>";
  html += getSharedStyles();
  html += "</head><body>";
  html += getNavigation("system-bands");
  html += R"BANDS(<style>
#b-table{width:100%;border-collapse:collapse}#b-table th,#b-table td{padding:8px 6px;text-align:left;border-bottom:1px solid rgba(128,128,128,0.25)}
.b-c{display:inline-block;min-width:58px;padding:3px 8px;border-radius:5px;text-align:center;font-weight:bold;color:#fff;background:#6c757d}
.b-now{background:rgba(128,128,128,0.18)}
.b-Good{background:#1e7e34}.b-Fair{background:#ffc107;color:#222}.b-Poor{background:#c82333}
</style>
<div class='container'>
<h1>Band Conditions</h1>
<p>How good the HF bands are now, by day and by night.</p>
<div class='card'>
<h3>Band Conditions</h3>
<div class='metric'><span class='metric-label'>Show band conditions:</span><label class='switch'><input type='checkbox' id='b-on' onchange='bSet(this.checked)'><span class='slider'></span></label></div>
<p id='b-msg' style='font-size:0.9em;min-height:1.3em;margin:8px 0 0'></p>
</div>
<div id='b-data' style='display:none'>
<div class='card' style='margin-top:20px'>
<h3>HF bands</h3>
<div id='b-warn' style='display:none;margin-bottom:10px;padding:8px 10px;border-radius:5px;background:#ffc107;color:#222;font-weight:bold'></div>
<table id='b-table'><thead><tr><th>Band</th><th id='b-day'>Day</th><th id='b-night'>Night</th></tr></thead><tbody id='b-rows'></tbody></table>
</div>
<div class='card' style='margin-top:20px'>
<h3>Sun and earth</h3>
<div id='b-nums'></div>
</div>
</div>
<div class='info' style='margin-top:20px'>
<b>Solar flux (SFI):</b> higher is better for the high bands, 17 to 10 metres; below 80 they are often closed. <b>A and K index:</b> how disturbed the magnetic
field of the earth is, over a day and in the last 3 hours. Low is good; from K 5 there is a storm.<br>
The conditions are a calculation for the whole world, not a measurement at your place. While this is on, the hotspot gets them every 3 hours, when the radio is
quiet. <b>Now</b> is day or night at the location in <a href='/system-hotspot' style='color:var(--link-color)'>Hotspot Config</a>; the location is not sent to anyone.
On TFT boards there is also a screen: turn the knob.<br>
Data: <a href='https://www.hamqsl.com/solar.html' target='_blank' rel='noopener' style='color:var(--link-color)'>HAMQSL.com</a>, by Paul Herrman, N0NBH. Storm warnings, and the numbers when that site does not answer: NOAA Space Weather Prediction Center.
</div>
</div>
<script>
function el(id) { return document.getElementById(id); }
function bCell(tr, text, cond, now) {
  var td = document.createElement('td'); if (now) td.className = 'b-now';
  if (cond) { var s = document.createElement('span'); s.className = 'b-c b-' + text; s.textContent = text; td.appendChild(s); } else td.textContent = text;
  tr.appendChild(td);
}
function bNum(name, value) {
  if (value === '' || value === -1) return;
  var d = document.createElement('div'), a = document.createElement('span'), b = document.createElement('span');
  d.className = 'metric'; a.className = 'metric-label'; b.className = 'metric-value';
  a.textContent = name + ':'; b.textContent = value; d.appendChild(a); d.appendChild(b); el('b-nums').appendChild(d);
}
function bShow(d) {
  el('b-on').checked = d.on;
  el('b-data').style.display = d.have ? '' : 'none';
  el('b-msg').textContent = !d.on ? '' : d.have ? (d.when ? 'Data of ' + d.when + (d.old ? ': this is old, there is nothing newer yet' : '') : '') + (d.noaa ? '. HAMQSL.com does not answer: only the numbers, from NOAA' : '') + (d.why ? (d.when ? '. ' : '') + d.why : '') : d.why;
  el('b-msg').style.color = d.have && d.old ? 'var(--bad-color)' : '';
  if (!d.have) return;
  el('b-rows').innerHTML = ''; el('b-nums').innerHTML = '';
  el('b-warn').textContent = d.warn; el('b-warn').style.display = d.warn ? '' : 'none';
  el('b-day').textContent = d.day == 1 ? 'Day (now)' : 'Day'; el('b-day').className = d.day == 1 ? 'b-now' : '';
  el('b-night').textContent = d.day == 0 ? 'Night (now)' : 'Night'; el('b-night').className = d.day == 0 ? 'b-now' : '';
  d.bands.forEach(function(b) { var tr = document.createElement('tr'); bCell(tr, b[0]); bCell(tr, b[1], 1, d.day == 1); bCell(tr, b[2], 1, d.day == 0); el('b-rows').appendChild(tr); });
  bNum('Solar flux (SFI)', d.flux); bNum('A index', d.a); bNum('K index', d.k); bNum('Sunspots', d.spots);
  bNum('X-rays', d.xray); bNum('Magnetic field', d.field.toLowerCase().replace('unsettld', 'unsettled')); bNum('Noise', d.noise);
}
function bLoad() { return fetch('/api/bands').then(function(r) { if (!r.ok) throw 0; return r.json(); }).then(bShow).catch(function() {}); }
function bSet(on) {
  fetch('/api/bands', {method: 'POST', headers: {'Content-Type': 'application/x-www-form-urlencoded'}, body: 'on=' + (on ? 1 : 0)})
    .then(function(r) { return r.text().then(function(t) { if (!r.ok) alert(t); bLoad(); }); }).catch(function() { bLoad(); });
}
function bPoll() { bLoad().then(function() { setTimeout(bPoll, 5000); }); }
bPoll();
</script>
)BANDS";
  html += getFooter();
  html += "</body></html>";
  return html;
}
