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
 * system_setup.h - Setup wizard (/setup)
 *
 * Everything a new hotspot needs on one page: callsign (written to every place that uses one),
 * DMR ID + ESSID, the radio and where to talk (which pick the active mode, cross modes included),
 * BrandMeister server + password (DMR talkgroups only), frequency + colour code / RAN / NAC, board
 * preset (modem pins, screen rotation, encoder) and an optional location. Opened over the setup access
 * point it starts with the Wi-Fi network to join (scan + password). One Save, then a reboot;
 * for a reflector mode the browser then opens that mode's page to pick a reflector.
 * Shown automatically by "/" while the callsign is still the default (DMR_CALLSIGN), and the
 * Improv step of the web flasher links straight here. Saved by /api/setup (web_handlers_setup.cpp).
 */

#ifndef WEB_SYSTEM_SETUP_H
#define WEB_SYSTEM_SETUP_H

#include <Arduino.h>
#include "src/web/include/html_out.h"
#include "src/web/include/styles.h"
#include "src/web/include/navigation.h"
#include "src/web/include/bm_servers.h"
#include "src/system/system_dmrhostdir.h"   // downloaded master list (built-in list as fallback)
#include "src/web/include/board_presets.h"
#include "src/web/include/timezones.h"
#include "src/boards/board.h"
#include "src/mmdvm/mmdvm_mode.h"           // active mode, implemented modes
#include "src/mmdvm/mmdvm_nxdn.h"           // nxdnLink.s.code = RAN
#include "src/mmdvm/mmdvm_p25.h"            // p25Link.s.code = NAC
#include "include/config.h"
#include <WiFi.h>

extern bool     softAPActive;
extern volatile bool ethConnected;
extern String   mdnsHostname;
extern String   userCallsign;
extern uint32_t userDmrId;
extern uint8_t  userDmrSsid;
extern String   dmrServer;
extern String   dmrPassword;
extern uint32_t dmrRxFreq;
extern uint32_t dmrTxFreq;
extern bool     dmrServerEspNow;
extern uint8_t  dmrColorCode;
extern String   hotspotLatitude;
extern String   hotspotLongitude;
extern String   hotspotLocation;
extern int      mmdvmRxPin, mmdvmTxPin, mmdvmBootPin, mmdvmResetPin, mmdvmWakeupPin;
extern String   webUsername;
extern String   ntpTimezone;
extern String   webPassword;

// Value for an HTML attribute (quotes, <, >, & escaped)
static String setupAttr(const String &s) {
  String out;
  out.reserve(s.length() + 8);
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '&') out += "&amp;";
    else if (c == '\'') out += "&#39;";
    else if (c == '"') out += "&quot;";
    else if (c == '<') out += "&lt;";
    else if (c == '>') out += "&gt;";
    else out += c;
  }
  return out;
}

