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
 * DMR Mode Configuration Page
 * Enable/disable DMR mode and configure BrandMeister network connection.
 * Station identity and hotspot location → /system-hotspot
 */

#ifndef WEB_MODE_DMR_H
#define WEB_MODE_DMR_H

#include <Arduino.h>
#include "src/web/include/html_out.h"
#include "src/web/include/styles.h"
#include "src/web/include/navigation.h"
#include "src/web/include/utils.h"
#include "src/web/include/mode_bar.h"
#include "src/web/include/bm_servers.h"
#include "src/mmdvm/dmr_text.h"             // DMR_TEXT_MAX
#include "src/system/system_dmrhostdir.h"   // downloaded master list (built-in list as fallback)
#include "src/system/system_tgdir.h"        // BrandMeister talkgroup names
#include "src/web/pages/mode_dmr_favs.h"   // Favourite talkgroups card
#include "src/web/pages/mode_dmr_bm.h"     // BrandMeister / TGIF Manager card (static talkgroups)

extern String dmrServer;
extern String dmrServer2;
extern String dmrPassword;
extern uint16_t dmrPort;
extern uint32_t dmrRxFreq;
extern uint32_t dmrTxFreq;
extern uint8_t dmrColorCode;
extern uint8_t dmrRfPower;
extern bool modeDmrEnabled;
extern bool dmrServerEspNow;
extern uint32_t userDmrId;
extern String userCallsign;
extern String dmrXlxNum;
extern uint8_t dmrXlxModuleWanted;
extern bool dmrSingleTg;
extern bool dmrTalkerAlias;
extern bool dmrSelfOnly;
extern uint32_t dmrLinkedTg[3];

