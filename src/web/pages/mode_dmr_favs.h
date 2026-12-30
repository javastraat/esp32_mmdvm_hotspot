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
 * mode_dmr_favs.h - "Favourite Talkgroups" card of the DMR page
 *
 * Favourites of the current DMR network (system_dmrfavs.h): link one with a short key-up, add, rename,
 * remove. Filled by /api/dmr-favs, so it follows a network change without loading the page again.
 *
 * After the favourite talkgroups of fernandofatech's (Fernando Francisco Azevedo, PU2TQF) Community
 * Edition fork (github.com/fernandofatech/esp32-mmdvm-hotspot-ce), all credit to him.
 */
#pragma once
#include "../include/html_out.h"
#include <Arduino.h>

String getDmrFavsCardHTML()
{
  HtmlOut html;
  html.reserve(5000);
  html += R"DFAV(<div class='card' id='fav-card'>
<h3>Favourite Talkgroups</h3>
<p style='font-size:0.9em'>Link sends a short call to the talkgroup from your hotspot (TS2), as if you keyed up on it:
a dynamic link. Your radio still needs the talkgroup, or a receive group with it, to hear it. <span id='fav-net' style='opacity:0.8'></span></p>
<div id='fav-list'></div>
<div class='metric' id='fav-add'><input id='fav-tg' type='text' inputmode='numeric' maxlength='8' placeholder='TG number' style='width:28%'>
<input id='fav-name' type='text' maxlength='27' placeholder='Name (optional)' style='width:40%'>
<button class='btn btn-success' type='button' onclick='favAdd()'>Add</button></div>
<p id='fav-msg' style='font-size:0.9em'></p>
</div>
<script>
var favNet = '', favSet = {};
function favMsg(t, bad) { var m = document.getElementById('fav-msg'); m.textContent = t; m.style.color = bad ? 'var(--bad-color)' : ''; }
function favPost(url, body, done) {
  fetch(url, {method: 'POST', headers: {'Content-Type': 'application/x-www-form-urlencoded'}, body: body})
    .then(function(r) { return r.text().then(function(t) { favMsg(t, !r.ok); if (r.ok && done) done(); favLoad(); }); })
    .catch(function() { favMsg('No answer from the hotspot.', true); });
}
function favButton(text, cls, title, fn) {
  var b = document.createElement('button');
  b.type = 'button'; b.className = 'btn ' + cls; b.textContent = text; b.title = title; b.style.margin = '2px'; b.onclick = fn;
  return b;
}
function favShow(d) {
  favNet = d.net; favSet = {};
  document.getElementById('fav-add').style.display = d.net ? '' : 'none';
  document.getElementById('fav-net').textContent = d.net ? 'Network: ' + d.net + '. ' + d.total + ' of ' + d.max + ' used (all networks).' : '';
  var box = document.getElementById('fav-list'); box.innerHTML = '';
  if (!d.net || !d.items.length) {
    var p = document.createElement('p');
    p.textContent = d.net ? 'No favourites yet.' : 'Not available with an XLX reflector or over UniversalMesh.';
    box.appendChild(p);
  }
  d.items.forEach(function(t) {
    favSet[t.tg] = true;
    var r = document.createElement('div'); r.className = 'metric';
    var s = document.createElement('span'); s.className = 'metric-label';
    s.textContent = 'TG ' + t.tg + (t.n ? '  ' + t.n : '') + (t.tg == d.linked ? '  (linked)' : '');
    if (t.tg == d.linked) s.style.color = 'var(--ok-color)';
    r.appendChild(s);
    var w = document.createElement('span'); w.style.whiteSpace = 'nowrap';
    w.appendChild(favButton('Link', 'btn-primary', 'Link TG ' + t.tg, function() {
      favPost('/api/dmr-link', 'tg=' + t.tg, function() { setTimeout(favLoad, 1500); }); }));
    w.appendChild(favButton('✕', 'btn-danger', 'Remove TG ' + t.tg, function() { favSetTg(t.tg, '', false); }));
    r.appendChild(w); box.appendChild(r);
  });
  document.querySelectorAll('.fav-star').forEach(favStarDraw);
}
function favLoad() { fetch('/api/dmr-favs').then(function(r) { return r.json(); }).then(favShow).catch(function() {}); }
function favSetTg(tg, name, on, done) {
  favPost(on ? '/api/dmr-fav-add' : '/api/dmr-fav-del', 'tg=' + tg + '&name=' + encodeURIComponent(name), done);
}
function favAdd() {
  var tg = document.getElementById('fav-tg'), n = document.getElementById('fav-name');
  if (!/^\d{1,8}$/.test(tg.value.trim())) { favMsg('Type a talkgroup number', true); return; }
  favSetTg(tg.value.trim(), n.value, true, function() { tg.value = ''; n.value = ''; });
}
function favStarDraw(b) {   // the star in the BrandMeister talkgroup list
  var tg = +b.dataset.tg, on = !!favSet[tg];
  var can = tg != 9 && tg != 9990 && !(tg >= 4000 && tg <= 4026);   // as dmrFavValidTg()
  b.style.display = favNet == 'BrandMeister' && can ? '' : 'none';
  b.style.color = on ? 'var(--star-color)' : '';
  b.textContent = on ? '★' : '☆';
  b.title = on ? 'Remove from favourites' : 'Add to favourites';
}
function favStar(b) { favSetTg(b.dataset.tg, '', !favSet[b.dataset.tg]); }
favLoad();
</script>
)DFAV";
  return html;
}
