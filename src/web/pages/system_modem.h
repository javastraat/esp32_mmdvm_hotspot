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
 * MMDVM Modem Settings Page
 * Configure RF frequencies, modem serial pins/baudrate, and CW ID.
 * Station identity and hotspot location → /system-hotspot
 */

#ifndef WEB_SYSTEM_MODEM_H
#define WEB_SYSTEM_MODEM_H

#include <Arduino.h>
#include "src/web/include/html_out.h"
#include "src/web/include/styles.h"
#include "src/web/include/navigation.h"
#include "src/web/include/utils.h"
#include "src/web/include/board_presets.h"
#include "src/boards/board.h"
#include "src/system/system_modem.h"      // modemLed
#include "src/system/system_firmware.h"   // modemFwLights

extern String userCallsign;
extern uint32_t dmrRxFreq;
extern uint32_t dmrTxFreq;
extern uint8_t dmrColorCode;
extern uint8_t dmrRfPower;
extern bool cwidEnabled;
extern uint8_t cwidIntervalMin;
extern bool cwidAtBoot;
extern bool mmdvmDebug;
extern int32_t mmdvmRxOffset;
extern int32_t mmdvmTxOffset;
extern int mmdvmTxLevel;
extern int mmdvmRxPin;
extern int mmdvmTxPin;
extern int mmdvmBootPin;
extern int mmdvmResetPin;
extern int mmdvmWakeupPin;
extern int mmdvmBaudrate;

extern uint16_t rfTotSeconds;

