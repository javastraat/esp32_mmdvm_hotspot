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
 * service_espnow.h - ESP-NOW / UniversalMesh Configuration Page
 *
 * Cards:
 *   1. UniversalMesh       — on / off (this hotspot joins the mesh as a node; the coordinator is a separate device),
 *                            debug log. Shown on and locked while DMR or POCSAG takes its traffic from the mesh.
 *                            (The setting is still called "sender": espnowSenderEnabled, NVS espnow_sender.)
 *   2. Mesh Status         — live coordinator dot, plus where the DMR comes from on a receiver (polls /api/espnow-peer-status),
 *                            and which coordinator: automatic or one of those heard (/api/mesh/coordinators)
 *   3. Forward to the mesh — what this hotspot forwards: DMR or POCSAG (one at a time); the other voice modes are
 *                            listed greyed out until the mesh carries them. DMR hops.
 *   4. Home channel        — name, salt and key of the encrypted channel (/api/mesh/home; the key never comes back to the page)
 *   5. Pop-ups on the screen — Ch 1 / Home messages as a short notice on the hotspot's screen (/api/mesh/ch1-notice)
 *   6. Mesh Messages       — inbox, send (Ch 1, Home, 112)
 *
 * No MAC address inputs — UniversalMesh auto-discovers peers via PING/PONG; a chosen coordinator comes from the list.
 * Receiver mode is automatic: selecting ESP-NOW as the DMR server source
 * (in DMR settings) makes this device act as a node — no separate flag needed.
 */

#ifndef WEB_SERVICE_ESPNOW_H
#define WEB_SERVICE_ESPNOW_H

#include <Arduino.h>
#include "src/web/include/html_out.h"
#include "src/web/include/styles.h"
#include "src/web/include/navigation.h"
#include "src/web/include/utils.h"
#include "src/services/system_espnow.h"   // MESH_INBOX_SIZE

extern bool   espnowSenderEnabled;
extern bool   espnowDebug;
extern bool   espnowDmrEnabled;
extern bool   espnowPocsagEnabled;
extern uint8_t espnowDmrHops;
extern bool   dmrServerEspNow;
extern bool   pocsagServerEspNow;

