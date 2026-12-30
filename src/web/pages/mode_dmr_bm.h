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
 * mode_dmr_bm.h - "BrandMeister Manager" / "TGIF Manager" card of the DMR page
 *
 * Requested by users (Pi-Star / WPSD have a BM Manager): static talkgroups of this hotspot on the
 * network, add / remove them, drop the dynamic ones (BrandMeister), and the API key. Only shown when
 * the DMR master is BrandMeister or TGIF. Talks to /api/bm/* (web_handlers_bmapi.cpp); the key is
 * never sent back to the browser, the page only knows whether one is saved.
 *
 * Ported from fernandofatech's (Fernando Francisco Azevedo, PU2TQF) Community Edition fork
 * (github.com/fernandofatech/esp32-mmdvm-hotspot-ce), all credit to him.
 */
#pragma once
#include "../include/html_out.h"
#include <Arduino.h>
#include "src/system/system_bmapi.h"

String getBmManagerCardHTML()
{
  uint8_t net = bmApiNet();
  if (net == BMNET_OTHER) return String();
  bool bm = net == BMNET_BM;
  HtmlOut html;
  html.reserve(9000);
  html += "<div class='card' id='bm-card'>";
  html += bm ? "<h3>BrandMeister Manager</h3>" : "<h3>TGIF Manager</h3>";
  html += "<p style='font-size:0.9em'>";
  html += bm ? "Static talkgroups of this hotspot on BrandMeister. They stay linked until you remove them, also after a reboot."
             : "Static talkgroups of this hotspot on TGIF. They stay linked until you remove them, also after a reboot.";
  html += " <span style='opacity:0.8'>ID " + String(bmApiDeviceId()) + "</span></p>";
  html += R"BMCARD(
<p id='bm-dev' style='font-size:0.85em;opacity:0.85'></p>
<div id='bm-statics'></div>
<div class='metric'><input id='bm-tg' type='text' inputmode='numeric' maxlength='8' placeholder='TG number' style='width:34%'>
<select id='bm-slot' style='width:30%'></select>
<button class='btn btn-success' type='button' onclick='bmAdd()'>Add static</button></div>
<div id='bm-dyn-box' style='display:none'>
<h4 style='margin:12px 0 4px'>Dynamic talkgroups</h4>
<div id='bm-dyn'></div>
<button class='btn btn-danger' type='button' onclick='bmDrop()' style='margin-top:6px'>Drop dynamic talkgroups</button></div>
<div class='action-buttons-vertical' style='margin-top:10px'>
<button class='btn btn-primary' type='button' onclick='bmCall("refresh","")'>Refresh</button></div>
<p id='bm-msg' style='font-size:0.9em'></p>
<details id='bm-keybox'><summary>API key</summary>
<div class='metric'>)BMCARD";
  html += bmApiKeySet(net) ? "<input id='bm-key' type='password' autocomplete='off' style='width:60%' placeholder='(saved, leave empty to keep)'>"
                           : "<input id='bm-key' type='password' autocomplete='off' style='width:60%' placeholder='paste the API key'>";
  html += R"BMCARD(
<button class='btn btn-success' type='button' onclick='bmSaveKey(false)'>Save key</button>
<button class='btn btn-danger' type='button' onclick='bmSaveKey(true)'>Remove key</button></div>
)BMCARD";
  html += bm ? "<p style='font-size:0.85em;opacity:0.8'>Create the key in BrandMeister SelfCare: Profile settings, API keys, Add. "
               "BrandMeister shows the long key only once: copy all of it and paste it here. "
               "Reading the list needs no key; adding, removing and dropping do.</p>"
             : "<p style='font-size:0.85em;opacity:0.8'>Create the token in TGIF Self Care, Static Talkgroups &amp; API Tokens, "
               "for the exact ID above (with the ESSID). TGIF shows it only once and it works only for that ID. "
               "It is not the hotspot password.</p>";
  html += "</details></div>\n";
  // Simplex hotspot (RX = TX): BrandMeister treats it as a DMO device and keeps its statics on slot 0 (only
  // those show in SelfCare and route to it; TS2 statics are stored but do nothing). Tested on a simplex
  // hotspot: TS0 links at once. So on a simplex hotspot TS0 comes first.
  extern uint32_t dmrRxFreq, dmrTxFreq;
  html += "<script>var BM_NET='" + String(bm ? "bm" : "tgif") + "', BM_SIMPLEX=" + String(dmrRxFreq == dmrTxFreq ? "true" : "false") + ";</script>\n";
  html += R"BMJS(<script>
