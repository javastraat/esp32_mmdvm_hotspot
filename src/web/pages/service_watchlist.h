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
 * service_watchlist.h - Watch List page: callsigns, talkgroups and reflectors to get a message about
 * (system_watchlist.h). Filled by /api/watchlist. The star next to a call on the main page adds one too.
 */
#pragma once
#include <Arduino.h>
#include "src/web/include/html_out.h"
#include "src/web/include/styles.h"
#include "src/web/include/navigation.h"
#include "src/web/include/utils.h"

String getServiceWatchListPageHTML()
{
  HtmlOut html;
  html.reserve(30000);
  html = "<!DOCTYPE html><html lang='en'><head>";
  html += "<meta charset='UTF-8'>";
  html += "<meta name='viewport' content='width=device-width, initial-scale=1.0'>";
  html += "<title>Watch List</title>";
  html += getSharedStyles();
  html += "</head><body>";
  html += getNavigation("service-watchlist");
  html += R"WLST(<div class='container'>
<h1>Watch List</h1>
<p>Get a message when somebody you want to hear comes on the air, in every mode.</p>
<div id='w-tg' class='info' style='display:none;margin-bottom:15px;'></div>
<div id='w-pg' class='info' style='display:none;margin-bottom:15px;'></div>
<div id='w-dm' class='info' style='display:none;margin-bottom:15px;'></div>
<div class='card'>
<h3>Watching <span id='w-count' style='font-weight:normal;opacity:0.7;font-size:0.8em'></span></h3>
<div id='w-list'><p>Loading...</p></div>
<form class='metric' onsubmit='wAdd();return false;'>
<input id='w-text' type='text' maxlength='23' autocomplete='off' autocapitalize='characters' placeholder='Callsign, talkgroup or reflector' style='flex:1;min-width:0;margin-right:8px'>
<button class='btn btn-success' type='submit'>Add</button></form>
<p id='w-msg' style='font-size:0.9em;min-height:1.3em'></p>
</div>
<div class='info' style='margin-top:20px'>
<b>Callsign:</b> N0CALL is also N0CALL-7 and N0CALL/P. <b>Number:</b> a talkgroup (91), you get a message when anybody starts talking on it.
<b>Reflector:</b> its name as on the main page; REF001 is every module, REF001 C only that one.<br>
)WLST";
#if BOARD_HAS_TFT
  html += "<b>Screen:</b> a star on the call screen of the hotspot, at the callsign or at the talkgroup or reflector. <b>Telegram:</b> a message at once. ";
#else
  html += "<b>Screen:</b> a notice on the screen of the hotspot when the call has ended. <b>Telegram:</b> a message at once. ";
#endif
  html += R"WLST(<b>Pager:</b> a page to your own number after the call; POCSAG must be on.