String getSystemModemPageHTML()
{
  HtmlOut html;
  html.reserve(44000);
  html = "<!DOCTYPE html><html lang='en'><head>";
  html += "<meta charset='UTF-8'>";
  html += "<meta name='viewport' content='width=device-width, initial-scale=1.0'>";
  html += "<title>Modem Settings</title>";
  html += getSharedStyles();
  html += "</head><body>";
  html += getNavigation("system-modem");

  html += "<div class='container'>";
  html += "<h1>Modem Settings</h1>";
  html += "<p>Configure MMDVM modem RF, serial hardware, and CW ID. For station identity see <a href='/system-hotspot' style='color:var(--link-color);'>Hotspot Config</a>.</p>";

  html += "<div class='admin-grid'>";

  // Card 1: RF Settings
  html += "<div class='card'>";
  html += "<h3>RF Settings</h3>";
  html += "<div class='metric' style='position:relative;'>";
  html += "<span class='metric-label'>RX Freq (Hz):</span>";
  html += "<input type='text' id='rx-freq' value='" + String(dmrRxFreq) + "' inputmode='numeric' style='width:120px;padding-right:8px;'>";
  html += "</div>";
  html += "<div class='metric' style='position:relative;'>";
  html += "<span class='metric-label'>TX Freq (Hz):</span>";
  html += "<input type='text' id='tx-freq' value='" + String(dmrTxFreq) + "' inputmode='numeric' style='width:120px;padding-right:8px;'>";
  html += "</div>";
  html += "<div class='metric' style='position:relative;'>";
  html += "<span class='metric-label'>Color Code (0-15):</span>";
  html += "<input type='text' id='color-code' value='" + String(dmrColorCode) + "' style='width:120px;padding-right:8px;'>";
  html += "</div>";
  html += "<div class='metric' style='position:relative;'>";
  html += "<span class='metric-label'>RF Power (0-255):</span>";
  html += "<input type='text' id='rf-power' value='" + String(dmrRfPower) + "' style='width:120px;padding-right:8px;'>";
  html += "</div>";
  html += "<div class='metric' style='position:relative;'>";
  html += "<span class='metric-label'>RX correction (Hz):</span>";
  html += "<input type='text' id='rx-offset' value='" + String(mmdvmRxOffset) + "' inputmode='numeric' style='width:120px;padding-right:8px;'>";
  html += "</div>";
  html += "<div class='metric' style='position:relative;'>";
  html += "<span class='metric-label'>TX correction (Hz):</span>";
  html += "<input type='text' id='tx-offset' value='" + String(mmdvmTxOffset) + "' inputmode='numeric' style='width:120px;padding-right:8px;'>";
  html += "</div>";
  html += "<div class='metric' style='position:relative;'>";
  html += "<span class='metric-label'>TX level (1-255):</span>";
  html += "<input type='text' id='tx-level' value='" + String(mmdvmTxLevel) + "' inputmode='numeric' maxlength='3' style='width:120px;padding-right:8px;'>";
  html += "</div>";
  html += "<div class='metric' style='position:relative;'>";
  html += "<span class='metric-label' id='tx-level-state' style='font-size:0.85em;'>TX level without a reboot:</span>";
  html += "<button class='btn btn-primary' id='tx-level-btn' onclick='applyTxLevel()'>Apply now</button>";
  html += "</div>";
  html += "<div class='metric' style='position:relative;'>";
  html += "<span class='metric-label'>TX time limit (s):</span>";
  html += "<input type='text' id='rf-tot' value='" + String(rfTotSeconds) + "' inputmode='numeric' style='width:120px;padding-right:8px;'>";
  html += "</div>";
  html += "<p style='font-size:0.85em;color:var(--text-muted);margin-top:10px;'>Frequency in Hz (e.g. 434000000 for 434 MHz). Color Code typically 1. ";
  html += "RX/TX correction: small offset in Hz (e.g. -150) added to what is sent to the modem, for a modem that is slightly off frequency. Normally 0. On TFT boards, <b>Radio &gt; Calibrate</b> in the knob menu (DMR) finds it by the bit error rate of your own calls.</p>";
  html += "<p style='font-size:0.85em;color:var(--text-muted);'>TX level: how strongly the modem modulates (deviation), not the power. " + String(MMDVM_TX_LEVEL) + " is normal. "
          "If your radio decodes the hotspot badly, change it in steps of about 5 and listen again; much higher or lower makes it worse. "
          "<b>Apply now</b> saves only this field and uses it at once, or after the current transmission. "
          "A mode with its own TX level on its page keeps that one.</p>";
  html += "<p style='font-size:0.85em;color:var(--text-muted);'>TX time limit: a transmission from your radio longer than this stops going to the network until you release PTT, in every mode, so a stuck PTT does not block the talkgroup. 0 turns it off, default 180.</p>";
  html += "<div class='action-buttons-vertical' style='margin-top:15px;'>";
  html += "<button class='btn btn-success' onclick='saveRfSettings()'>Save</button>";
  html += "<button class='btn btn-danger' onclick='resetRfSettings()'>Reset to Default</button>";
  html += "</div>";
  html += "</div>";

  // Card 2: Modem Settings
  html += "<div class='card'>";
  html += "<h3>Modem Settings</h3>";
  html += "<div class='metric' style='position:relative;'>";
  html += "<span class='metric-label'>Serial Baudrate:</span>";
  html += "<input type='text' id='mmdvm-baudrate' value='" + String(mmdvmBaudrate) + "' style='width:120px;padding-right:8px;'>";
  html += "</div>";
  html += "<div class='metric'>";
  html += "<span class='metric-label'>Modem debug log:</span>";
  html += "<label class='switch'><input type='checkbox' id='mmdvm-debug'" + String(mmdvmDebug ? " checked" : "") + "><span class='slider'></span></label>";
  html += "</div>";
  // Board presets: fill in the modem pins for a known board (then Save). Values: RX, TX, BOOT0, RESET, WAKEUP.
  {
    // Shared with the setup wizard: src/web/include/board_presets.h
    int match = currentPinPreset(mmdvmRxPin, mmdvmTxPin, mmdvmBootPin, mmdvmResetPin, mmdvmWakeupPin);
    html += "<div class='metric'>";
    html += "<span class='metric-label'>Board preset:</span>";
    html += "<select id='mmdvm-preset' onchange='applyModemPreset(this)' style='max-width:60%;'>";
    html += "<option value=''" + String(match < 0 ? " selected" : "") + ">Custom</option>";
    for (int i = 0; i < PIN_PRESET_COUNT; i++) {
      const PinPreset &p = PIN_PRESETS[i];
      // Presets for the other firmware build (TFT vs ETH-Elite) are shown but cannot be picked
      bool otherBuild = p.tft != (bool)BOARD_HAS_TFT;
      html += "<option value='" + String(p.rx) + "," + String(p.tx) + "," + String(p.boot) + "," + String(p.reset) + "," +
              String(p.wakeup) + "," + String(p.flip) + "," + String(p.encA) + "," + String(p.encB) + "'" +
              (match == i ? " selected" : "") + (otherBuild ? " disabled" : "") + ">" + p.name +
              (otherBuild ? String(" (needs the ") + (p.tft ? "TFT" : "ETH-Elite") + " firmware)" : String("")) + "</option>";
    }
    html += "</select>";
    html += "</div>";
    html += "<p style='font-size:0.8em;color:var(--text-muted);margin:4px 0 0;'>Pick your board and press Save. "
            "The commercial 1.9\" board uses GPIO 15 as modem wakeup (on a LilyGO T-Display-S3 that pin powers the display).</p>";
  }
  html += "<details style='margin-top:10px;'>";
  html += "<summary style='cursor:pointer;color:var(--link-color);font-size:0.9em;'>Advanced Pin Configuration</summary>";
  html += "<div style='margin-top:8px;'>";
  html += "<div class='metric' style='position:relative;'>";
  html += "<span class='metric-label'>MMDVM RX Pin:</span>";
  html += "<input type='text' id='mmdvm-rx-pin' value='" + String(mmdvmRxPin) + "' style='width:120px;padding-right:8px;'>";
  html += "</div>";
  html += "<div class='metric' style='position:relative;'>";
  html += "<span class='metric-label'>MMDVM TX Pin:</span>";
  html += "<input type='text' id='mmdvm-tx-pin' value='" + String(mmdvmTxPin) + "' style='width:120px;padding-right:8px;'>";
  html += "</div>";
  html += "<div class='metric' style='position:relative;'>";
  html += "<span class='metric-label'>MMDVM BOOT Pin:</span>";
  html += "<input type='text' id='mmdvm-boot-pin' value='" + String(mmdvmBootPin) + "' style='width:120px;padding-right:8px;'>";
  html += "</div>";
  html += "<div class='metric' style='position:relative;'>";
  html += "<span class='metric-label'>MMDVM RESET Pin:</span>";
  html += "<input type='text' id='mmdvm-reset-pin' value='" + String(mmdvmResetPin) + "' style='width:120px;padding-right:8px;'>";
  html += "</div>";
  html += "<div class='metric' style='position:relative;'>";
  html += "<span class='metric-label'>MMDVM WAKEUP Pin:</span>";
  html += "<input type='text' id='mmdvm-wakeup-pin' value='" + String(mmdvmWakeupPin) + "' style='width:120px;padding-right:8px;'>";
  html += "</div>";
  html += "</div>";
  html += "</details>";
  html += "<p style='font-size:0.85em;color:var(--text-muted);margin-top:10px;'>Configure MMDVM modem serial pins and baudrate.</p>";
  html += "<div class='action-buttons-vertical' style='margin-top:15px;'>";
  html += "<button class='btn btn-success' onclick='saveModemSettings()'>Save</button>";
  html += "<button class='btn btn-danger' onclick='resetModemSettings()'>Reset to Default</button>";
  html += "</div>";
  html += "</div>";

  // Card 3: Modem LED, live: its own button, no Save and no reboot
  {
    static const char *const ledNames[MLED_COUNT] = {"As the modem firmware", "Blinking", "Short blink every 20 s", "Always on", "Always off"};
    const String off = modemFwLights ? "" : " disabled";
    html += "<div class='card'>";
    html += "<h3>Modem LED</h3>";
    html += "<div class='metric'>";
    html += "<span class='metric-label'>Service LED:</span>";
    html += "<select id='modem-led' style='max-width:60%;'" + off + ">";
    for (uint8_t i = 0; i < MLED_COUNT; i++)
      html += "<option value='" + String(i) + "'" + (modemLed == i ? " selected" : "") + ">" + ledNames[i] + "</option>";
    html += "</select>";
    html += "</div>";
    html += "<p id='modem-led-state' style='font-size:0.85em;color:var(--text-muted);margin-top:10px;'>" +
            String(modemFwLights ? "The LED on the modem that blinks all the time. Apply now saves the choice and uses it at once, no reboot needed."
                                 : "The LED on the modem that blinks all the time. To choose this, the modem needs firmware 1.6.2 or newer.") + "</p>";
    html += "<div class='action-buttons-vertical' style='margin-top:15px;'>";
    html += "<button class='btn btn-primary' id='modem-led-btn' onclick='applyModemLed()'" + off + ">Apply now</button>";
    html += "</div>";
    html += "</div>";
  }

  // Card 4: CW ID
  html += "<div class='card'>";
  html += "<h3>CW ID</h3>";
  html += "<div class='metric'>";
  html += "<span class='metric-label'>Enable CW ID:</span>";
  html += "<label class='switch'><input type='checkbox' id='cwid-enabled'" + String(cwidEnabled ? " checked" : "") + "><span class='slider'></span></label>";
  html += "</div>";
  html += "<div class='metric' style='position:relative;'>";
  html += "<span class='metric-label'>Interval (min):</span>";
  html += "<input type='number' id='cwid-interval' value='" + String(cwidIntervalMin) + "' min='1' max='60' style='width:120px;padding-right:8px;'>";
  html += "</div>";
  html += "<div class='metric'>";
  html += "<span class='metric-label'>CW ID at startup:</span>";
  html += "<label class='switch'><input type='checkbox' id='cwid-boot'" + String(cwidAtBoot ? " checked" : "") + "><span class='slider'></span></label>";
  html += "</div>";
  html += "<p style='font-size:0.85em;color:var(--text-muted);margin-top:10px;'>";
  html += "Transmits your callsign (<b>" + userCallsign + "</b>) in Morse code at the set interval for regulatory compliance. ";
  html += "Uses the DMR TX frequency, or the POCSAG frequency when POCSAG-only mode is active. ";
  html += "<i>CW ID at startup</i> sends your callsign once when the hotspot starts (only with a callsign set).";
  html += "</p>";
  html += "<div class='action-buttons-vertical' style='margin-top:15px;'>";
  html += "<button class='btn btn-success' onclick='saveCwidSettings()'>Save</button>";
  html += "<button class='btn btn-primary' onclick='testCwid()'>Test Now</button>";
  html += "<button class='btn btn-danger' onclick='resetCwidSettings()'>Reset to Default</button>";
  html += "</div>";
  html += "</div>";

  html += "</div>"; // close admin-grid

  // Save All & Reboot button
  html += "<div class='action-buttons-vertical' style='margin-top:20px;'>";
  html += "<button class='btn btn-success' onclick='saveAllModemSettings()'>Save All &amp; Reboot</button>";
  html += "</div>";
  html += "<div class='info' style='margin-top:20px'>";
  html += "<strong>Note:</strong> Use <b>Save All &amp; Reboot</b> to save all cards at once, or use the individual Save buttons on each card.";
  html += "</div>";

  // JavaScript functions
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

  // TX level, live: POST saves it and asks the modem task to send it, then ask until it is really applied
  html += "function validTxLevel(v) { return /^[0-9]{1,3}$/.test(v) && +v >= 1 && +v <= 255; }\n";
  html += "function txLevelText(d) {\n";
  html += "  if (!d.modem) return 'Saved. The modem does not answer, it gets the level when it starts.';\n";
  html += "  if (d.pending) return 'Saved, waiting for the end of the transmission...';\n";
  html += "  if (!d.ack) return 'Saved, but the modem did not confirm it. Try Apply now again.';\n";
  html += "  if (d.mode_own) return 'Applied: ' + d.level + '. But ' + d.mode + ' has its own TX level (' + d.mode_level + ') on its page.';\n";
  html += "  return 'Applied: ' + d.level;\n";
  html += "}\n";
  html += "function applyTxLevel() {\n";
  html += "  var v = document.getElementById('tx-level').value.trim(), st = document.getElementById('tx-level-state'), b = document.getElementById('tx-level-btn');\n";
  html += "  if (!validTxLevel(v)) { showAlert('TX level must be 1-255'); return; }\n";
  html += "  b.disabled = true; st.textContent = 'Sending...';\n";
  html += "  var fail = function(e) { b.disabled = false; st.textContent = 'Not done: ' + (e && e.message ? e.message : e); };\n";
  html += "  var json = function(r) { return r.ok ? r.json() : r.text().then(function(t) { throw new Error(t); }); };\n";
  html += "  var show = function(d, first) {\n";
  html += "    if (!(first && d.modem && d.pending)) st.textContent = txLevelText(d);\n";
  html += "    if (d.modem && d.pending) setTimeout(function() { fetch('/api/tx-level').then(json).then(show).catch(fail); }, 1000);\n";
  html += "    else b.disabled = false;\n";
  html += "  };\n";
  html += "  fetch('/api/tx-level', {method: 'POST', headers: {'Content-Type': 'application/x-www-form-urlencoded'}, body: 'level=' + v})\n";
  html += "    .then(json).then(function(d) { show(d, true); }).catch(fail);\n";
  html += "}\n";

  // Modem LED, live: the same way
  html += "function modemLedState(d) {\n";
  html += "  if (!d.modem) return 'Saved. The modem does not answer, it gets the setting when it starts.';\n";
  html += "  if (d.pending) return 'Saved, waiting for the end of the transmission...';\n";
  html += "  return d.ack ? 'Saved and in use.' : 'Saved, but the modem did not confirm it. Try Apply now again.';\n";
  html += "}\n";
  html += "function applyModemLed() {\n";
  html += "  var sel = document.getElementById('modem-led'), st = document.getElementById('modem-led-state'), b = document.getElementById('modem-led-btn');\n";
  html += "  sel.disabled = b.disabled = true; st.textContent = 'Sending...';\n";
  html += "  var fail = function(e) { sel.disabled = b.disabled = false; st.textContent = 'Not done: ' + (e && e.message ? e.message : e); };\n";
  html += "  var json = function(r) { return r.ok ? r.json() : r.text().then(function(t) { throw new Error(t); }); };\n";
  html += "  var show = function(d, first) {\n";
  html += "    if (!(first && d.modem && d.pending)) st.textContent = modemLedState(d);\n";
  html += "    if (d.modem && d.pending) setTimeout(function() { fetch('/api/modem-led').then(json).then(show).catch(fail); }, 700);\n";
  html += "    else sel.disabled = b.disabled = false;\n";
  html += "  };\n";
  html += "  fetch('/api/modem-led', {method: 'POST', headers: {'Content-Type': 'application/x-www-form-urlencoded'}, body: 'led=' + sel.value})\n";
  html += "    .then(json).then(function(d) { show(d, true); }).catch(fail);\n";
  html += "}\n";

  // RF Settings
  html += "function saveRfSettings() {\n";
  html += "  var rxFreq = document.getElementById('rx-freq').value;\n";
  html += "  var txFreq = document.getElementById('tx-freq').value;\n";
  html += "  var colorCode = document.getElementById('color-code').value;\n";
  html += "  var rfPower = document.getElementById('rf-power').value;\n";
  html += "  if (!rxFreq || !/^[0-9]{8,9}$/.test(rxFreq)) { showAlert('RX Frequency must be 8-9 digits (Hz)'); return; }\n";
  html += "  if (!txFreq || !/^[0-9]{8,9}$/.test(txFreq)) { showAlert('TX Frequency must be 8-9 digits (Hz)'); return; }\n";
  html += "  if (colorCode < 0 || colorCode > 15) { showAlert('Color Code must be 0-15'); return; }\n";
  html += "  if (rfPower < 0 || rfPower > 255) { showAlert('RF Power must be 0-255'); return; }\n";
  html += "  var rxOffset = document.getElementById('rx-offset').value || '0';\n";
  html += "  var txOffset = document.getElementById('tx-offset').value || '0';\n";
  html += "  if (!/^-?[0-9]{1,6}$/.test(rxOffset) || Math.abs(rxOffset) > 100000) { showAlert('RX correction must be -100000..100000 Hz'); return; }\n";
  html += "  if (!/^-?[0-9]{1,6}$/.test(txOffset) || Math.abs(txOffset) > 100000) { showAlert('TX correction must be -100000..100000 Hz'); return; }\n";
  html += "  var tot = document.getElementById('rf-tot').value || '0';\n";
  html += "  if (!/^[0-9]{1,4}$/.test(tot) || tot > 3600) { showAlert('TX time limit must be 0-3600 s'); return; }\n";
  html += "  var txl = document.getElementById('tx-level').value.trim();\n";
  html += "  if (!validTxLevel(txl)) { showAlert('TX level must be 1-255'); return; }\n";
  html += "  showConfirm('Save RF settings?<br>RX: ' + rxFreq + ' Hz<br>TX: ' + txFreq + ' Hz<br>CC: ' + colorCode + '<br>Power: ' + rfPower + '<br>Correction RX/TX: ' + rxOffset + ' / ' + txOffset + ' Hz<br>TX level: ' + txl + '<br>TX time limit: ' + tot + ' s', function() {\n";
  html += "    fetch('/api/save-rf-settings', {\n";
  html += "      method: 'POST',\n";
  html += "      headers: {'Content-Type': 'application/x-www-form-urlencoded'},\n";
  html += "      body: 'rxfreq=' + rxFreq + '&txfreq=' + txFreq + '&colorcode=' + colorCode + '&rfpower=' + rfPower + '&rxoffset=' + rxOffset + '&txoffset=' + txOffset + '&tot=' + tot + '&txlevel=' + txl\n";
  html += "    }).then(r => r.text()).then(msg => { saveAndReboot(msg); });\n";
  html += "  });\n";
  html += "}\n";
  html += "function resetRfSettings() {\n";
  html += "  showConfirm('Reset RF settings to defaults?<br><br>RX Freq: " + String(DMR_RX_FREQ) + " Hz<br>TX Freq: " + String(DMR_TX_FREQ) + " Hz<br>Color Code: " + String(DMR_COLOR_CODE) + "<br>RF Power: " + String(DMR_RF_POWER) + "<br>TX level: " + String(MMDVM_TX_LEVEL) + "', function() {\n";
  html += "    fetch('/api/reset-rf-settings', {method: 'POST'}).then(r => r.text()).then(msg => { saveAndReboot(msg); });\n";
  html += "  });\n";
  html += "}\n";

  // Modem Settings
  html += "function saveModemSettings() {\n";
  html += "  var rxPin = document.getElementById('mmdvm-rx-pin').value;\n";
  html += "  var txPin = document.getElementById('mmdvm-tx-pin').value;\n";
  html += "  var bootPin = document.getElementById('mmdvm-boot-pin').value;\n";
  html += "  var resetPin = document.getElementById('mmdvm-reset-pin').value;\n";
  html += "  var wakeupPin = document.getElementById('mmdvm-wakeup-pin').value;\n";
  html += "  var baudrate = document.getElementById('mmdvm-baudrate').value;\n";
  html += "  showConfirm('Save modem settings?<br>RX Pin: ' + rxPin + '<br>TX Pin: ' + txPin + '<br>BOOT Pin: ' + bootPin + '<br>RESET Pin: ' + resetPin + '<br>WAKEUP Pin: ' + wakeupPin + '<br>Baudrate: ' + baudrate, function() {\n";
  html += "    fetch('/api/save-modem-settings', {\n";
  html += "      method: 'POST',\n";
  html += "      headers: {'Content-Type': 'application/x-www-form-urlencoded'},\n";
  html += "      body: 'rxpin=' + rxPin + '&txpin=' + txPin + '&bootpin=' + bootPin + '&resetpin=' + resetPin + '&wakeuppin=' + wakeupPin + '&baudrate=' + baudrate + '&debug=' + (document.getElementById('mmdvm-debug').checked ? '1' : '0') + presetFlipArg()\n";
  html += "    }).then(r => r.text()).then(msg => { saveAndReboot(msg); });\n";
  html += "  });\n";
  html += "}\n";
  html += "function resetModemSettings() {\n";
  html += "  showConfirm('Reset modem settings to defaults?', function() {\n";
  html += "    fetch('/api/reset-modem-settings', {method: 'POST'}).then(r => r.text()).then(msg => { saveAndReboot(msg); });\n";
  html += "  });\n";
  html += "}\n";

  // Preset chosen: also send its screen rotation (6th value) with Save
  html += "function presetFlipArg() { var s = document.getElementById('mmdvm-preset'); if (!s || !s.value) return ''; var v = s.value.split(','); return (v.length > 5 ? '&tftflip=' + v[5] : '') + (v.length > 7 ? '&enca=' + v[6] + '&encb=' + v[7] : ''); }\n";
  // Board preset → fill in the pin fields (saved with the normal Save button)
  html += "function applyModemPreset(sel) {\n";
  html += "  if (!sel.value) return;\n";
  html += "  var v = sel.value.split(',');\n";
  html += "  ['mmdvm-rx-pin','mmdvm-tx-pin','mmdvm-boot-pin','mmdvm-reset-pin','mmdvm-wakeup-pin'].forEach(function(id, i) { document.getElementById(id).value = v[i]; });\n";
  html += "  var d = sel.closest('.card').querySelector('details'); if (d) d.open = true;\n";
  html += "}\n";

  // CW ID Settings
  html += "function saveCwidSettings() {\n";
  html += "  var enabled = document.getElementById('cwid-enabled').checked;\n";
  html += "  var interval = parseInt(document.getElementById('cwid-interval').value);\n";
  html += "  if (isNaN(interval) || interval < 1 || interval > 60) { showAlert('Interval must be 1-60 minutes'); return; }\n";
  html += "  showConfirm('Save CW ID settings?<br>Enabled: ' + (enabled ? 'Yes' : 'No') + '<br>Interval: ' + interval + ' min<br>At startup: ' + (document.getElementById('cwid-boot').checked ? 'Yes' : 'No'), function() {\n";
  html += "    fetch('/api/save-cwid-settings', {\n";
  html += "      method: 'POST',\n";
  html += "      headers: {'Content-Type': 'application/x-www-form-urlencoded'},\n";
  html += "      body: 'enabled=' + (enabled ? '1' : '0') + '&interval=' + interval + '&boot=' + (document.getElementById('cwid-boot').checked ? '1' : '0')\n";
  html += "    }).then(r => r.text()).then(msg => { saveAndReboot(msg); });\n";
  html += "  });\n";
  html += "}\n";
  html += "function resetCwidSettings() {\n";
  html += "  showConfirm('Reset CW ID settings to defaults?<br><br>Enabled: No<br>Interval: " + String(CWID_INTERVAL_MIN) + " min<br>At startup: No', function() {\n";
  html += "    fetch('/api/reset-cwid-settings', {method: 'POST'}).then(r => r.text()).then(msg => { saveAndReboot(msg); });\n";
  html += "  });\n";
  html += "}\n";
  html += "function testCwid() {\n";
  html += "  showConfirm('Transmit CW ID test now?<br><br>Callsign: " + userCallsign + "<br><br>Listen for Morse on your radio!', function() {\n";
  html += "    fetch('/api/test-cwid', {method: 'POST'}).then(r => r.text()).then(msg => { showAlert(msg); });\n";
  html += "  });\n";
  html += "}\n";

  // Save All & Reboot
  html += "function saveAllModemSettings() {\n";
  html += "  var txl = document.getElementById('tx-level').value.trim();\n";
  html += "  if (!validTxLevel(txl)) { showAlert('TX level must be 1-255'); return; }\n";
  html += "  showConfirm('Save all modem settings and reboot?', function() {\n";
  html += "    var post = function(url, body) {\n";
  html += "      return fetch(url, { method: 'POST', headers: {'Content-Type': 'application/x-www-form-urlencoded'}, body: body });\n";
  html += "    };\n";
  html += "    var rxFreq = document.getElementById('rx-freq').value;\n";
  html += "    var txFreq = document.getElementById('tx-freq').value;\n";
  html += "    var colorCode = document.getElementById('color-code').value;\n";
  html += "    var rfPower = document.getElementById('rf-power').value;\n";
  html += "    var rxPin = document.getElementById('mmdvm-rx-pin').value;\n";
  html += "    var txPin = document.getElementById('mmdvm-tx-pin').value;\n";
  html += "    var bootPin = document.getElementById('mmdvm-boot-pin').value;\n";
  html += "    var resetPin = document.getElementById('mmdvm-reset-pin').value;\n";
  html += "    var wakeupPin = document.getElementById('mmdvm-wakeup-pin').value;\n";
  html += "    var baudrate = document.getElementById('mmdvm-baudrate').value;\n";
  html += "    var cwidOn = document.getElementById('cwid-enabled').checked;\n";
  html += "    var cwidInterval = parseInt(document.getElementById('cwid-interval').value);\n";
  html += "    post('/api/save-rf-settings', 'rxfreq=' + rxFreq + '&txfreq=' + txFreq + '&colorcode=' + colorCode + '&rfpower=' + rfPower + '&rxoffset=' + (document.getElementById('rx-offset').value || '0') + '&txoffset=' + (document.getElementById('tx-offset').value || '0') + '&tot=' + (document.getElementById('rf-tot').value || '0') + '&txlevel=' + txl)\n";
  html += "    .then(function() { return post('/api/save-modem-settings', 'rxpin=' + rxPin + '&txpin=' + txPin + '&bootpin=' + bootPin + '&resetpin=' + resetPin + '&wakeuppin=' + wakeupPin + '&baudrate=' + baudrate + '&debug=' + (document.getElementById('mmdvm-debug').checked ? '1' : '0')); })\n";
  html += "    .then(function() { return post('/api/save-cwid-settings', 'enabled=' + (cwidOn ? '1' : '0') + '&interval=' + cwidInterval + '&boot=' + (document.getElementById('cwid-boot').checked ? '1' : '0')); })\n";
  html += "    .then(function() {\n";
  html += "      showAlert('All modem settings saved.<br><br>The device will now reboot.');\n";
  html += "      fetch('/api/reboot', {method: 'POST'});\n";
  html += "      document.body.innerHTML = '<div style=\"display:flex;justify-content:center;align-items:center;height:100vh;font-family:sans-serif;font-size:24px;\">Rebooting... Page will reload in 10 seconds.</div>';\n";
  html += "      setTimeout(function() { location.reload(); }, 10000);\n";
  html += "    }).catch(function(err) { showAlert('Error saving settings: ' + err); });\n";
  html += "  });\n";
  html += "}\n";

  html += "</script>";

  html += "</div>"; // close container
  html += getFooter();
  html += "</body></html>";
  return html;
}

#endif // WEB_SYSTEM_MODEM_H
