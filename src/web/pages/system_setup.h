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
 * DMR ID + ESSID, BrandMeister server + password, frequency + colour code, board preset (modem
 * pins, screen rotation, encoder) and an optional location. One Save, then a reboot.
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
#include "include/config.h"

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
          ".setup-hint{font-size:0.85em;color:#888;margin:6px 0 0}"
          ".setup-ok{color:#4caf50}.setup-err{color:#e57373}"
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
            "this hotspot is already set up. Save &amp; Reboot switches DMR to BrandMeister, uses one frequency "
            "for receive and transmit (simplex) and applies the board preset you pick.";
    if (dmrServerEspNow)
      html += "<br><b>DMR now comes from the ESP-NOW relay</b>: saving here switches it back to BrandMeister.";
    if (dmrRxFreq != dmrTxFreq)
      html += "<br><b>Receive and transmit frequency differ now</b>: saving here sets both to one frequency.";
    html += "</div>";
  }
  if (fresh && webUsername == WEB_USERNAME && webPassword == WEB_PASSWORD)
    html += "<p class='setup-hint'>The other pages ask for the web login <b>" WEB_USERNAME "</b> / <b>" WEB_PASSWORD
            "</b> until you change it under Admin.</p>";
  html += "<div class='admin-grid'>";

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

  // 2. BrandMeister
  // Only BrandMeister and TGIF here (port 62031, personal password); the DMR page has every network
  dmrHostDirRequest();
  int srvCount;
  const BMServer *srvList = dmrServerList(srvCount);
  auto setupNet = [](const BMServer &s) { return !strcmp(s.network, "BrandMeister") || !strcmp(s.network, "TGIF"); };
  bool known = false;
  for (int i = 0; i < srvCount; i++) if (setupNet(srvList[i]) && dmrServer.equalsIgnoreCase(srvList[i].address)) known = true;
  html += "<div class='card setup-step'><h3>BrandMeister</h3>";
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

  // 3. Radio + board
  char freq[16];
  snprintf(freq, sizeof(freq), "%.4f", dmrRxFreq / 1000000.0);
  int presetNow = currentPinPreset(mmdvmRxPin, mmdvmTxPin, mmdvmBootPin, mmdvmResetPin, mmdvmWakeupPin);
  html += "<div class='card setup-step'><h3>Radio &amp; board</h3>";
  html += "<div class='metric'><span class='metric-label'>Frequency (MHz):</span>"
          "<input type='text' id='freq' inputmode='decimal' style='width:140px' value='" + String(freq) + "'></div>";
  html += "<div class='metric'><span class='metric-label'>Colour code:</span>"
          "<input type='number' id='cc' min='1' max='15' style='width:80px' value='" + String(dmrColorCode) + "'></div>";
  html += "<p class='setup-hint'>Simplex: receive and transmit on this frequency. Program the same frequency and "
          "colour code in your radio. Use a free hotspot frequency allowed in your country.</p>";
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

  // 4. Location (optional)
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

  html += String("<script>var FRESH=") + (fresh ? "true" : "false") + ";</script>";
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
function saveSetup(){
  var msg = $('setup-msg'); function err(t){ msg.innerHTML = "<span class='setup-err'>" + t + "</span>"; }
  var cs = $('callsign').value.trim().toUpperCase();
  var id = parseInt($('dmrid').value), ssid = parseInt($('ssid').value), cc = parseInt($('cc').value);
  var freq = parseFloat($('freq').value.replace(',', '.'));
  var server = $('server').value == 'custom' ? $('server-custom').value.trim() : $('server').value;
  var board = document.querySelector('input[name=board]:checked');
  if (!/^[A-Z0-9]{3,10}$/.test(cs)) return err('Enter a valid callsign (3-10 letters/digits).');
  if (!(id >= 1 && id <= 9999999)) return err('Enter your DMR ID (up to 7 digits).');
  if (!(ssid >= 0 && ssid <= 99)) return err('ESSID must be 0-99.');
  if (!server) return err('Choose a BrandMeister server.');
  if (!$('password').value) return err('Enter your BrandMeister hotspot password.');
  if (!(freq >= 100 && freq <= 1000)) return err('Enter the frequency in MHz, e.g. 434.0000.');
  if (!(cc >= 1 && cc <= 15)) return err('Colour code must be 1-15.');
  var body = 'callsign=' + encodeURIComponent(cs) + '&dmrid=' + id + '&ssid=' + ssid +
    '&server=' + encodeURIComponent(server) + '&password=' + encodeURIComponent($('password').value) +
    '&freq=' + Math.round(freq * 1000000) + '&cc=' + cc + '&board=' + (board ? board.value : -1) +
    '&lat=' + encodeURIComponent($('lat').value.trim().replace(',', '.')) +
    '&lon=' + encodeURIComponent($('lon').value.trim().replace(',', '.')) + '&loc=' + encodeURIComponent($('loc').value.trim()) +
    '&tz=' + encodeURIComponent($('tz').value);
  $('save-btn').disabled = true; msg.textContent = 'Saving...';
  fetch('/api/setup', {method:'POST', headers:{'Content-Type':'application/x-www-form-urlencoded'}, body: body})
    .then(function(r){ return r.text().then(function(t){ return {ok: r.ok, t: t}; }); })
    .then(function(res){
      if (!res.ok) { $('save-btn').disabled = false; return err(res.t); }
      msg.innerHTML = "<span class='setup-ok'>" + res.t + "</span><br>The hotspot restarts, this page reloads in about 20 seconds...";
      setTimeout(function wait(){ fetch('/', {cache:'no-store'}).then(function(){ location.href = '/'; })
        .catch(function(){ setTimeout(wait, 3000); }); }, 15000);
    }).catch(function(){ $('save-btn').disabled = false; err('Could not reach the hotspot.'); });
}
</script>)JS";
  html += "</body></html>";
  return html;
}

#endif // WEB_SYSTEM_SETUP_H
