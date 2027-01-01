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
 * service_nets.h - Net Reminder page: a message a few minutes before a net starts (system_nets.h).
 * Filled by /api/nets.
 */
#pragma once
#include <Arduino.h>
#include "src/web/include/html_out.h"
#include "src/web/include/styles.h"
#include "src/web/include/navigation.h"
#include "src/web/include/utils.h"

String getServiceNetsPageHTML()
{
  HtmlOut html;
  html.reserve(30000);
  html = "<!DOCTYPE html><html lang='en'><head>";
  html += "<meta charset='UTF-8'>";
  html += "<meta name='viewport' content='width=device-width, initial-scale=1.0'>";
  html += "<title>Net Reminder</title>";
  html += getSharedStyles();
  html += "</head><body>";
  html += getNavigation("service-nets");
  html += R"NETS(<style>
#n-time{color-scheme:light}[data-theme=dark] #n-time{color-scheme:dark}
#n-form .metric{gap:10px}#n-form input,#n-form select{width:210px;max-width:60%;box-sizing:border-box}
</style>
<div class='container'>
<h1>Net Reminder</h1>
<p>Get a message a few minutes before a net starts.</p>
<div id='n-tg' class='info' style='display:none;margin-bottom:15px;'>Telegram is off, so no Telegram messages are sent. Turn it on in <a href='/service-telegram' style='color:var(--link-color)'>Telegram Config</a>.</div>
<div id='n-pg' class='info' style='display:none;margin-bottom:15px;'></div>
<div id='n-dm' class='info' style='display:none;margin-bottom:15px;'></div>
<div id='n-clock' class='info' style='display:none;margin-bottom:15px;'>The clock of the hotspot is not set yet, so no reminders are sent. See the time server in <a href='/system-network' style='color:var(--link-color)'>Network Config</a>.</div>
<div class='card'>
<h3>Nets <span id='n-count' style='font-weight:normal;opacity:0.7;font-size:0.8em'></span></h3>
<div id='n-list'><p>Loading...</p></div>
</div>
<div class='card' id='n-card' style='margin-top:20px;scroll-margin-top:80px'>
<h3 id='n-title'>Add a net</h3>
<form id='n-form' onsubmit='nSave();return false;'>
<div class='metric'><label class='metric-label' for='n-day'>Day:</label><select id='n-day'></select></div>
<div class='metric'><label class='metric-label' for='n-time'>Time:</label><input id='n-time' type='time' value='20:00'></div>
<div class='metric'><label class='metric-label' for='n-where'>Talkgroup or reflector:</label><input id='n-where' type='text' maxlength='23' autocomplete='off' autocapitalize='characters' placeholder='e.g. 91'></div>
<div class='metric'><label class='metric-label' for='n-name'>Name:</label><input id='n-name' type='text' maxlength='39' autocomplete='off' placeholder='e.g. Club net (optional)'></div>
<div class='metric'><label class='metric-label' for='n-before'>Reminder:</label><select id='n-before'></select></div>
<div style='margin-top:12px'><button class='btn btn-success' type='submit' id='n-ok'>Add</button>
<button class='btn btn-primary' type='button' id='n-cancel' style='display:none' onclick='nEdit(null)'>Cancel</button></div>
</form>
<p id='n-msg' style='font-size:0.9em;min-height:1.3em'></p>
</div>
<div class='info' style='margin-top:20px'>
The time is the local time of the hotspot<span id='n-now'></span>. A name or a talkgroup is enough; you can fill in both.<br>
One reminder for each time the net is on, for example "Sunday net at 20:00 on TG 204, in 10 minutes". <b>Screen:</b> for 10 seconds on the screen of the
hotspot, also during a call. <b>Telegram:</b> a message at once. <b>Pager:</b> a page to your own number; POCSAG must be on.
<b>DMR text:</b> a text message on your own DMR radio, when the radio is quiet. The hotspot must be in DMR mode.<br>
There are no reminders in the <a href='/system-hotspot#quiet' style='color:var(--link-color)'>quiet hours</a>. The hotspot does not link the talkgroup for you.
</div>
</div>
<script>
var nDays = ['Every day', 'Monday', 'Tuesday', 'Wednesday', 'Thursday', 'Friday', 'Saturday', 'Sunday'], nId = 0;
function el(id) { return document.getElementById(id); }
function nOption(sel, value, text) { var o = document.createElement('option'); o.value = value; o.textContent = text; sel.appendChild(o); }
function nBefore(m) { return m == 0 ? 'At the start' : m + (m == 1 ? ' minute' : ' minutes') + ' before'; }
nDays.forEach(function(d, i) { nOption(el('n-day'), i, d); });
[0, 5, 10, 15, 30, 60].forEach(function(m) { nOption(el('n-before'), m, nBefore(m)); });
el('n-day').value = 7; el('n-before').value = 10;
function nMsg(t, bad) { el('n-msg').textContent = t; el('n-msg').style.color = bad ? 'var(--bad-color)' : ''; }
function nPost(url, body, done) {
  fetch(url, {method: 'POST', headers: {'Content-Type': 'application/x-www-form-urlencoded'}, body: body})
    .then(function(r) { return r.text().then(function(t) { if (r.ok && done) done(); nMsg(t, !r.ok); nLoad(); }); })
    .catch(function() { nMsg('No answer from the hotspot.', true); nLoad(); });
}
function nEdit(e) {                                  // null = back to adding
  nId = e ? e.id : 0;
  el('n-title').textContent = e ? 'Change a net' : 'Add a net';
  el('n-ok').textContent = e ? 'Save' : 'Add';
  el('n-cancel').style.display = e ? '' : 'none';
  el('n-where').value = e ? e.where : ''; el('n-name').value = e ? e.name : '';
  nMsg('');
  if (!e) return;
  var b = el('n-before');
  if (![].some.call(b.options, function(o) { return o.value == e.before; })) nOption(b, e.before, nBefore(e.before));
  el('n-day').value = e.day; el('n-time').value = e.time; b.value = e.before;
  el('n-card').scrollIntoView({behavior: 'smooth'});
}
function nSave() {
  nPost('/api/nets-save', 'id=' + nId + '&day=' + el('n-day').value + '&time=' + encodeURIComponent(el('n-time').value) + '&before=' + el('n-before').value +
    '&where=' + encodeURIComponent(el('n-where').value) + '&name=' + encodeURIComponent(el('n-name').value), function() { nEdit(null); });
}
function nIn(m) {
  if (m < 0) return '';
  if (m == 0) return 'starts now';
  var d = Math.floor(m / 1440), h = Math.floor(m % 1440 / 60), p = [];
  if (d) p.push(d + ' d');
  if (h) p.push(h + ' h');
  if (!d && m % 60) p.push(m % 60 + ' min');
  return 'in ' + p.join(' ');
}
function nButton(text, title, cls, click) {
  var x = document.createElement('button'); x.type = 'button'; x.className = 'btn ' + cls; x.textContent = text; x.title = title; x.onclick = click;
  return x;
}
function nShow(d) {
  function uses(way) { return d.items.some(function(e) { return e.w & way; }); }
  el('n-tg').style.display = !d.telegram && uses(2) ? '' : 'none';
  el('n-pg').style.display = d.pager && uses(4) ? '' : 'none';
  el('n-pg').innerHTML = (d.pager == 1 ? 'POCSAG is off, so no pages are sent. Turn it on in ' : 'There is no pager number yet, so no pages are sent. Fill it in on ') +
    '<a href="/mode-pocsag" style="color:var(--link-color)">POCSAG Mode</a>.';
  el('n-dm').style.display = d.dmr && uses(8) ? '' : 'none';
  el('n-dm').innerHTML = (d.dmr == 1 ? 'The hotspot is not in DMR mode now, so no DMR texts are sent.' :
    'Fill in your callsign and DMR ID in <a href="/system-hotspot" style="color:var(--link-color)">Hotspot Config</a> first, or no DMR texts are sent.');
  el('n-clock').style.display = d.clock ? 'none' : '';
  el('n-now').textContent = d.clock ? ' (now ' + nDays[d.day] + ' ' + d.time + ')' : '';
  el('n-count').textContent = d.items.length + ' of ' + d.max;
  var box = el('n-list'); box.innerHTML = '';
  if (!d.items.length) { var p = document.createElement('p'); p.textContent = 'Nothing yet.'; box.appendChild(p); }
  d.items.sort(function(a, b) { return a.in - b.in; }).forEach(function(e) {
    var r = document.createElement('div'); r.className = 'metric'; r.style.flexWrap = 'wrap'; r.style.gap = '6px 0';
    var l = document.createElement('div'); l.style.cssText = 'flex:1 1 190px;min-width:0;overflow-wrap:anywhere';
    var b = document.createElement('b'); b.textContent = e.name || e.where; l.appendChild(b);
    var h = document.createElement('div'); h.style.cssText = 'font-size:0.85em;opacity:0.75';
    h.textContent = [nDays[e.day] + ' ' + e.time, e.name ? e.where : '', nIn(e.in), e.before ? 'reminder ' + e.before + ' min before' : 'reminder at the start'].filter(Boolean).join(', ');
    l.appendChild(h); r.appendChild(l);
    var ways = document.createElement('div'); ways.style.cssText = 'display:flex;flex-wrap:wrap;gap:4px 14px;margin-right:12px';
    [[1, 'Screen'], [2, 'Telegram'], [4, 'Pager'], [8, 'DMR text']].forEach(function(k) {
      var c = document.createElement('label'); c.style.cssText = 'white-space:nowrap;cursor:pointer';
      var i = document.createElement('input'); i.type = 'checkbox'; i.checked = !!(e.w & k[0]); i.style.cssText = 'width:auto;margin-right:5px';
      i.onchange = function() { nPost('/api/nets-set', 'id=' + e.id + '&ways=' + (i.checked ? e.w | k[0] : e.w & ~k[0])); };
      c.appendChild(i); c.appendChild(document.createTextNode(k[1])); ways.appendChild(c);
    });
    r.appendChild(ways);
    var two = document.createElement('div'); two.style.whiteSpace = 'nowrap';
    var change = nButton('Change', 'Change this net', 'btn-primary', function() { nEdit(e); }); change.style.marginRight = '6px'; two.appendChild(change);
    two.appendChild(nButton('\u2715', 'Remove this net', 'btn-danger', function() { nPost('/api/nets-del', 'id=' + e.id, function() { if (nId == e.id) nEdit(null); }); }));
    r.appendChild(two); box.appendChild(r);
  });
}
function nLoad() { return fetch('/api/nets').then(function(r) { if (!r.ok) throw 0; return r.json(); }).then(nShow).catch(function() {}); }
function nPoll() { nLoad().then(function() { setTimeout(nPoll, 20000); }); }
nPoll();
</script>
)NETS";
  html += getFooter();
  html += "</body></html>";
  return html;
}