var bmBusy = false, bmTgif = null;
function bmEl(tag, text, cls) { var e = document.createElement(tag); if (text) e.textContent = text; if (cls) e.className = cls; return e; }
function bmErrText(c) {
  if (c == 'no_key') return 'No API key saved: add it under API key below.';
  if (c == 'auth') return 'API key rejected (401): check it, or create a new one.';
  if (c == 'forbidden') return 'This key may not change this hotspot (403): check the ID and ESSID, or the key.';
  if (c == 'not_found') return 'The network does not know this hotspot ID yet: is it connected?';
  if (c == 'offline') return 'The hotspot is offline on TGIF, or Static Talkgroups are disabled there (409).';
  if (c == 'rejected') return 'Not accepted: check the talkgroup, the timeslot and the limit.';
  if (c == 'rate') return 'Too many requests: try again in a few minutes.';
  if (c == 'no_network') return 'No internet connection.';
  if (c == 'connect') return 'Could not reach the API (internet or DNS).';
  if (c == 'clock') return 'The clock is not set yet: try again in a minute.';
  if (c == 'not_supported') return 'Not available on this network.';
  return 'The API answered with an error.';
}
function bmSlotName(s) { return s == 0 ? 'TS0' : 'TS' + s; }
function bmSlotHint(t) {   // a TS1 / TS2 static on a simplex hotspot does nothing on BrandMeister
  return BM_NET == 'bm' && BM_SIMPLEX && t.slot != 0 ? '  (not used by a simplex hotspot: add it on TS0)' : '';
}
function bmRow(t, removable) {
  var r = bmEl('div', '', 'metric');
  r.appendChild(bmEl('span', 'TG ' + t.tg + '  ' + bmSlotName(t.slot) + (t.name ? '  ' + t.name : '') + (removable ? bmSlotHint(t) : ''), 'metric-label'));
  if (removable) {
    var b = bmEl('button', '✕', 'btn btn-danger'); b.type = 'button'; b.style.margin = '2px';
    b.title = 'Remove';
    b.onclick = function() { showConfirm('Remove this static talkgroup?', function() { bmCall('del', 'tg=' + t.tg + '&slot=' + t.slot); }); };
    r.appendChild(b);
  }
  return r;
}
function bmSlots(d) {
  var sel = document.getElementById('bm-slot'), keep = sel.value, opts = [];
  if (BM_NET == 'bm') opts = BM_SIMPLEX ? [['0', 'TS0 (simplex hotspot)'], ['2', 'TS2'], ['1', 'TS1']]
                                         : [['2', 'TS2'], ['1', 'TS1'], ['0', 'TS0 (simplex)']];
  else { if (!d.tgif || d.tgif.ts2) opts.push(['2', 'TS2']); if (d.tgif && d.tgif.ts1) opts.push(['1', 'TS1']); }
  sel.innerHTML = '';
  opts.forEach(function(o) { var e = bmEl('option', o[1]); e.value = o[0]; sel.appendChild(e); });
  if (keep && opts.some(function(o) { return o[0] == keep; })) sel.value = keep;
}
function bmShow(d) {
  var msg = document.getElementById('bm-msg');
  msg.style.color = '';
  if (d.err) { msg.textContent = bmErrText(d.err); msg.style.color = 'var(--bad-color)';
    if (d.detail) msg.appendChild(bmEl('span', ' (' + d.detail + ')')); }
  else if (!d.fetched && !d.key && BM_NET == 'tgif') msg.textContent = 'No API key saved: add it under API key below.';
  else msg.textContent = '';
  var dev = document.getElementById('bm-dev'); dev.textContent = '';
  if (d.device) dev.textContent = (d.device.call || '') + '  master ' + d.device.master + '  ' + (d.device.seen || '');
  if (d.tgif) dev.textContent = (d.tgif.enabled ? '' : 'Static TG disabled on TGIF. ') + 'Limit: ' + d.tgif.limit + ' per timeslot';
  var box = document.getElementById('bm-statics'); box.innerHTML = '';
  if (d.fetched && !d.statics.length) box.appendChild(bmEl('p', 'No static talkgroups.'));
  d.statics.forEach(function(t) { box.appendChild(bmRow(t, true)); });
  var dynBox = document.getElementById('bm-dyn-box');
  dynBox.style.display = BM_NET == 'bm' ? '' : 'none';
  var dyn = document.getElementById('bm-dyn'); dyn.innerHTML = '';
  if (d.dynamics) {
    if (!d.dynamics.length) dyn.appendChild(bmEl('p', 'No dynamic talkgroups.'));
    d.dynamics.forEach(function(t) { dyn.appendChild(bmRow(t, false)); });
  }
  bmSlots(d);
  if (!d.key) document.getElementById('bm-keybox').open = true;
}
function bmCall(what, body) {
  if (bmBusy) return;
  bmBusy = true;
  var msg = document.getElementById('bm-msg'); msg.style.color = ''; msg.textContent = 'Asking the network...';
  fetch('/api/bm/' + what, {method: 'POST', headers: {'Content-Type': 'application/x-www-form-urlencoded'}, body: body})
    .then(function(r) { if (!r.ok) throw r; return r.json(); })
    .then(function(d) { bmBusy = false; bmShow(d); })
    .catch(function() { bmBusy = false; msg.textContent = 'No answer from the hotspot.'; });
}
function bmAdd() {
  var tg = parseInt(document.getElementById('bm-tg').value, 10);
  if (!tg) { showAlert('Type a talkgroup number'); return; }
  bmCall('add', 'tg=' + tg + '&slot=' + document.getElementById('bm-slot').value);
}
function bmDrop() { showConfirm('Drop all dynamic talkgroups of this hotspot?', function() { bmCall('drop', ''); }); }
function bmSaveKey(clear) {
  var k = document.getElementById('bm-key');
  if (!clear && !k.value.trim()) { showAlert('Paste the API key first'); return; }
  var go = function() {
    fetch('/api/bm/key', {method: 'POST', headers: {'Content-Type': 'application/x-www-form-urlencoded'},
      body: 'net=' + BM_NET + '&key=' + (clear ? '' : encodeURIComponent(k.value.trim())) + (clear ? '&clear=1' : '')})
      .then(function(r) { return r.text(); })
      .then(function(t) { k.value = ''; showAlert(t); bmCall('refresh', ''); });
  };
  if (clear) showConfirm('Remove the saved API key?', go); else go();
}
fetch('/api/bm/state').then(function(r) { return r.json(); }).then(function(d) {
  bmShow(d);
  if (!d.fetched && (d.key || BM_NET == 'bm')) bmCall('refresh', '');   // once when the page opens
});
</script>
)BMJS";
  return html;
}