String getSetupPageHTML()
{
  const bool fresh = (userCallsign == DMR_CALLSIGN);
  HtmlOut html;
  html.reserve(16000);
  html = "<!DOCTYPE html><html lang='en'><head>";
  html += "<meta charset='UTF-8'>";
  html += "<meta name='viewport' content='width=device-width, initial-scale=1.0'>";
  html += "<title>Hotspot Setup</title>";
  html += getSharedStyles();
  html += "<style>"
          ".setup-step{counter-increment:step}"
          ".setup-step h3:before{content:counter(step) '. ';color:var(--link-color)}"
          ".setup-hint{font-size:0.85em;color:var(--text-muted);margin:6px 0 0}"
          ".setup-ok{color:var(--ok-color)}.setup-err{color:var(--bad-color)}"
          ".setup-boards label{display:block;padding:8px 0;cursor:pointer}"
          "#setup-ids button{margin:4px 6px 0 0}"
          "</style>";
  html += "</head><body>";
  html += getNavigation("setup");
  html += "<div class='container' style='counter-reset:step'>";
  html += "<h1>Hotspot Setup</h1>";
  html += fresh
      ? "<p>Welcome! Fill in these steps once and press <b>Save &amp; Reboot</b>. "
        "Everything can be changed later under Settings.</p>"
      : "<p>Change the basic settings in one go. Advanced options stay on their own pages under Settings.</p>";
  if (!fresh) {
    // What Save changes on a hotspot that is already set up (plus the cases that would really break)
    html += "<div class='info' style='margin-bottom:16px;border-left:4px solid #ff9800'><strong>Note:</strong> "
            "this hotspot is already set up. Save &amp; Reboot makes the mode you pick below the active one, "
            "switches DMR to BrandMeister when you talk on DMR talkgroups, uses one frequency for receive and "
            "transmit (simplex) and applies the board preset you pick.";
    if (dmrServerEspNow)
      html += "<br><b>DMR now comes from UniversalMesh</b>: saving with DMR talkgroups switches it back to BrandMeister.";
    if (dmrRxFreq != dmrTxFreq)
      html += "<br><b>Receive and transmit frequency differ now</b>: saving here sets both to one frequency.";
    html += "</div>";
  }
  if (fresh && webUsername == WEB_USERNAME && webPassword == WEB_PASSWORD)
    html += "<p class='setup-hint'>The other pages ask for the web login <b>" WEB_USERNAME "</b> / <b>" WEB_PASSWORD
            "</b> until you change it under Admin.</p>";
  html += "<div class='admin-grid'>";

  // 0. Wi-Fi: only when the wizard is opened over the setup access point (a phone on MMDVM-Setup); the
  // network is saved with the rest and joined after the reboot
  const bool wifiStep = softAPActive;
  const bool netUp = WiFi.status() == WL_CONNECTED || ethConnected;
  if (wifiStep) {
    html += "<div class='card setup-step'><h3>Your Wi-Fi</h3>";
    html += netUp
        ? "<p class='setup-hint' style='margin-top:0'>Connected to <b>" + setupAttr(WiFi.SSID()) + "</b> now. Fill this in only "
          "to add another network; leave it empty to keep the saved ones.</p>"
        : String("<p class='setup-hint' style='margin-top:0'>The network the hotspot joins after the reboot: your home Wi-Fi, "
                 "or your phone's own hotspot on the road.</p>");
    html += "<div class='action-buttons-vertical' style='margin-top:8px'>"
            "<button class='btn btn-warning' onclick='wifiScan()'>Search for networks</button></div>";
    html += "<div id='wifi-list' class='setup-boards'></div>";
    html += "<div class='metric'><span class='metric-label'>Network:</span>"
            "<input type='text' id='wifi-ssid' maxlength='32' autocomplete='off' style='width:140px' placeholder='Wi-Fi name'></div>";
    html += "<div class='metric'><span class='metric-label'>Password:</span>"
            "<input type='password' id='wifi-pass' maxlength='63' autocomplete='off' style='width:140px'></div>";
    html += "<label class='setup-hint' style='display:block'><input type='checkbox' "
            "onchange=\"$('wifi-pass').type=this.checked?'text':'password'\"> Show password</label>";
    html += "<p class='setup-hint'>A wrong password: after a minute or two the setup Wi-Fi comes back and opens the "
            "Wi-Fi page, to fix it there.</p>";
    html += "</div>";
  }

  // 1. Station
  html += "<div class='card setup-step'><h3>Your station</h3>";
  html += "<div class='metric'><span class='metric-label'>Callsign:</span>"
          "<input type='text' id='callsign' maxlength='10' autocomplete='off' style='width:140px;text-transform:uppercase' "
          "placeholder='your callsign' value='" + (fresh ? String("") : setupAttr(userCallsign)) + "'></div>";
  html += "<div class='action-buttons-vertical' style='margin-top:8px'>"
          "<button class='btn btn-primary' onclick='lookupId()'>Find my DMR ID</button></div>";
  html += "<div id='setup-ids' class='setup-hint'>Looks up radioid.net (needs internet).</div>";
  html += "<div class='metric'><span class='metric-label'>DMR ID:</span>"
          "<input type='number' id='dmrid' min='1' max='9999999' style='width:140px' value='" +
          ((fresh && userDmrId == DMR_ID) ? String("") : String(userDmrId)) + "'></div>";
  html += "<div class='metric'><span class='metric-label'>ESSID (0-99):</span>"
          "<input type='number' id='ssid' min='0' max='99' style='width:80px' value='" + String(userDmrSsid) + "'></div>";
  html += "<p class='setup-hint'>The ESSID tells your hotspots apart on BrandMeister: 0 = your plain DMR ID, "
          "1-99 adds two digits (e.g. 1234567 + ESSID 1 = 123456701). Each hotspot needs its own.</p>";
  html += "</div>";

  // 2. Radio + where to talk = the active mode (the script fills in the choices)
  html += "<div class='card setup-step'><h3>Your radio</h3>";
  html += "<div class='setup-boards'><b>The radio you talk with:</b><div id='radio-list'></div></div>";
  html += "<div class='setup-boards' style='margin-top:10px'><b>Where you want to talk:</b><div id='net-list'></div></div>";
  html += "<p class='setup-hint' id='mode-hint'></p>";
  html += "</div>";

  // 3. BrandMeister (only for DMR talkgroups)
  // Only BrandMeister and TGIF here (port 62031, personal password); the DMR page has every network
  dmrHostDirRequest();
  int srvCount;
  const BMServer *srvList = dmrServerList(srvCount);
  auto setupNet = [](const BMServer &s) { return !strcmp(s.network, "BrandMeister") || !strcmp(s.network, "TGIF"); };
  bool known = false;
  for (int i = 0; i < srvCount; i++) if (setupNet(srvList[i]) && dmrServer.equalsIgnoreCase(srvList[i].address)) known = true;
  html += "<div class='card setup-step' id='bm-card'><h3>BrandMeister</h3>";
  html += "<div class='metric'><span class='metric-label'>Server:</span><select id='server' onchange='serverChanged()' style='max-width:60%'>";
  for (int i = 0; i < srvCount; i++) {
    if (!setupNet(srvList[i])) continue;
    bool tgif = !strcmp(srvList[i].network, "TGIF");
    html += "<option value='" + setupAttr(srvList[i].address) + "'" + (dmrServer.equalsIgnoreCase(srvList[i].address) ? " selected" : "") +
            ">" + (tgif ? String("TGIF") : setupAttr(srvList[i].name)) + "</option>";
  }
  html += "<option value='custom'" + String(known ? "" : " selected") + ">Other server...</option></select></div>";
  html += "<div class='metric' id='custom-row' style='display:" + String(known ? "none" : "flex") + "'>"
          "<span class='metric-label'>Address:</span><input type='text' id='server-custom' value='" +
          (known ? String("") : setupAttr(dmrServer)) + "'></div>";
  html += "<div class='metric'><span class='metric-label'>Hotspot password:</span>"
          "<input type='password' id='password' autocomplete='new-password' value='" +
          (dmrPassword == DMR_PASSWORD ? String("") : setupAttr(dmrPassword)) + "'></div>";
  html += "<p class='setup-hint'>Pick the master server for your country. The password is the "
          "<b>Hotspot Security</b> password from your BrandMeister SelfCare profile.</p>";
  html += "</div>";

  // 4. Radio + board
  char freq[16];
  snprintf(freq, sizeof(freq), "%.4f", dmrRxFreq / 1000000.0);
  int presetNow = currentPinPreset(mmdvmRxPin, mmdvmTxPin, mmdvmBootPin, mmdvmResetPin, mmdvmWakeupPin);
  html += "<div class='card setup-step'><h3>Radio &amp; board</h3>";
  html += "<div class='metric'><span class='metric-label'>Frequency (MHz):</span>"
          "<input type='text' id='freq' inputmode='decimal' style='width:140px' value='" + String(freq) + "'></div>";
  html += "<div class='metric' id='cc-row'><span class='metric-label'>Colour code:</span>"
          "<input type='number' id='cc' min='1' max='15' style='width:80px' value='" + String(dmrColorCode) + "'></div>";
  html += "<div class='metric' id='ran-row' style='display:none'><span class='metric-label'>RAN (0-63):</span>"
          "<input type='number' id='ran' min='0' max='63' style='width:80px' value='" + String(nxdnLink.s.code & 0x3F) + "'></div>";
  char nac[8];
  snprintf(nac, sizeof(nac), "%03X", (unsigned)(p25Link.s.code & 0xFFF));
  html += "<div class='metric' id='nac-row' style='display:none'><span class='metric-label'>NAC (hex):</span>"
          "<input type='text' id='nac' maxlength='3' style='width:80px;text-transform:uppercase' value='" + String(nac) + "'></div>";
  html += "<p class='setup-hint'>Simplex: receive and transmit on this frequency. Program the same frequency in your "
          "radio<span id='code-hint'></span>. Use a free hotspot frequency allowed in your country.</p>";
  html += "<div class='setup-boards' style='margin-top:12px'><b>Your board:</b>";
  // All boards are listed; the ones this firmware build cannot drive (TFT build vs ETH-Elite build) are
  // greyed out with a pointer to the web flasher, until one firmware handles every board.
  bool anyPreset = false;
  for (int i = 0; i < PIN_PRESET_COUNT; i++) {
    if (PIN_PRESETS[i].tft != (bool)BOARD_HAS_TFT) {
      html += "<label style='opacity:0.45;cursor:default'><input type='radio' name='board' disabled> " +
              String(PIN_PRESETS[i].name) + "<br><span class='setup-hint' style='margin-left:24px'>needs the " +
              String(PIN_PRESETS[i].tft ? "TFT" : "ETH-Elite") + " firmware: install it with the "
              "<a href='https://javastraat.github.io/esp32_mmdvm_hotspot/' target='_blank' style='color:var(--link-color)'>"
              "web flasher</a></span></label>";
      continue;
    }
    bool sel = (presetNow == i) || (presetNow < 0 && !anyPreset);
    anyPreset = true;
    html += "<label><input type='radio' name='board' value='" + String(i) + "'" + (sel ? " checked" : "") + "> " +
            String(PIN_PRESETS[i].name) + "</label>";
  }
  if (presetNow < 0)
    html += "<label><input type='radio' name='board' value='-1'> Keep my own pin settings (Modem Settings)</label>";
  html += "</div>";
  if (BOARD_HAS_TFT)
    html += "<p class='setup-hint'>The commercial 1.9\" board needs its own preset: modem wakeup on GPIO 15, "
            "screen turned around and the rotary knob.</p>";
  html += "</div>";

  // 5. Location (optional)
  html += "<div class='card setup-step'><h3>Location &amp; time</h3>";
  html += "<div class='metric'><span class='metric-label'>Time zone:</span><select id='tz' style='max-width:60%'>" +
          timeZoneOptions(ntpTimezone) + "</select></div>";
  html += "<p class='setup-hint' id='tz-hint'>For the clock on the display and in the call lists. Summer time switches by itself.</p>";
  html += "<div class='metric'><span class='metric-label'>Latitude:</span><input type='text' id='lat' inputmode='decimal' "
          "style='width:140px' placeholder='e.g. 51.5000' value='" + (hotspotLatitude.toFloat() == 0 ? String("") : setupAttr(hotspotLatitude)) + "'></div>";
  html += "<div class='metric'><span class='metric-label'>Longitude:</span><input type='text' id='lon' inputmode='decimal' "
          "style='width:140px' placeholder='e.g. -0.1200' value='" + (hotspotLongitude.toFloat() == 0 ? String("") : setupAttr(hotspotLongitude)) + "'></div>";
  html += "<div class='metric'><span class='metric-label'>Place:</span><input type='text' id='loc' maxlength='40' "
          "style='width:140px' value='" + setupAttr(hotspotLocation) + "'></div>";
  html += "<p class='setup-hint'>Position (optional): used for the world map on the display and sent to BrandMeister. "
          "A rough position (your town) is enough.</p>";
  html += "</div>";

  html += "</div>"; // admin-grid

  html += "<div class='action-buttons-vertical' style='max-width:420px;margin:20px auto'>"
          "<button class='btn btn-success' id='save-btn' onclick='saveSetup()'>Save &amp; Reboot</button></div>";
  html += "<p id='setup-msg' style='text-align:center'></p>";
  html += "</div>"; // container

  html += String("<script>var WIFI_STEP=") + (wifiStep ? "true" : "false") + ";var NET_UP=" + (netUp ? "true" : "false") +
          ";var MDNS='" + setupAttr(mdnsHostname) + "';</script>";
  html += String("<script>var FRESH=") + (fresh ? "true" : "false") + ";var CUR_MODE='" +
          (fresh ? "dmr" : mmdvmModeKey(mmdvmActiveMode)) + "';var IMPL=[";
  for (uint8_t m = 1; m < MMDVM_MODE_COUNT; m++)
    if (mmdvmModeImplemented(m)) html += String("'") + mmdvmModeKey(m) + "',";
  html += "];</script>";
  html += R"JS(<script>
function $(id){return document.getElementById(id);}
// Fresh hotspot: preselect the browser's time zone
(function(){
  if (!FRESH) return;
  try {
    var z = Intl.DateTimeFormat().resolvedOptions().timeZone; if (!z) return;
    var opts = $('tz').options;
    for (var i = 0; i < opts.length; i++) {
      if ((' ' + (opts[i].getAttribute('data-iana') || '') + ' ').indexOf(' ' + z + ' ') >= 0) {
        opts[i].selected = true; $('tz-hint').textContent = 'Taken from your browser (' + z + '). Summer time switches by itself.'; return;
      }
    }
  } catch (e) {}
})();
// Radio + where to talk -> mode key (the voice codec must match: no vocoder on the hotspot)
var RADIOS=[['dmr','DMR radio'],['yaesu','Yaesu C4FM radio'],['nxdn','NXDN radio (Kenwood NXDN, Icom IDAS)'],
  ['p25','P25 radio'],['dstar','D-Star radio (Icom)'],['m17','M17 radio']];
var NETS=[['dmr','DMR talkgroups (BrandMeister / TGIF)'],['ysf','YSF reflector / FCS room'],['nxdn','NXDN reflector'],
  ['p25','P25 reflector'],['dstar','D-Star reflector (XLX / DCS / REF)'],['m17','M17 reflector']];
var XM={dmr:{dmr:'dmr',ysf:'dmr2ysf',nxdn:'dmr2nxdn'},yaesu:{dmr:'ysf2dmr',ysf:'ysf',nxdn:'ysf2nxdn',p25:'ysf2p25'},
  nxdn:{dmr:'nxdn2dmr',ysf:'nxdn2ysf',nxdn:'nxdn'},p25:{ysf:'p252ysf',p25:'p25'},dstar:{dstar:'dstar'},m17:{m17:'m17'}};
var HOME={dmr:'dmr',yaesu:'ysf',nxdn:'nxdn',p25:'p25',dstar:'dstar',m17:'m17'};
var HINT={dmr:'', ysf:'Your Yaesu can talk in DN or VW.',
  ysf2dmr:'Cross mode C4FM &gt; DMR: set your Yaesu to <b>DN</b> (digital narrow).',
  ysf2nxdn:'Cross mode C4FM &gt; NXDN: set your Yaesu to <b>DN</b> (digital narrow).',
  ysf2p25:'Cross mode C4FM &gt; P25: set your Yaesu to <b>VW</b> (voice wide / FR).',
  dmr2ysf:'Cross mode DMR &gt; YSF: only callers in DN can be heard.',
  dmr2nxdn:'Cross mode DMR &gt; NXDN.', nxdn2dmr:'Cross mode NXDN &gt; DMR.',
  nxdn2ysf:'Cross mode NXDN &gt; YSF: only callers in DN can be heard.',
  p252ysf:'Cross mode P25 &gt; YSF: only callers in VW can be heard.', nxdn:'', p25:'', dstar:'', m17:''};
var DMRNET={dmr:1,ysf2dmr:1,nxdn2dmr:1};
var NAME={dmr:'DMR',ysf:'YSF',nxdn:'NXDN',p25:'P25',dstar:'D-Star',m17:'M17',ysf2dmr:'C4FM &gt; DMR',dmr2ysf:'DMR &gt; YSF',
  nxdn2dmr:'NXDN &gt; DMR',dmr2nxdn:'DMR &gt; NXDN',ysf2nxdn:'C4FM &gt; NXDN',nxdn2ysf:'NXDN &gt; YSF',ysf2p25:'C4FM &gt; P25',p252ysf:'P25 &gt; YSF'};
function impl(k){ return IMPL.indexOf(k) >= 0; }
function radioVal(){ var r = document.querySelector('input[name=radio]:checked'); return r ? r.value : 'dmr'; }
function netVal(){ var r = document.querySelector('input[name=net]:checked'); return r ? r.value : ''; }
function modeKey(){ var m = (XM[radioVal()] || {})[netVal()]; return m && impl(m) ? m : ''; }
function drawRadios(){
  var cur = 'dmr', net = 'dmr';
  for (var r in XM) for (var n in XM[r]) if (XM[r][n] == CUR_MODE) { cur = r; net = n; }
  var h = '';
  RADIOS.forEach(function(x){ var ok = false; for (var n in XM[x[0]]) if (impl(XM[x[0]][n])) ok = true;
    h += "<label" + (ok ? '' : " style='opacity:0.45;cursor:default'") + "><input type='radio' name='radio' value='" + x[0] + "'" +
      (x[0] == cur ? ' checked' : '') + (ok ? '' : ' disabled') + " onchange='radioChanged()'> " + x[1] + "</label>"; });
  $('radio-list').innerHTML = h;
  drawNets(net);
}
function drawNets(pick){
  var xm = XM[radioVal()] || {}, h = '';
  if (!xm[pick] || !impl(xm[pick])) pick = HOME[radioVal()];
  NETS.forEach(function(x){ var m = xm[x[0]], ok = m && impl(m);
    h += "<label" + (ok ? '' : " style='opacity:0.45;cursor:default'") + "><input type='radio' name='net' value='" + x[0] + "'" +
      (ok && x[0] == pick ? ' checked' : '') + (ok ? '' : ' disabled') + " onchange='modeChanged()'> " + x[1] +
      (ok ? " <span class='setup-hint'>(" + NAME[m] + ")</span>" : (m ? " <span class='setup-hint'>(not in this firmware)</span>" :
        " <span class='setup-hint'>(other voice codec: needs a vocoder)</span>")) + "</label>"; });
  $('net-list').innerHTML = h;
  modeChanged();
}
function radioChanged(){ drawNets(netVal()); }
function modeChanged(){
  var m = modeKey(), r = radioVal();
  $('mode-hint').innerHTML = m ? 'Active mode after the reboot: <b>' + NAME[m] + '</b>. ' + (HINT[m] || '') +
    (DMRNET[m] ? '' : ' After the reboot this page takes you to the ' + NAME[m] + ' page to pick a reflector.') : '';
  $('bm-card').style.display = DMRNET[m] ? '' : 'none';
  $('cc-row').style.display = r == 'dmr' ? 'flex' : 'none';
  $('ran-row').style.display = r == 'nxdn' ? 'flex' : 'none';
  $('nac-row').style.display = r == 'p25' ? 'flex' : 'none';
  $('code-hint').textContent = r == 'dmr' ? ' and this colour code' : r == 'nxdn' ? ' and this RAN' : r == 'p25' ? ' and this NAC' : '';
}
drawRadios();
function serverChanged(){ $('custom-row').style.display = $('server').value=='custom' ? 'flex' : 'none'; }
function lookupId(){
  var cs = $('callsign').value.trim().toUpperCase(); var box = $('setup-ids');
  if (cs.length < 3) { box.innerHTML = "<span class='setup-err'>Enter your callsign first.</span>"; return; }
  box.textContent = 'Looking up ' + cs + '...';
  fetch('/api/setup/lookup?callsign=' + encodeURIComponent(cs)).then(function(r){ return r.json(); }).then(function(j){
    if (j.error) { box.innerHTML = "<span class='setup-err'>" + j.error + "</span>"; return; }
    if (!j.results.length) { box.innerHTML = "<span class='setup-err'>No DMR ID found for " + cs + ". Request one at radioid.net.</span>"; return; }
    if (j.results.length == 1) { pickId(j.results[0].id, j.results[0].name); return; }
    box.innerHTML = 'Several IDs found, pick yours:<br>';
    j.results.forEach(function(r){ var b = document.createElement('button'); b.className = 'btn btn-secondary';
      b.textContent = r.id + (r.name ? ' (' + r.name + ')' : ''); b.onclick = function(){ pickId(r.id, r.name); }; box.appendChild(b); });
  }).catch(function(){ box.innerHTML = "<span class='setup-err'>Lookup failed (no internet?). Type your DMR ID below.</span>"; });
}
function pickId(id, name){ $('dmrid').value = id; $('setup-ids').innerHTML = "<span class='setup-ok'>DMR ID " + id + (name ? ' - ' + name : '') + "</span>"; }
// Wi-Fi step (setup access point only): scan, pick a network, type its password
function escHtml(t){ var d = document.createElement('div'); d.textContent = t; return d.innerHTML; }
function wifiScan(){
  var box = $('wifi-list'); box.textContent = 'Searching... (a few seconds)';
  fetch('/api/setup/wifiscan', {cache:'no-store'}).then(function(r){ return r.json(); }).then(function(j){
    var seen = {}, nets = j.networks.filter(function(n){ if (!n.ssid || seen[n.ssid]) return false; seen[n.ssid] = 1; return true; });
    nets.sort(function(a, b){ return b.rssi - a.rssi; });
    if (!nets.length) { box.innerHTML = "<span class='setup-err'>No networks found. Type the name below.</span>"; return; }
    box.innerHTML = '';
    nets.forEach(function(n){
      var l = document.createElement('label'), r = document.createElement('input');
      r.type = 'radio'; r.name = 'wifinet';
      r.onchange = function(){ $('wifi-ssid').value = n.ssid; $('wifi-pass').value = ''; if (n.encryption != 'Open') $('wifi-pass').focus(); };
      l.appendChild(r);
      l.insertAdjacentHTML('beforeend', ' ' + escHtml(n.ssid) + " <span class='setup-hint'>(" + n.rssi + ' dBm' +
        (n.encryption == 'Open' ? ', open' : '') + ')</span>');
      box.appendChild(l);
    });
  }).catch(function(){ box.innerHTML = "<span class='setup-err'>Search failed. Try again, or type the name below.</span>"; });
}
function saveSetup(){
  var msg = $('setup-msg'); function err(t){ msg.innerHTML = "<span class='setup-err'>" + t + "</span>"; }
  var wSsid = WIFI_STEP ? $('wifi-ssid').value : '', wPass = WIFI_STEP ? $('wifi-pass').value : '';
  if (WIFI_STEP && wPass.length > 0 && wPass.length < 8) return err('The Wi-Fi password must be at least 8 characters.');
  if (WIFI_STEP && !wSsid && !NET_UP && !saveSetup.warned) {   // no confirm(): the phone's captive portal window may not show it
    saveSetup.warned = true;
    return err('No Wi-Fi network given: after the reboot the hotspot comes back as the setup Wi-Fi. Press Save again to save anyway.');
  }
  var cs = $('callsign').value.trim().toUpperCase();
  var id = parseInt($('dmrid').value), ssid = parseInt($('ssid').value), cc = parseInt($('cc').value);
  var freq = parseFloat($('freq').value.replace(',', '.'));
  var server = $('server').value == 'custom' ? $('server-custom').value.trim() : $('server').value;
  var board = document.querySelector('input[name=board]:checked');
  var mode = modeKey(), ran = parseInt($('ran').value), nac = $('nac').value.trim().toUpperCase();
  if (!/^[A-Z0-9]{3,10}$/.test(cs)) return err('Enter a valid callsign (3-10 letters/digits).');
  if (!(id >= 1 && id <= 9999999)) return err('Enter your DMR ID (up to 7 digits).');
  if (!(ssid >= 0 && ssid <= 99)) return err('ESSID must be 0-99.');
  if (!mode) return err('Pick your radio and where you want to talk.');
  if (DMRNET[mode] && !server) return err('Choose a BrandMeister server.');
  if (DMRNET[mode] && !$('password').value) return err('Enter your BrandMeister hotspot password.');
  if (!(freq >= 100 && freq <= 1000)) return err('Enter the frequency in MHz, e.g. 434.0000.');
  if (!(cc >= 1 && cc <= 15)) return err('Colour code must be 1-15.');
  if (!(ran >= 0 && ran <= 63)) return err('RAN must be 0-63.');
  if (!/^[0-9A-F]{1,3}$/.test(nac)) return err('NAC is 3 hex digits (000-FFF).');
  var body = 'callsign=' + encodeURIComponent(cs) + '&dmrid=' + id + '&ssid=' + ssid +
    '&server=' + encodeURIComponent(server) + '&password=' + encodeURIComponent($('password').value) +
    '&freq=' + Math.round(freq * 1000000) + '&cc=' + cc + '&board=' + (board ? board.value : -1) +
    '&lat=' + encodeURIComponent($('lat').value.trim().replace(',', '.')) +
    '&lon=' + encodeURIComponent($('lon').value.trim().replace(',', '.')) + '&loc=' + encodeURIComponent($('loc').value.trim()) +
    '&tz=' + encodeURIComponent($('tz').value) + '&mode=' + mode + '&ran=' + ran + '&nac=' + nac +
    '&wifi_ssid=' + encodeURIComponent(wSsid) + '&wifi_pass=' + encodeURIComponent(wPass);
  var next = DMRNET[mode] ? '/' : '/mode-' + mode;
  $('save-btn').disabled = true; msg.textContent = 'Saving...';
  fetch('/api/setup', {method:'POST', headers:{'Content-Type':'application/x-www-form-urlencoded'}, body: body})
    .then(function(r){ return r.text().then(function(t){ return {ok: r.ok, t: t}; }); })
    .then(function(res){
      if (!res.ok) { $('save-btn').disabled = false; return err(res.t); }
      if (wSsid) {   // the hotspot leaves the setup Wi-Fi this phone is on: no use waiting for it here
        var url = 'http://' + MDNS + '.local' + next;
        msg.innerHTML = "<span class='setup-ok'>" + escHtml(res.t) + "</span><br>The hotspot restarts and joins <b>" + escHtml(wSsid) +
          "</b>. Connect this phone to that network too (switch your phone's hotspot back on if that is the one), then open<br>" +
          "<a href='" + url + "'>" + escHtml(url) + "</a><br>or the IP address the hotspot's display shows.";
        return;
      }
      msg.innerHTML = "<span class='setup-ok'>" + res.t + "</span><br>The hotspot restarts, this page reloads in about 20 seconds...";
      setTimeout(function wait(){ fetch('/', {cache:'no-store'}).then(function(){ location.href = next; })
        .catch(function(){ setTimeout(wait, 3000); }); }, 15000);
    }).catch(function(){ $('save-btn').disabled = false; err('Could not reach the hotspot.'); });
}
</script>)JS";
  html += "</body></html>";
  return html;
}

#endif // WEB_SYSTEM_SETUP_H