String getModeDmrPageHTML()
{
  HtmlOut html;
  html.reserve(38000);
  html = "<!DOCTYPE html><html lang='en'><head>";
  html += "<meta charset='UTF-8'>";
  html += "<meta name='viewport' content='width=device-width, initial-scale=1.0'>";
  html += "<title>DMR Configuration</title>";
  html += getSharedStyles();
  html += "</head><body>";
  html += getNavigation("mode-dmr");
  html += "<div class='container'>";
  html += "<h1>DMR Configuration</h1>";
  html += "<p>DMR through BrandMeister, TGIF, FreeDMR and other masters, or an XLX reflector. For station identity and location see <a href='/system-hotspot' style='color:var(--link-color);'>Hotspot Config</a>.</p>";
  html += getModeBarHTML("dmr", "DMR");   // active mode + login state (WRONG PASSWORD), Make active / Turn off
  html += "<div class='admin-grid'>";

  // Card: BrandMeister Network / ESP-NOW Relay

  html += "<div class='card'>";
  html += "<h3>DMR Network</h3>";
  html += "<form id='form-network' onsubmit='return saveDmrNetwork(event)'>";
  // Source selector
  html += "<div class='metric' style='margin-bottom:12px;'>";
  html += "<span class='metric-label'>DMR Source:</span>";
  html += "<label style='margin-right:16px;cursor:pointer;'>";
  html += "<input type='radio' name='dmr_source' value='brandmeister'" + String(!dmrServerEspNow ? " checked" : "") + " onchange='updateSourceMode()'> BrandMeister";
  html += "</label>";
  html += "<label style='cursor:pointer;'>";
  html += "<input type='radio' name='dmr_source' value='espnow'" + String(dmrServerEspNow ? " checked" : "") + " onchange='updateSourceMode()'> UniversalMesh";
  html += "</label>";
  html += "</div>";
  dmrHostDirRequest();                       // loads the downloaded list in the background (next page load)
  int srvCount;
  const BMServer *srvList = dmrServerList(srvCount);
  bool isKnownServer = false;
  for (int i = 0; i < srvCount; i++) {
    if (dmrServer.equalsIgnoreCase(srvList[i].address)) { isKnownServer = true; break; }
  }
  // BrandMeister-only fields (hidden in ESP-NOW mode)
  html += "<div id='bm-fields'" + String(dmrServerEspNow ? " style='display:none;'" : "") + ">";
  html += "<div class='metric'><span class='metric-label'>Server:</span>";
  html += "<select id='serverSelect' style='width:60%;margin-right:8px;' onchange='updateServerField()'>";
  html += "<option value='custom'" + String(!isKnownServer ? " selected" : "") + ">Custom Server (enter below)</option>";
  // Grouped by network; data-port / data-pw let the page fill the port and the public password
  // (as in fernandofatech's Community Edition fork)
  const char *group = "";
  for (int i = 0; i < srvCount; i++) {
    if (strcmp(group, srvList[i].network) != 0) {
      if (*group) html += "</optgroup>";
      group = srvList[i].network;
      html += "<optgroup label='" + htmlEscape(group) + "'>";
    }
    html += "<option value='" + htmlEscape(srvList[i].address) + "' data-port='" + String(srvList[i].port) + "'";
    if (srvList[i].password) html += " data-pw='" + htmlEscape(srvList[i].password) + "'";
    if (dmrServer.equalsIgnoreCase(srvList[i].address)) html += " selected";
    html += ">" + htmlEscape(srvList[i].name) + "</option>";
  }
  if (*group) html += "</optgroup>";
  html += "</select>";
  html += "<input type='text' id='serverInput' name='dmr_server' placeholder='IP or FQDN' value='" + htmlEscape(dmrServer) + "' style='width:38%;display:inline-block;'>";
  html += "</div>";
  // Backup server: the page fills the list with the other servers of the same network (fillBackup). Idea: fernandofatech's CE
  html += "<div class='metric'><span class='metric-label'>Backup server:</span>";
  html += "<select id='backupSelect' style='width:60%;margin-right:8px;' onchange='updateBackupField()'></select>";
  html += "<input type='text' id='backupInput' name='dmr_server2' placeholder='none' value='" + htmlEscape(dmrServer2) + "' style='width:38%;display:inline-block;'>";
  html += "</div>";
  html += "<p style='font-size:0.85em;opacity:0.8;'>Takes over when your server has not answered for about a minute. It must be on the same network: it uses the same port and password.</p>";
  html += "<div class='metric'><span class='metric-label'>Port:</span><input type='text' name='dmr_port' value='" + String(dmrPort) + "' maxlength='5' pattern='\\d{1,5}' title='1-65535'></div>";
  html += "<div class='metric'><span class='metric-label'>Password:</span><input type='password' name='dmr_password' value='" + htmlEscape(dmrPassword) + "'></div>";
  html += "<p id='net-hint' style='font-size:0.85em;opacity:0.8;'>" +
          String(dmrHostDirLoaded() ? "Server list from pistar.uk (refreshed weekly)." : "Built-in server list (the newer list from pistar.uk loads in the background).") + "</p>";
  html += "</div>"; // end bm-fields
  html += "<div class='metric'><span class='metric-label'>RX Frequency (Hz):</span><input type='text' name='dmr_rx_freq' value='" + String(dmrRxFreq) + "' required maxlength='10' pattern='\\d{1,10}' title='Enter up to 10 digits'></div>";
  html += "<div class='metric'><span class='metric-label'>TX Frequency (Hz):</span><input type='text' name='dmr_tx_freq' value='" + String(dmrTxFreq) + "' required maxlength='10' pattern='\\d{1,10}' title='Enter up to 10 digits'></div>";
  html += "<div class='metric'><span class='metric-label'>Color Code (1-15):</span><input type='text' name='dmr_color_code' value='" + String(dmrColorCode) + "' required maxlength='2' pattern='1[0-5]|[1-9]' title='Enter 1-15'></div>";
  html += "<div class='metric'><span class='metric-label'>RF Power (0-255):</span><input type='text' name='dmr_rf_power' value='" + String(dmrRfPower) + "' required maxlength='3' pattern='25[0-5]|2[0-4][0-9]|1[0-9]{2}|[0-9]{1,2}' title='Enter 0-255'></div>";  html += "<div class='action-buttons-vertical'>";
  html += "<button class='btn btn-success' type='submit'>Save</button>";
  html += "<button class='btn btn-danger' type='button' onclick='resetDmrNetwork()'>Reset to Default</button>";
  html += "</div>";
  html += "</form>";
  html += "<div id='network-status' style='margin-top:10px;padding:10px;display:none;'></div>";
  html += "</div>";

  // Card: talkgroups (drop the dynamic talkgroups without a 4000 contact on the radio)
  html += "<div class='card'>";
  html += "<h3>Talkgroups</h3>";
  bool tgNames = dmrNetworkIsBrandMeister();
  if (tgNames) tgDirRequest();               // cache or download (refreshed weekly)
  String lastTgName = (tgNames && dmrLinkedTg[2]) ? String(tgDirName(dmrLinkedTg[2])) : String("");
  html += "<p>Last talkgroup called from your radio: <b>" +
          String(dmrLinkedTg[2] ? "TG " + String(dmrLinkedTg[2]) : String("none")) + "</b>" +
          (lastTgName.length() ? " " + htmlEscape(lastTgName) : String("")) + "</p>";
  html += "<p>Disconnect drops the dynamic talkgroups on the network, the same as calling 4000 from the radio "
          "(useful when the radio has no 4000 contact).</p>";
  html += "<div class='action-buttons-vertical'>";
  html += "<button class='btn btn-danger' type='button' onclick='dmrUnlink()'>Disconnect talkgroups (4000)</button>";
  html += "</div>";
  html += "<div class='metric' style='margin-top:12px;'><span class='metric-label'>One talkgroup at a time:</span>";
  html += "<label class='switch'><input type='checkbox' id='dmr-single'" + String(dmrSingleTg ? " checked" : "") +
          " onchange='dmrSingle(this.checked)'><span class='slider'></span></label></div>";
  html += "<p style='font-size:0.85em;opacity:0.8;'>When your radio calls a different talkgroup, the hotspot "
          "sends 4000 after that call and links the new one again, so only the new one stays linked.</p>";
  html += "<div class='metric' style='margin-top:12px;'><span class='metric-label'>Send name as Talker Alias:</span>";
  html += "<label class='switch'><input type='checkbox' id='dmr-ta'" + String(dmrTalkerAlias ? " checked" : "") +
          " onchange='dmrTa(this.checked)'><span class='slider'></span></label></div>";
  html += "<p style='font-size:0.85em;opacity:0.8;'>Network calls carry the caller's callsign and name from the "
          "lookup as Talker Alias, so a radio without the caller in its contacts shows who is talking. Needs a "
          "radio that shows Talker Alias (e.g. AnyTone).</p>";
  html += "<div class='metric' style='margin-top:12px;'><span class='metric-label'>Only my DMR ID (self only):</span>";
  html += "<label class='switch'><input type='checkbox' id='dmr-self'" + String(dmrSelfOnly ? " checked" : "") +
          " onchange='dmrSelf(this.checked)'><span class='slider'></span></label></div>";
  html += "<p style='font-size:0.85em;opacity:0.8;'>Only calls from your own DMR ID (" + String(userDmrId) +
          ") go from the radio to the network; other radios near the hotspot are not sent on (as SelfOnly in MMDVMHost).</p>";
  html += "</div>";

  // Card: favourite talkgroups (link with a short key-up), after fernandofatech's Community Edition fork
  html += getDmrFavsCardHTML();

  // Card: BrandMeister / TGIF Manager, static talkgroups (only with a BrandMeister or TGIF master), from
  // fernandofatech's Community Edition fork
  html += getBmManagerCardHTML();

  // Card: BrandMeister talkgroup list (system_tgdir.cpp, from fernandofatech's Community Edition fork)
  html += "<div class='card'>";
  html += "<h3>BrandMeister Talkgroups</h3>";
  html += "<p style='font-size:0.85em;opacity:0.8;'>Every BrandMeister talkgroup with its name, by region. "
          "Program the number into your radio as a group call contact.";
  if (!tgNames) html += " Your DMR network is not BrandMeister: its talkgroups can have other numbers.";
  html += "</p>";
  html += "<div class='metric'><input id='tg-q' type='text' placeholder='Search name or number' style='width:100%' oninput='tgSearchSoon()'></div>";
  html += "<div class='metric'><span class='metric-label'>Region:</span><select id='tg-g' onchange='tgSearch()'><option value=''>All</option></select></div>";
  html += "<p id='tg-state' style='font-size:0.85em;opacity:0.8;'>Loading the talkgroup list...</p>";
  html += "<div id='tg-list' style='max-height:320px;overflow-y:auto;'></div>";
  html += "</div>";

  // Card: XLX reflector as the DMR network - idea from fernandofatech's Community Edition fork
  html += "<div class='card'>";
  html += "<h3>XLX Reflector</h3>";
  html += "<p>Pick an XLX reflector by number and a module (A-Z) instead of a custom server. Your "
          "BrandMeister/other master settings above are kept and used again once this is switched off.</p>";
  html += "<p id='xlx-status' style='font-weight:bold;'>Loading...</p>";
  html += "<div style='display:flex;gap:8px;flex-wrap:wrap;align-items:center;'>";
  html += "<input type='text' id='xlx-num' placeholder='Reflector, e.g. 950' value='" +
          dmrXlxNum + "' style='width:140px;'>";
  html += "<button class='btn btn-secondary' type='button' onclick='xlxBrowse()'>Browse&hellip;</button>";
  html += "<select id='xlx-module'>";
  for (char m = 'A'; m <= 'Z'; m++)
    html += "<option value='" + String(m) + "'" + String((char)dmrXlxModuleWanted == m ? " selected" : "") + ">" + String(m) + "</option>";
  html += "</select>";
  html += "<button class='btn btn-primary' type='button' onclick='xlxLink()'>Link</button>";
  html += "<button class='btn btn-danger' type='button' onclick='xlxOff()'>Off (back to master)</button>";
  html += "</div>";
  html += "</div>";

  // Card 3: test transmission (TX path check without a network call)
  html += "<div class='card'>";
  html += "<h3>Test Transmission</h3>";
  html += "<p>Transmits about 2 seconds of silence on TS2 from your own DMR ID (" + String(userDmrId) +
          ") to <b>TG 9</b> (local, does not go to BrandMeister). Your radio should show your callsign and TG 9: "
          "this checks frequency, colour code and the transmit path.</p>";
  html += "<div class='action-buttons-vertical'>";
  html += "<button class='btn btn-primary' type='button' onclick='dmrTestTx()'>Test Transmission</button>";
  html += "</div>";
  html += "</div>";

  // Card 4: a text message to the own radio
  html += "<div class='card'>";
  html += "<h3>Send Text to My Radio</h3>";
  html += "<p>A DMR text message to your own DMR ID (" + String(userDmrId) + "), only from this hotspot: it does not go to the network. "
          "It comes from 9999 and goes out when the radio is quiet.</p>";
  html += "<form onsubmit='dmrText();return false;'>";
  html += "<input type='text' id='dmr-text' maxlength='" + String(DMR_TEXT_MAX) + "' autocomplete='off' placeholder='Up to " + String(DMR_TEXT_MAX) +
          " characters' style='width:100%;box-sizing:border-box;margin-bottom:10px'>";
  html += "<button class='btn btn-primary' type='submit'>Send</button>";
  html += "</form>";
  html += "</div>";

  html += "</div>"; // close admin-grid


  // ===============================
  // JavaScript
  // ===============================
  html += "<script>\n";

  // Modal helpers
  html += "function showModal(contentFn) {\n";
  html += "  var overlay = document.createElement('div');\n";
  html += "  overlay.className = 'modal-overlay';\n";
  html += "  var box = document.createElement('div');\n";
  html += "  box.className = 'modal-box';\n";
  html += "  contentFn(box, function() { document.body.removeChild(overlay); });\n";
  html += "  overlay.appendChild(box);\n";
  html += "  overlay.addEventListener('click', function(e) { if (e.target === overlay) document.body.removeChild(overlay); });\n";
  html += "  document.body.appendChild(overlay);\n";
  html += "}\n";
  html += "function showAlert(msg, onOk) {\n";
  html += "  showModal(function(box, close) {\n";
  html += "    box.innerHTML = '<h4>' + msg + '</h4>';\n";
  html += "    var btns = document.createElement('div'); btns.className = 'modal-buttons';\n";
  html += "    var ok = document.createElement('button'); ok.textContent = 'OK'; ok.className = 'btn btn-primary';\n";
  html += "    ok.onclick = function() { close(); if (onOk) onOk(); };\n";
  html += "    btns.appendChild(ok); box.appendChild(btns);\n";
  html += "  });\n";
  html += "}\n";
  html += "function showConfirm(msg, onYes) {\n";
  html += "  showModal(function(box, close) {\n";
  html += "    box.innerHTML = '<h4>' + msg + '</h4>';\n";
  html += "    var btns = document.createElement('div'); btns.className = 'modal-buttons';\n";
  html += "    var yes = document.createElement('button'); yes.textContent = 'Yes'; yes.className = 'btn btn-success';\n";
  html += "    yes.onclick = function() { close(); onYes(); };\n";
  html += "    var no = document.createElement('button'); no.textContent = 'Cancel'; no.className = 'btn btn-danger';\n";
  html += "    no.onclick = close;\n";
  html += "    btns.appendChild(yes); btns.appendChild(no); box.appendChild(btns);\n";
  html += "  });\n";
  html += "}\n";
  html += "function saveAndReboot(msg) {\n";
  html += "  showAlert(msg + '<br><br>The device will now reboot.', function() {\n";
  html += "    fetch('/api/reboot', {method: 'POST'});\n";
  html += "    document.body.innerHTML = '<div style=\"display:flex;justify-content:center;align-items:center;height:100vh;font-family:sans-serif;font-size:24px;\">Rebooting... Page will reload in 10 seconds.</div>';\n";
  html += "    setTimeout(function() { location.reload(); }, 10000);\n";
  html += "  });\n";
  html += "}\n";

  // Source mode toggle (BrandMeister vs ESP-NOW Relay)
  html += "function updateSourceMode() {\n";
  html += "  var espnow = document.querySelector('[name=dmr_source]:checked').value === 'espnow';\n";
  html += "  document.getElementById('bm-fields').style.display = espnow ? 'none' : '';\n";
  html += "}\n";

  // Server dropdown helper
  html += "function serverNet(o) { return o && o.value !== 'custom' ? o.parentNode.label + '|' + (o.dataset.port || '62031') + '|' + (o.dataset.pw || '') : ''; }\n";
  // The backup list: the other servers with the same network, port and password (all of them for a custom server)
  html += "function fillBackup() {\n";
  html += "  var sel = document.getElementById('serverSelect'), bak = document.getElementById('backupSelect'), inp = document.getElementById('backupInput');\n";
  html += "  var net = serverNet(sel.options[sel.selectedIndex]), found = false;\n";
  html += "  bak.innerHTML = '';\n";
  html += "  bak.add(new Option('None', '')); bak.add(new Option('Custom server (enter below)', 'custom'));\n";
  html += "  for (var i = 0; i < sel.options.length; i++) {\n";
  html += "    var o = sel.options[i];\n";
  html += "    if (o.value === 'custom' || o.value === sel.value || (net && serverNet(o) !== net)) continue;\n";
  html += "    bak.add(new Option(net ? o.text : o.parentNode.label + ': ' + o.text, o.value));\n";
  html += "    if (o.value.toLowerCase() === inp.value.toLowerCase()) found = o.value;\n";
  html += "  }\n";
  html += "  bak.value = !inp.value ? '' : found || 'custom';\n";
  html += "}\n";
  html += "function updateBackupField() {\n";
  html += "  var v = document.getElementById('backupSelect').value, inp = document.getElementById('backupInput');\n";
  html += "  inp.value = v === 'custom' ? '' : v;\n";
  html += "  if (v === 'custom') inp.focus();\n";
  html += "}\n";
  html += "var backupNet = serverNet(document.getElementById('serverSelect').selectedOptions[0]);\n";
  html += "fillBackup();\n";
  html += "function updateServerField() {\n";
  html += "  var sel = document.getElementById('serverSelect');\n";
  html += "  var inp = document.getElementById('serverInput');\n";
  html += "  var net = serverNet(sel.options[sel.selectedIndex]), bak = document.getElementById('backupInput');\n";
  html += "  if (net !== backupNet || bak.value === sel.value) bak.value = '';\n";   // a backup of another network does not work
  html += "  backupNet = net;\n";
  html += "  fillBackup();\n";
  html += "  if (sel.value === 'custom') { inp.value = ''; inp.focus(); return; }\n";
  html += "  inp.value = sel.value;\n";
  html += "  var o = sel.options[sel.selectedIndex];\n";
  html += "  document.querySelector('[name=dmr_port]').value = o.dataset.port || '62031';\n";
  html += "  var pw = document.querySelector('[name=dmr_password]');\n";
  html += "  var hint = document.getElementById('net-hint');\n";
  html += "  if (o.dataset.pw) { pw.value = o.dataset.pw; hint.textContent = 'Public password for ' + o.parentNode.label + ' filled in.'; }\n";
  html += "  else { pw.value = ''; hint.textContent = o.parentNode.label + ' uses your personal hotspot password from its self-care page.'; }\n";
  html += "}\n";

  // DMR Network save/reset
  html += "function saveDmrNetwork(e) {\n";
  html += "  e.preventDefault();\n";
  html += "  var source = document.querySelector('[name=dmr_source]:checked').value;\n";
  html += "  var rxfreq = document.querySelector('[name=dmr_rx_freq]').value;\n";
  html += "  var txfreq = document.querySelector('[name=dmr_tx_freq]').value;\n";
  html += "  var colorcode = document.querySelector('[name=dmr_color_code]').value;\n";
  html += "  var rfpower = document.querySelector('[name=dmr_rf_power]').value;\n";
  html += "  if (!rxfreq || !/^\\d{1,10}$/.test(rxfreq)) { showAlert('RX Frequency must be numeric'); return false; }\n";
  html += "  if (!txfreq || !/^\\d{1,10}$/.test(txfreq)) { showAlert('TX Frequency must be numeric'); return false; }\n";
  html += "  if (!colorcode || colorcode < 1 || colorcode > 15) { showAlert('Color Code must be 1-15'); return false; }\n";
  html += "  var body = 'source=' + source + '&rxfreq=' + rxfreq + '&txfreq=' + txfreq + '&colorcode=' + colorcode + '&rfpower=' + rfpower;\n";
  html += "  var confirmMsg;\n";
  html += "  if (source === 'espnow') {\n";
  html += "    confirmMsg = 'Save DMR network settings?<br><br>Source: UniversalMesh';\n";
  html += "  } else {\n";
  html += "    var server = document.getElementById('serverInput').value;\n";
  html += "    var password = document.querySelector('[name=dmr_password]').value;\n";
  html += "    if (!server) { showAlert('Server address is required'); return false; }\n";
  html += "    if (!password) { showAlert('Password is required'); return false; }\n";
  html += "    var port = document.querySelector('[name=dmr_port]').value;\n";
  html += "    if (!/^\\d{1,5}$/.test(port) || port < 1 || port > 65535) { showAlert('Port must be 1-65535'); return false; }\n";
  html += "    body += '&server=' + encodeURIComponent(server) + '&password=' + encodeURIComponent(password) + '&port=' + port;\n";
  html += "    var backup = document.getElementById('backupInput').value.trim();\n";
  html += "    body += '&server2=' + encodeURIComponent(backup);\n";
  html += "    confirmMsg = 'Save DMR network settings?<br><br>Server: ' + server + (backup ? '<br>Backup server: ' + backup.replace(/</g, '&lt;') : '');\n";
  html += "  }\n";
  html += "  showConfirm(confirmMsg, function() {\n";
  html += "    fetch('/api/save-dmr-network', {\n";
  html += "      method: 'POST',\n";
  html += "      headers: {'Content-Type': 'application/x-www-form-urlencoded'},\n";
  html += "      body: body\n";
  html += "    }).then(r => r.text()).then(msg => { netSaved(msg); });\n";
  html += "  });\n";
  html += "  return false;\n";
  html += "}\n";
  // Applied at once (log out, new radio settings, log in); only a switch to/from the ESP-NOW relay restarts
  html += "function netSaved(msg) {\n";
  html += "  if (/restart/i.test(msg)) { saveAndReboot(msg); return; }\n";
  html += "  showAlert(msg + '<br><br>The hotspot logs in on the new server now (no restart). The main page shows when it is connected.');\n";
  html += "}\n";
  html += "function resetDmrNetwork() {\n";
  html += "  showConfirm('Reset BrandMeister network settings to defaults?', function() {\n";
  html += "    fetch('/api/reset-dmr-network', {method: 'POST'}).then(r => r.text()).then(msg => { netSaved(msg); });\n";
  html += "  });\n";
  html += "}\n";

  html += "function dmrUnlink() { fetch('/api/dmr-unlink', {method:'POST'}).then(function(r){return r.text();}).then(showAlert); }\n";
  html += "function dmrTa(on) { fetch('/api/dmr-ta?on=' + (on ? 1 : 0), {method:'POST'}); }\n";
  html += "var tgT = 0, tgGroupsDone = false;\n";
  html += "function tgEsc(s) { return String(s).replace(/[&<>\"']/g, function(c){return {'&':'&amp;','<':'&lt;','>':'&gt;','\"':'&quot;',\"'\":'&#39;'}[c];}); }\n";
  html += "function tgSearchSoon() { clearTimeout(tgT); tgT = setTimeout(tgSearch, 400); }\n";
  html += "function tgSearch() {\n";
  html += "  var q = document.getElementById('tg-q').value.trim(), g = document.getElementById('tg-g').value;\n";
  html += "  fetch('/api/bm-talkgroups?q=' + encodeURIComponent(q) + (g !== '' ? '&g=' + g : '')).then(function(r){return r.json();}).then(function(j){\n";
  html += "    var st = document.getElementById('tg-state');\n";
  html += "    if (!tgGroupsDone && j.groups.length) { tgGroupsDone = true; var s = document.getElementById('tg-g');\n";
  html += "      j.groups.forEach(function(x){ var o = document.createElement('option'); o.value = x.k; o.textContent = x.n + ' (' + x.c + ')'; s.appendChild(o); }); }\n";
  html += "    if (j.state === 'loading') { st.textContent = 'Loading the talkgroup list...'; setTimeout(tgSearch, 3000); }\n";
  html += "    else if (j.state === 'failed') st.textContent = 'The talkgroup list could not be downloaded from BrandMeister, trying again later.';\n";
  html += "    else st.textContent = j.matched > j.items.length ? j.items.length + ' of ' + j.matched + ' shown, search to narrow down' : j.matched + ' talkgroups';\n";
  html += "    var out = [];\n";
  html += "    j.items.forEach(function(t){ out.push('<div class=\"metric\"><span class=\"metric-label\"><b>TG ' + t.tg + '</b></span><span>' + tgEsc(t.n) + ' <button type=\"button\" class=\"btn btn-secondary fav-star\" style=\"margin:2px\" data-tg=\"' + t.tg + '\" onclick=\"favStar(this)\"></button></span></div>'); });\n";
  html += "    document.getElementById('tg-list').innerHTML = out.join('');\n";
  html += "    document.querySelectorAll('.fav-star').forEach(favStarDraw);\n";
  html += "  }).catch(function(){ setTimeout(tgSearch, 5000); });\n";
  html += "}\n";
  html += "function dmrSelf(on) { fetch('/api/dmr-self?on=' + (on ? 1 : 0), {method:'POST'}); }\n";
  html += "function dmrSingle(on) { fetch('/api/dmr-single?on=' + (on ? 1 : 0), {method:'POST'}); }\n";
  html += "function dmrTestTx() {\n";
  html += "  showConfirm('Transmit a DMR test now?<br><br>From " + userCallsign + " (" + String(userDmrId) + ") to TG 9, TS2, about 2 seconds.<br><br>Set your radio to TS2 / TG 9 and listen.', function() {\n";
  html += "    fetch('/api/dmr-test-tx', {method: 'POST'}).then(r => r.text()).then(msg => { showAlert(msg); });\n";
  html += "  });\n";
  html += "}\n";

  html += "function dmrText() {\n";
  html += "  var i = document.getElementById('dmr-text');\n";
  html += "  fetch('/api/dmr-text', {method: 'POST', headers: {'Content-Type': 'application/x-www-form-urlencoded'}, body: 'text=' + encodeURIComponent(i.value)})\n";
  html += "    .then(function(r) { return r.text().then(function(t) { if (r.ok) i.value = ''; showAlert(t); }); })\n";
  html += "    .catch(function() { showAlert('No answer from the hotspot.'); });\n";
  html += "}\n";

  // XLX reflector
  html += "function xlxStatus() {\n";
  html += "  fetch('/api/xlx-status').then(function(r){return r.json();}).then(function(d){\n";
  html += "    var el = document.getElementById('xlx-status'); if (!el) return;\n";
  html += "    if (!d.active) { el.textContent = 'Off: using the master above.'; el.style.color = ''; return; }\n";
  html += "    el.textContent = d.label + (d.country ? ' (' + d.country + ')' : '') + (d.linked ? ' - module linked' : ' - linking...');\n";
  html += "    el.style.color = d.linked ? 'var(--ok-color)' : 'var(--warn-color)';\n";
  html += "  }).catch(function(){});\n";
  html += "}\n";
  html += "function xlxLink() {\n";
  html += "  var num = document.getElementById('xlx-num').value.trim();\n";
  html += "  var mod = document.getElementById('xlx-module').value;\n";
  html += "  if (!num) { showAlert('Type a reflector number, e.g. 950'); return; }\n";
  html += "  fetch('/api/xlx-link?num=' + encodeURIComponent(num) + '&module=' + mod, {method:'POST'})\n";
  html += "    .then(function(r){return r.text();}).then(function(msg){ showAlert(msg); xlxStatus(); }).catch(function(){});\n";
  html += "}\n";
  html += "function xlxOff() {\n";
  html += "  fetch('/api/xlx-off', {method:'POST'}).then(function(r){return r.text();}).then(function(msg){ showAlert(msg); xlxStatus(); }).catch(function(){});\n";
  html += "}\n";
  html += "function xlxFetchList(q, cb) {\n";
  html += "  fetch('/api/xlx-reflectors' + (q ? '?q=' + encodeURIComponent(q) : '')).then(function(r){return r.json();})\n";
  html += "    .then(function(d){ cb(d.items, d.state); }).catch(function(){ cb([], -1); });\n";
  html += "}\n";
  html += "function xlxBrowse() {\n";
  html += "  showModal(function(box, close) {\n";
  html += "    box.style.minWidth = '320px';\n";
  html += "    box.innerHTML = '<h4>XLX reflectors</h4>"
          "<input type=\"text\" id=\"xlx-browse-q\" placeholder=\"Search number or address\" style=\"width:100%;margin-bottom:10px;\">"
          "<div id=\"xlx-browse-list\" style=\"max-height:260px;overflow-y:auto;\">Loading...</div>';\n";
  html += "    var listEl = box.querySelector('#xlx-browse-list');\n";
  html += "    var fill = function(q) {\n";
  html += "      xlxFetchList(q, function(items, state) {\n";
  html += "        if (!items.length) {\n";
  html += "          if ((state === 0 || state === 1) && !q && document.body.contains(listEl)) {\n";
  html += "            listEl.innerHTML = 'Loading the reflector list...';\n";
  html += "            setTimeout(function(){ if (document.body.contains(listEl)) fill(''); }, 2000);\n";
  html += "            return;\n";
  html += "          }\n";
  html += "          listEl.innerHTML = (state === 3) ? 'Download failed, try again later.' : 'No match.';\n";
  html += "          return;\n";
  html += "        }\n";
  html += "        var h = '';\n";
  html += "        items.forEach(function(r){\n";
  html += "          h += '<div style=\"padding:6px 4px;cursor:pointer;border-bottom:1px solid var(--border-color);\" ' +\n";
  html += "               'onclick=\"document.getElementById(\\'xlx-num\\').value=\\''+r.num+'\\';this.closest(\\'.modal-overlay\\').remove();\">' +\n";
  html += "               '<b>XLX' + r.num + '</b> &nbsp; ' + (r.country ? r.country + ' &nbsp; ' : '') + r.host + '</div>';\n";
  html += "        });\n";
  html += "        listEl.innerHTML = h;\n";
  html += "      });\n";
  html += "    };\n";
  html += "    fill('');\n";
  html += "    var deb = null;\n";
  html += "    box.querySelector('#xlx-browse-q').addEventListener('input', function(e) {\n";
  html += "      clearTimeout(deb); var v = e.target.value; deb = setTimeout(function(){ fill(v); }, 250);\n";
  html += "    });\n";
  html += "    var btns = document.createElement('div'); btns.className = 'modal-buttons';\n";
  html += "    var cancel = document.createElement('button'); cancel.textContent = 'Close'; cancel.className = 'btn btn-secondary';\n";
  html += "    cancel.onclick = close; btns.appendChild(cancel); box.appendChild(btns);\n";
  html += "  });\n";
  html += "}\n";
  html += "xlxStatus(); setInterval(xlxStatus, 5000);\n";
  html += "tgSearch();\n";


  html += "</script>\n";

  html += "</div>";
  html += getFooter();
  html += "</body></html>";
  return html;
}

#endif // WEB_MODE_DMR_H