<b>DMR text:</b> a text message on your own DMR radio, when the radio is quiet. The hotspot must be in DMR mode.<br>
At most one message per entry in 30 minutes, and never for your own calls. The hotspot can only see calls that it receives:
whoever is on the main page. The star next to a call on the main page puts that callsign on this list.
</div>
</div>
<script>
function wMsg(t, bad) { var m = document.getElementById('w-msg'); m.textContent = t; m.style.color = bad ? 'var(--bad-color)' : ''; }
function wPost(url, body, done) {
  fetch(url, {method: 'POST', headers: {'Content-Type': 'application/x-www-form-urlencoded'}, body: body})
    .then(function(r) { return r.text().then(function(t) { wMsg(t, !r.ok); if (r.ok && done) done(); wLoad(); }); })
    .catch(function() { wMsg('No answer from the hotspot.', true); wLoad(); });
}
function wAdd() {
  var i = document.getElementById('w-text');
  if (!i.value.trim()) { wMsg('Type a callsign, talkgroup or reflector', true); return; }
  wPost('/api/watchlist-add', 'text=' + encodeURIComponent(i.value), function() { i.value = ''; });
}
function wAgo(s) {
  return s < 60 ? 'just now' : s < 3600 ? Math.floor(s / 60) + ' min ago' : s < 86400 ? Math.floor(s / 3600) + ' h ago' : Math.floor(s / 86400) + ' d ago';
}
function wShow(d) {
  var tg = document.getElementById('w-tg');
  tg.style.display = d.telegram ? 'none' : '';
  tg.innerHTML = 'Telegram is off, so no Telegram messages are sent. Turn it on in <a href="/service-telegram" style="color:var(--link-color)">Telegram Config</a>.';
  var pg = document.getElementById('w-pg');          // only when somebody uses the pager
  pg.style.display = d.pager && d.items.some(function(e) { return e.w & 4; }) ? '' : 'none';
  pg.innerHTML = (d.pager == 1 ? 'POCSAG is off, so no pages are sent. Turn it on in ' : 'There is no pager number yet, so no pages are sent. Fill it in on ') +
    '<a href="/mode-pocsag" style="color:var(--link-color)">POCSAG Mode</a>.';
  var dm = document.getElementById('w-dm');
  dm.style.display = d.dmr && d.items.some(function(e) { return e.w & 8; }) ? '' : 'none';
  dm.innerHTML = (d.dmr == 1 ? 'The hotspot is not in DMR mode now, so no DMR texts are sent.' :
    'Fill in your callsign and DMR ID in <a href="/system-hotspot" style="color:var(--link-color)">Hotspot Config</a> first, or no DMR texts are sent.');
  document.getElementById('w-count').textContent = d.items.length + ' of ' + d.max;
  var box = document.getElementById('w-list'); box.innerHTML = '';
  if (!d.items.length) { var p = document.createElement('p'); p.textContent = 'Nothing yet.'; box.appendChild(p); }
  d.items.forEach(function(e) {
    var r = document.createElement('div'); r.className = 'metric'; r.style.flexWrap = 'wrap'; r.style.gap = '6px 0';
    var l = document.createElement('div'); l.style.cssText = 'flex:1 1 190px;min-width:0;overflow-wrap:anywhere';
    var b = document.createElement('b'); b.textContent = e.t; l.appendChild(b);
    var h = document.createElement('div'); h.style.cssText = 'font-size:0.85em;opacity:0.75';
    h.textContent = e.ago < 0 ? 'Not heard since the start' : 'Heard ' + wAgo(e.ago) + ': ' + e.who + (e.where && e.where != e.t ? ', ' + e.where : '');
    l.appendChild(h); r.appendChild(l);
    var ways = document.createElement('div'); ways.style.cssText = 'display:flex;flex-wrap:wrap;gap:4px 14px;margin-right:10px;max-width:calc(100% - 65px)';
    [[1, 'Screen'], [2, 'Telegram'], [4, 'Pager'], [8, 'DMR text']].forEach(function(k) {
      var c = document.createElement('label'); c.style.cssText = 'white-space:nowrap;cursor:pointer';
      var i = document.createElement('input'); i.type = 'checkbox'; i.checked = !!(e.w & k[0]); i.style.cssText = 'width:auto;margin-right:5px';
      i.onchange = function() { wPost('/api/watchlist-set', 'text=' + encodeURIComponent(e.t) + '&ways=' + (i.checked ? e.w | k[0] : e.w & ~k[0])); };
      c.appendChild(i); c.appendChild(document.createTextNode(k[1])); ways.appendChild(c);
    });
    r.appendChild(ways);
    var x = document.createElement('button'); x.type = 'button'; x.className = 'btn btn-danger'; x.textContent = '\u2715'; x.title = 'Remove ' + e.t;
    x.onclick = function() { wPost('/api/watchlist-del', 'text=' + encodeURIComponent(e.t)); };
    r.appendChild(x); box.appendChild(r);
  });
}
function wLoad() {
  return fetch('/api/watchlist').then(function(r) { if (!r.ok) throw 0; return r.json(); }).then(wShow).catch(function() {});
}
function wPoll() { wLoad().then(function() { setTimeout(wPoll, 10000); }); }
wPoll();
</script>
)WLST";
  html += getFooter();
  html += "</body></html>";
  return html;
}