String getServiceEspnowPageHTML()
{
  HtmlOut html;
  html.reserve(33000);
  html = "<!DOCTYPE html><html lang='en'><head>";
  html += "<meta charset='UTF-8'>";
  html += "<meta name='viewport' content='width=device-width, initial-scale=1.0'>";
  html += "<title>UniversalMesh</title>";
  html += getSharedStyles();
  html += "</head><body>";
  html += getNavigation("service-espnow");

  html += "<div class='container'>";
  html += "<h1>UniversalMesh</h1>";
  html += "<p>Share DMR and POCSAG with other hotspots in your Wijk through the UniversalMesh network, over ESP-NOW "
          "(2.4 GHz). They stay inside the Wijk: the LoRa link between Wijks is far too slow for DMR. The hotspot is a "
          "mesh node and finds the coordinator (a separate device) by itself. More than one in range? Choose one under Mesh Status.</p>";
  html += "<div class='admin-grid'>";

  // ── Card 1: UniversalMesh on / off ────────────────────────────────────────
  // Needed (locked on) while DMR or POCSAG takes its traffic from the mesh: the mesh starts for that anyway.
  bool meshNeeded = dmrServerEspNow || pocsagServerEspNow;
  String neededBy = dmrServerEspNow && pocsagServerEspNow ? "DMR and POCSAG take" : dmrServerEspNow ? "DMR takes" : "POCSAG takes";
  html += "<div class='card'>";
  html += "<h3>UniversalMesh</h3>";
  html += "<p style='font-size:0.85em;color:var(--text-muted);margin-bottom:10px;'>On: this hotspot joins the mesh as a node and finds the "
          "coordinator (a separate device) by itself. Then choose in <em>Forward to the mesh</em> what it forwards. WiFi must be up. "
          "Turning it on or off needs a reboot.</p>";
  html += "<div class='metric'>";
  html += "<span class='metric-label'>UniversalMesh:</span>";
  html += "<label class='switch'" + String(meshNeeded ? " style='opacity:0.6;pointer-events:none'" : "") + "><input type='checkbox' id='en-sender'" +
          String(espnowSenderEnabled || meshNeeded ? " checked" : "") + String(meshNeeded ? " disabled" : "") +
          " onchange='syncSender()'><span class='slider'></span></label>";
  html += "</div>";
  if (meshNeeded)
    html += "<p style='font-size:0.82em;color:var(--text-muted);margin-top:4px;'>On because " + neededBy + " its traffic from the mesh "
            "(set on the DMR / DAPNET page).</p>";
  html += "<div class='metric'>";
  html += "<span class='metric-label'>Debug Logging:</span>";
  html += "<label class='switch'><input type='checkbox' id='en-debug'" + String(espnowDebug ? " checked" : "") + "><span class='slider'></span></label>";
  html += "</div>";
  html += "<p style='font-size:0.82em;color:var(--text-muted);margin-top:4px;'>Logs announce messages addressed to this hotspot. Disable unless debugging.</p>";
  html += "<div class='action-buttons-vertical' style='margin-top:15px;'>";
  html += "<button class='btn btn-success' onclick='saveSender()'>Save</button>";
  html += "<button class='btn btn-danger' onclick='resetSender()'>Reset to Default</button>";
  html += "</div>";
  html += "</div>";

  // ── Card 2: Mesh Status ───────────────────────────────────────────────────
  html += "<div class='card'>";
  html += "<h3>Mesh Status</h3>";
  html += "<p style='font-size:0.85em;color:var(--text-muted);margin-bottom:10px;'>The mesh coordinator (a separate device): green = found, orange = searching or no answer, grey = UniversalMesh off. "
          "Then the Wijk this hotspot is registered in, under its callsign (the coordinator keeps the list of nodes)."
          + String(dmrServerEspNow ? " Then where this hotspot's DMR comes from (green = now)." : "") + "</p>";
  for (int i = 0; i < 4; i++) {
    html += "<div class='metric' id='mesh-row-" + String(i) + "'" + String(i > 0 ? " style='display:none'" : "") + ">";
    html += "<span id='dot-" + String(i) + "' title='Loading...' style='display:inline-block;width:10px;height:10px;border-radius:50%;background:#ccc;margin-right:8px;vertical-align:middle;cursor:default;'></span>";
    html += "<span id='mac-label-" + String(i) + "' style='font-family:monospace;font-size:0.88em;color:var(--text-color);'>&mdash;</span>";
    html += "</div>";
  }
  html += "<p style='font-size:0.8em;color:var(--text-muted);margin-top:8px;'>Refreshes every 5 s.</p>";
  html += "<div style='margin-top:14px;'><label class='metric-label' for='coord-sel'>Use coordinator:</label>";
  html += "<select id='coord-sel' onchange='chooseCoord(this)' style='width:100%;margin-top:6px;' disabled><option>Loading...</option></select></div>";
  html += "<p id='coord-status' style='font-size:0.85em;margin:6px 0 0;'></p>";
  html += "<p style='font-size:0.82em;color:var(--text-muted);margin-top:4px;'><em>Automatic</em>: the first one that answers, and another one "
          "when it is silent for about 3 minutes. Choose one and the hotspot uses only that one, and waits when it does not answer. "
          "The list shows the coordinators on the Wi-Fi channel of this hotspot. Applies at once, no reboot.</p>";
  html += "</div>";

  // ── Card 3: Forward to the mesh ───────────────────────────────────────────
  html += "<div class='card'>";
  html += "<h3>Forward to the mesh</h3>";
  html += "<p style='font-size:0.85em;color:var(--text-muted);margin-bottom:10px;'>What this hotspot forwards into the mesh, one kind at a time. "
          "Needs UniversalMesh on. Applies at once.</p>";
  if (dmrServerEspNow)
    html += "<p style='font-size:0.82em;color:var(--text-muted);margin-bottom:10px;'>This hotspot receives its DMR from the mesh, "
            "so it forwards no DMR back into it: <em>DMR</em> here only matters when it uses BrandMeister again.</p>";
  html += "<div class='metric'>";
  html += "<span class='metric-label'>DMR:</span>";
  html += "<label class='switch'><input type='checkbox' id='en-dmr'" + String(espnowDmrEnabled ? " checked" : "") + " onchange='syncModes()'><span class='slider'></span></label>";
  html += "</div>";
  html += "<div class='metric'>";
  html += "<span class='metric-label'>POCSAG:</span>";
  html += "<label class='switch'><input type='checkbox' id='en-pocsag'" + String(espnowPocsagEnabled ? " checked" : "") + " onchange='syncModes()'><span class='slider'></span></label>";
  html += "</div>";
  html += "<p style='font-size:0.82em;color:var(--text-muted);margin-top:4px;'>Note: POCSAG messages over 58 chars are truncated by the 64-byte mesh payload limit.</p>";
  // The other voice modes: shown, but the mesh has no format for them yet
  static const char *const NOT_YET[] = {"D-Star", "YSF", "M17", "P25", "NXDN"};
  for (const char *m : NOT_YET) {
    html += "<div class='metric' title='The mesh cannot carry this mode yet'>";
    html += "<span class='metric-label' style='opacity:0.5'>" + String(m) + ": <span style='font-size:0.85em'>(not yet)</span></span>";
    html += "<label class='switch' style='opacity:0.35;pointer-events:none'><input type='checkbox' disabled><span class='slider' style='background-color:#888'></span></label>";
    html += "</div>";
  }
  html += "<div class='metric'>";
  html += "<span class='metric-label'>Mesh hops for DMR:</span>";
  html += "<select id='dmr-hops'>";
  for (int h = 0; h <= 4; h++) {
    html += "<option value='" + String(h) + "'" + String(espnowDmrHops == h ? " selected" : "") + ">" + String(h) + "</option>";
  }
  html += "</select>";
  html += "</div>";
  html += "<p style='font-size:0.82em;color:var(--text-muted);margin-top:4px;'>0 = every hotspot and gateway in range hears the DMR frame, none of them repeats it (no double traffic). "
          "Raise it only when a hotspot is out of direct range of the sender. Applies to DMR at once, no reboot.</p>";
  html += "<div class='action-buttons-vertical' style='margin-top:15px;'>";
  html += "<button class='btn btn-success' onclick='saveModes()'>Save</button>";
  html += "<button class='btn btn-danger' onclick='resetModes()'>Reset to Default</button>";
  html += "</div>";
  html += "</div>";

  // ── Card 4: Home channel (encrypted) ──────────────────────────────────────
  bool homeSet = meshHomeName.length();
  html += "<div class='card'>";
  html += "<h3>Home channel</h3>";
  html += "<p style='font-size:0.85em;color:var(--text-muted);margin-bottom:10px;'>An encrypted channel of your own, inside your Wijk. "
          "Fill in the same name, salt and key as on your coordinator, also the capitals and spaces. The messages are in "
          "<em>Mesh Messages</em> below. Readings of sensors on this channel are not shown there.</p>";
  html += "<div class='metric'><span id='home-dot' style='display:inline-block;width:10px;height:10px;border-radius:50%;background:#ccc;margin-right:8px;'></span>"
          "<span id='home-state' style='font-size:0.88em;'>Loading...</span></div>";
  html += "<div class='metric'><label class='metric-label' for='home-name'>Name:</label>"
          "<input type='text' id='home-name' maxlength='23' autocomplete='off' style='width:180px;' value='" + htmlEscape(meshHomeName) + "'></div>";
  html += "<div class='metric'><label class='metric-label' for='home-salt'>Salt:</label>"
          "<input type='text' id='home-salt' maxlength='31' autocomplete='off' placeholder='may be empty' style='width:180px;' value='" + htmlEscape(meshHomeSalt) + "'></div>";
  html += "<div class='metric'><label class='metric-label' for='home-key'>Key:</label>"
          // a text field shown as dots: with type=password the browser's password manager wants to save the key as the web login
          "<input type='text' id='home-key' maxlength='32' autocomplete='off' autocapitalize='off' spellcheck='false' "
          "data-bwignore data-1p-ignore data-lpignore='true' placeholder='" +
          String(homeSet ? "saved, empty = keep it" : "16 to 32 characters") + "' style='width:180px;-webkit-text-security:disc;'></div>";
  html += "<p id='home-status' style='font-size:0.85em;margin:6px 0 0;'></p>";
  html += "<div class='action-buttons-vertical' style='margin-top:15px;'>";
  html += "<button class='btn btn-success' onclick='saveHome()'>Save</button>";
  html += "<button class='btn btn-danger' onclick='removeHome()'>Remove</button>";
  html += "</div>";
  html += "<p style='font-size:0.82em;color:var(--text-muted);margin-top:8px;'>Applies at once, no reboot.</p>";
  html += "</div>";

  // ── Card 5: Pop-ups on the hotspot's screen ───────────────────────────────
  html += "<div class='card'>";
  html += "<h3>Pop-ups on the screen</h3>";
  html += "<p style='font-size:0.85em;color:var(--text-muted);margin-bottom:10px;'>Show a new message on the screen of the hotspot for a few seconds, "
          "when no call is on. Off: it still comes into <em>Mesh Messages</em>.</p>";
  html += "<div class='metric'><span class='metric-label'>Ch 1 messages:</span>"
          "<label class='switch'><input type='checkbox' id='mesh-ch1-ntf'" + String(meshCh1Notice ? " checked" : "") +
          " onchange=\"meshNtf(this,'1')\"><span class='slider'></span></label></div>";
  html += "<div class='metric' id='home-ntf-row'" + String(homeSet ? "" : " style='display:none'") + "><span class='metric-label'>Home messages:</span>"
          "<label class='switch'><input type='checkbox' id='mesh-home-ntf'" + String(meshHomeNotice ? " checked" : "") +
          " onchange=\"meshNtf(this,'home')\"><span class='slider'></span></label></div>";
  html += "<p id='ntf-status' style='font-size:0.85em;margin:6px 0 0;'></p>";
  html += "<p style='font-size:0.82em;color:var(--text-muted);margin-top:8px;'>A 112 always shows (red, until a push). Applies at once, no reboot.</p>";
  html += "</div>";

  // ── Card: Mesh messages (Channel 1 chat, Home and 112) ────────────────────
  html += "<div class='card' style='grid-column:1/-1;'>";
  html += "<h3>Mesh Messages <span id='inbox-unread' style='font-size:0.7em;'></span></h3>";
  html += "<p style='font-size:0.85em;color:var(--text-muted);margin-bottom:10px;'>Channel 1 chat, Home channel and 112 emergency messages "
          "that reach this hotspot, and the ones it sent, newest first. The last " + String(MESH_INBOX_SIZE) + " are kept, also across a reboot. "
          "A 112 also shows on the hotspot's screen (and goes to Telegram / MQTT when that is on there).</p>";
  // Send: Ch 1 to the own Wijk or all Wijks; 112 (always all Wijks) behind a confirmation
  html += "<div style='display:flex;flex-wrap:wrap;gap:8px;align-items:center;margin-bottom:12px;'>";
  html += "<input type='text' id='mesh-text' maxlength='" + String(MESH_SEND_MAX) + "' placeholder='Message' style='flex:1;min-width:200px;' "
          "onkeydown=\"if(event.key==='Enter')meshSend('1')\">";
  html += "<select id='mesh-to'><option value='own'>Own Wijk</option><option value='all'>All Wijks</option></select>";
  html += "<button class='btn btn-success' onclick=\"meshSend('1')\">Send Ch 1</button>";
  html += "<button class='btn btn-primary' id='send-home' style='display:none' title='Encrypted, to your own Wijk only' onclick=\"meshSend('home')\">Send Home</button>";
  html += "<button class='btn btn-danger' onclick=\"meshSend('112')\">Send 112</button>";
  html += "</div>";
  html += "<p id='mesh-send-status' style='font-size:0.85em;margin:-4px 0 10px;'></p>";
  html += "<div id='inbox-list' style='max-height:420px;overflow-y:auto;'>Loading...</div>";
  html += "<div class='action-buttons-vertical' style='margin-top:12px;'>";
  html += "<button class='btn btn-danger' onclick='clearInbox()'>Clear messages</button>";
  html += "</div>";
  html += "</div>";

  html += "</div>"; // close admin-grid

  html += "<div class='info' style='margin-top:20px'>";
  html += "<strong>Note:</strong> turning UniversalMesh on or off takes effect at the next boot; the forward settings apply at once. ";
  html += "To use this device as a receiver, choose <em>UniversalMesh</em> as the DMR source on the DMR page (and/or as the source on the DAPNET page) — ";
  html += "it will automatically find the coordinator via mesh PING.";
  html += "</div>";

  // ── JavaScript ────────────────────────────────────────────────────────────
  html += "<script>";

  html += "window.showModal=function(fn){";
  html += "var o=document.createElement('div');o.className='modal-overlay';";
  html += "var b=document.createElement('div');b.className='modal-box';";
  html += "fn(b,function(){document.body.removeChild(o);});";
  html += "o.appendChild(b);";
  html += "o.addEventListener('click',function(e){if(e.target===o)document.body.removeChild(o);});";
  html += "document.body.appendChild(o);return o;};";

  html += "window.showAlert=function(msg){";
  html += "showModal(function(b,close){";
  html += "b.innerHTML='<h4>'+msg+'</h4>';";
  html += "var d=document.createElement('div');d.className='modal-buttons';";
  html += "var ok=document.createElement('button');ok.textContent='OK';ok.className='btn btn-primary';ok.onclick=close;";
  html += "d.appendChild(ok);b.appendChild(d);});};";

  html += "window.showConfirm=function(msg,onYes){";
  html += "showModal(function(b,close){";
  html += "b.innerHTML='<h4>'+msg+'</h4>';";
  html += "var d=document.createElement('div');d.className='modal-buttons';";
  html += "var y=document.createElement('button');y.textContent='Yes';y.className='btn btn-success';";
  html += "y.onclick=function(){close();onYes();};";
  html += "var n=document.createElement('button');n.textContent='Cancel';n.className='btn btn-danger';n.onclick=close;";
  html += "d.appendChild(y);d.appendChild(n);b.appendChild(d);});};";

  // Sender
  html += "function saveSender(){";
  html += "var en=document.getElementById('en-sender').checked?'1':'0';";
  html += "var dbg=document.getElementById('en-debug').checked?'1':'0';";
  html += "showConfirm('Save UniversalMesh settings?',function(){";
  html += "fetch('/api/save-espnow-sender',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},";
  html += "body:'sender='+en+'&debug='+dbg})";
  html += ".then(r=>r.text()).then(msg=>{showAlert(msg);});});";
  html += "}";

  html += "function resetSender(){";
  html += "showConfirm('Reset UniversalMesh settings to default?',function(){";
  html += "fetch('/api/reset-espnow-sender',{method:'POST'}).then(r=>r.text()).then(msg=>{showAlert(msg);location.reload();});});";
  html += "}";

  html += "function syncSender(){";
  html += "  var on=document.getElementById('en-sender').checked;";
  html += "  var lock=on?'':'0.4';var pe=on?'':'none';";
  html += "  var dmr=document.getElementById('en-dmr');var poc=document.getElementById('en-pocsag');var hops=document.getElementById('dmr-hops');";
  html += "  dmr.disabled=!on;dmr.closest('label').style.opacity=lock;dmr.closest('label').style.pointerEvents=pe;";
  html += "  poc.disabled=!on;poc.closest('label').style.opacity=lock;poc.closest('label').style.pointerEvents=pe;";
  html += "  hops.disabled=!on;hops.style.opacity=lock;";
  html += "  if(on)syncModes();";
  html += "}";
  html += "syncSender();";

  // Modes
  html += "function saveModes(){";
  html += "var dmr=document.getElementById('en-dmr').checked?'1':'0';";
  html += "var pocsag=document.getElementById('en-pocsag').checked?'1':'0';";
  html += "var hops=document.getElementById('dmr-hops').value;";
  html += "showConfirm('Save forward settings?',function(){";
  html += "fetch('/api/save-espnow-modes',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},";
  html += "body:'dmr='+dmr+'&pocsag='+pocsag+'&hops='+hops})";
  html += ".then(r=>r.text()).then(msg=>{showAlert(msg);});});";
  html += "}";

  html += "function resetModes(){";
  html += "showConfirm('Reset forward settings to default?',function(){";
  html += "fetch('/api/reset-espnow-modes',{method:'POST'}).then(r=>r.text()).then(msg=>{showAlert(msg);location.reload();});});";
  html += "}";

  html += "function syncModes(){";
  html += "  if(!document.getElementById('en-sender').checked)return;";   // mesh off: syncSender keeps them greyed
  html += "  var d=document.getElementById('en-dmr');";
  html += "  var p=document.getElementById('en-pocsag');";
  html += "  if(d.checked){p.disabled=true;p.closest('label').style.opacity='0.4';p.closest('label').style.pointerEvents='none';}";
  html += "  else{p.disabled=false;p.closest('label').style.opacity='';p.closest('label').style.pointerEvents='';}";
  html += "  if(p.checked){d.disabled=true;d.closest('label').style.opacity='0.4';d.closest('label').style.pointerEvents='none';}";
  html += "  else{d.disabled=false;d.closest('label').style.opacity='';d.closest('label').style.pointerEvents='';}";
  html += "}";
  html += "syncModes();";

  // Mesh status dots — polls /api/espnow-peer-status every 5 s
  html += "var DOT_CFG={";
  html += "  ok:{color:'#4CAF50',tip:'Found / active'},";
  html += "  idle:{color:'#FF9800',tip:'Not seen recently or still searching'},";
  html += "  fail:{color:'#f44336',tip:'Connection lost'},";
  html += "  none:{color:'#ccc',tip:'No peer'},";
  html += "  info:{color:'transparent',tip:''}";
  html += "};";
  html += "function updateDots(){";
  html += "fetch('/api/espnow-peer-status').then(function(r){return r.json();}).then(function(data){";
  html += "  for(var i=0;i<4;i++){";
  html += "    var dot=document.getElementById('dot-'+i);";
  html += "    var lbl=document.getElementById('mac-label-'+i);";
  html += "    var row=document.getElementById('mesh-row-'+i);";
  html += "    if(!dot||!lbl)continue;";
  html += "    if(row)row.style.display=(i===0||data[i])?'':'none';";
  html += "    var entry=data[i]||{};";
  html += "    var s=entry.status||'none';";
  html += "    var cfg=DOT_CFG[s]||DOT_CFG.none;";
  html += "    dot.style.background=cfg.color;dot.title=cfg.tip;";
  html += "    lbl.textContent=(entry.mac&&entry.mac!=='')?entry.mac:'\u2014';";
  html += "  }";
  html += "}).catch(function(){});";
  html += "}";
  html += "updateDots();setInterval(updateDots,5000);";
  html += R"MI(
var coordShown='';
function loadCoords(){fetch('/api/mesh/coordinators').then(function(r){return r.json();}).then(function(d){
var s=document.getElementById('coord-sel');if(document.activeElement===s)return;
var o=[['auto','Automatic']],there=false;
d.list.sort(function(a,b){return a.mac<b.mac?-1:1;}).forEach(function(c){if(c.mac===d.choice)there=true;
o.push([c.mac,(c.name?c.name+' - ':'')+c.mac+(c.rssi?' ('+c.rssi+' dBm)':'')+(c.age>200?', silent for '+Math.round(c.age/60)+' min':'')]);});
if(d.choice&&!there)o.push([d.choice,(d.name?d.name+' - ':'')+d.choice+(d.on?', not heard':'')]);
var key=JSON.stringify(o)+d.choice;if(key===coordShown)return;coordShown=key;
s.textContent='';o.forEach(function(x){var e=document.createElement('option');e.value=x[0];e.textContent=x[1];s.appendChild(e);});
s.value=d.choice||'auto';s.disabled=false;}).catch(function(){});}
function chooseCoord(s){var st=document.getElementById('coord-status');st.textContent='Saving...';st.style.color='';s.blur();
fetch('/api/mesh/coordinator',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:'mac='+encodeURIComponent(s.value)})
.then(function(r){return r.text().then(function(x){st.textContent=x.replace(/^ERROR: /,'');st.style.color=r.ok?'var(--ok-color)':'var(--bad-color)';
coordShown='';loadCoords();setTimeout(updateDots,700);});}).catch(function(){st.textContent='Network error';st.style.color='var(--bad-color)';coordShown='';loadCoords();});}
loadCoords();setInterval(loadCoords,5000);
function homeAgo(s){return s<60?s+' s ago':s<3600?Math.floor(s/60)+' min ago':Math.floor(s/3600)+' h ago';}
function loadHome(){fetch('/api/mesh/home').then(function(r){return r.json();}).then(function(d){
var t=document.getElementById('home-state');
document.getElementById('home-dot').style.background=!d.on?'#ccc':d.heard?'#4CAF50':'#FF9800';
t.textContent=!d.name?'Not set':!d.on?'Set, UniversalMesh is off':d.heard?'On, last heard '+homeAgo(d.ago)+' ('+d.heard+' received)':'On, nothing heard yet';
t.title=d.on&&!d.heard?'Nobody sent anything yet, or the name, salt or key is different on the coordinator':'';
document.getElementById('send-home').style.display=d.on?'':'none';document.getElementById('home-ntf-row').style.display=d.name?'':'none';}).catch(function(){});}
function postHome(body,done){var st=document.getElementById('home-status');st.textContent='Saving...';st.style.color='';
fetch('/api/mesh/home',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:body})
.then(function(r){return r.text().then(function(x){st.textContent=x.replace(/^ERROR: /,'');st.style.color=r.ok?'var(--ok-color)':'var(--bad-color)';
if(r.ok)done();setTimeout(loadHome,300);});}).catch(function(){st.textContent='Network error';st.style.color='var(--bad-color)';});}
function saveHome(){var n=document.getElementById('home-name'),s=document.getElementById('home-salt'),k=document.getElementById('home-key');
if(!n.value){var st=document.getElementById('home-status');st.textContent='Fill in the name. To switch the channel off: Remove.';st.style.color='var(--bad-color)';return;}
postHome('name='+encodeURIComponent(n.value)+'&salt='+encodeURIComponent(s.value)+'&key='+encodeURIComponent(k.value),
function(){k.value='';k.placeholder='saved, empty = keep it';});}
function removeHome(){if(!confirm('Remove the Home channel from this hotspot? The name, salt and key are forgotten.'))return;
postHome('name=',function(){['name','salt','key'].forEach(function(x){document.getElementById('home-'+x).value='';});
document.getElementById('home-key').placeholder='16 to 32 characters';});}
loadHome();setInterval(loadHome,5000);
function inboxEsc(t){return String(t).replace(/[&<>"']/g,function(c){return {'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c];});}
function inboxWhen(m){if(m.t){var d=new Date(m.t*1000);return d.toLocaleDateString()+' '+d.toLocaleTimeString();}
if(m.old)return 'before the last reboot';var a=m.ago;return a<60?a+' s ago':a<3600?Math.floor(a/60)+' min ago':Math.floor(a/3600)+' h ago';}
var inboxMsgs=[];
function loadInbox(){fetch('/api/mesh/inbox?read=1').then(function(r){return r.json();}).then(function(d){
var el=document.getElementById('inbox-list'),u=document.getElementById('inbox-unread');
if(!d.on){el.innerHTML='<p style="color:var(--text-muted)">UniversalMesh is off.</p>';u.textContent='';return;}
u.textContent=d.unread?'('+d.unread+' new)':'';
inboxMsgs=d.msgs;
if(!d.msgs.length){el.innerHTML='<p style="color:var(--text-muted)">No messages yet.</p>';return;}
el.innerHTML=d.msgs.map(function(m,i){
var bg=m.e?'rgba(198,40,40,0.22)':'rgba(128,128,128,0.10)',bd=m.e?'#e53935':(m.out?'#1e88e5':m.ch==='Home'?'#8e24aa':'#4CAF50');
var who=m.out?'sent by this hotspot to '+(m.all?'all Wijks':'own Wijk'):inboxEsc(m.from)+' @ '+inboxEsc(m.wijk);
return '<div style="border-left:4px solid '+bd+';background:'+bg+';padding:6px 10px;margin-bottom:6px;border-radius:4px;position:relative;">'+
'<button onclick="inboxDel('+i+')" title="Delete this message" style="position:absolute;top:4px;right:6px;border:none;background:none;'+
'color:var(--text-muted);font-size:1.1em;cursor:pointer;padding:0 4px;">&times;</button>'+
'<div style="font-family:monospace;font-size:0.8em;color:var(--text-muted);padding-right:20px;">'+(m.e?'<b style="color:var(--bad-color)">112 EMERGENCY</b>':m.ch==='Home'?'<b>Home</b>':'Ch '+inboxEsc(m.ch))+
' &middot; '+who+' &middot; '+inboxWhen(m)+(m.new?' &middot; <b>new</b>':'')+'</div>'+
'<div style="margin-top:2px;word-break:break-word;">'+inboxEsc(m.text)+'</div></div>';}).join('');
}).catch(function(){});}
function meshSend(ch){var t=document.getElementById('mesh-text'),st=document.getElementById('mesh-send-status');
var txt=t.value.trim();if(!txt){st.textContent='Type a message first.';st.style.color='var(--bad-color)';return;}
if(ch==='112'&&!confirm('Send a 112 EMERGENCY to every Wijk?\n\n"'+txt+'"'))return;
var to=ch==='112'?'all':document.getElementById('mesh-to').value;
st.textContent='Sending...';st.style.color='';
fetch('/api/mesh/send',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},
body:'ch='+ch+'&to='+to+'&text='+encodeURIComponent(txt)}).then(function(r){return r.text().then(function(x){
st.textContent=x.replace(/^(OK|ERROR): /,'');st.style.color=r.ok?'var(--ok-color)':'var(--bad-color)';if(r.ok){t.value='';loadInbox();}});})
.catch(function(){st.textContent='Network error';st.style.color='var(--bad-color)';});}
function meshNtf(el,ch){var st=document.getElementById('ntf-status');
fetch('/api/mesh/ch1-notice',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:'on='+(el.checked?'1':'0')+'&ch='+ch})
.then(function(r){return r.text().then(function(x){st.textContent=x;st.style.color=r.ok?'var(--ok-color)':'var(--bad-color)';});})
.catch(function(){st.textContent='Network error';st.style.color='var(--bad-color)';el.checked=!el.checked;});}
function inboxDel(i){var m=inboxMsgs[i];if(!m)return;
fetch('/api/mesh/inbox/delete',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},
body:'id='+m.id+'&k='+m.k}).then(function(r){if(!r.ok)r.text().then(function(x){alert(x.replace(/^ERROR: /,''));});loadInbox();})
.catch(function(){alert('Network error');});}
function clearInbox(){if(!confirm('Clear all mesh messages on the hotspot?'))return;
fetch('/api/mesh/inbox/clear',{method:'POST'}).then(loadInbox);}
loadInbox();setInterval(loadInbox,5000);
)MI";

  html += "</script>";

  html += "</div>"; // close container
  html += getFooter();
  html += "</body></html>";
  return html;
}

#endif // WEB_SERVICE_ESPNOW_H
