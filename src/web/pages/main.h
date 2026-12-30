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
 * Main Web Page HTML
 * Separate HTML content for easier maintenance and adding more pages
 */

#ifndef WEB_MAIN_H
#define WEB_MAIN_H

#include <Arduino.h>
#include "src/web/include/html_out.h"
#include "src/web/include/styles.h"
#include "src/web/include/navigation.h"
#include "src/web/include/utils.h"
#include "src/web/include/country_codes.h"

// Generate the main page HTML
String getMainPageHTML(int requestCount, float cpuUsage, uint32_t heapSize)
{
  extern String userCallsign;
  extern String hotspotLocation;
  extern uint8_t userDmrSsid;
  extern bool modePocsagEnabled;
  extern bool dapnetEnabled;
  extern bool modeDmrEnabled, modeDstarEnabled, modeYsfEnabled;
  extern bool modeP25Enabled, modeNxdnEnabled, modeM17Enabled;
  bool anyVoiceModeEnabled = modeDmrEnabled || modeDstarEnabled || modeYsfEnabled || modeP25Enabled || modeNxdnEnabled || modeM17Enabled;
  // Which hotspot this is: "PD2EMC (15) - Shack". ESSID only when set, Location only when filled in
  // (the Location also goes to the DMR master at login)
  String station = userCallsign;
  if (userDmrSsid > 0) station += " (" + String(userDmrSsid) + ")";
  String loc = hotspotLocation;
  loc.trim();
  if (loc.length()) station += " - " + loc;
  String stationJs;                                      // the same text for a JS '...' string
  for (size_t i = 0; i < station.length(); i++) {
    char c = station[i];
    if (c == '\\' || c == '\'') { stationJs += '\\'; stationJs += c; }
    else if (c == '<') stationJs += "\\x3c";
    else if ((uint8_t)c >= 0x20) stationJs += c;
  }

  HtmlOut html;
  html.reserve(59000);
  html = "<!DOCTYPE html><html><head><meta charset='UTF-8'><meta name='viewport' content='width=device-width, initial-scale=1.0'><title>" + htmlEscape(station) + "</title>";

  // Add shared styles
  html += getSharedStyles();

  // Page-specific styles
  html += "<style>";
  html += ".hero{text-align:center;padding:30px 20px 20px 20px}";
  html += ".hero h1{font-size:2.5em;margin-bottom:20px;color:var(--text-primary)}";
  html += ".hero p{font-size:1.2em;color:var(--text-secondary);margin-bottom:40px}";
  html += ".feature{background:var(--bg-secondary);padding:30px;border-radius:10px;border:1px solid var(--border-color)}";
  html += ".feature h3{color:var(--text-primary);margin-top:0}";
  html += ".feature p{color:var(--text-secondary)}";
  // Phones: smaller station name; Last 15 Calls without BER, Loss, City and Country
  // (the flag next to the callsign already shows the country), so the callsign fits on screen
  html += "@media screen and (max-width:700px){";
  html += ".hero{padding:16px 6px 10px 6px}.hero h1{font-size:1.6em;margin-bottom:12px;overflow-wrap:anywhere}";
  html += ".feature{padding:16px 12px}";
  html += "#calls-table th:nth-child(3),#calls-table td:nth-child(3),#calls-table th:nth-child(4),#calls-table td:nth-child(4),";
  html += "#calls-table th:nth-child(8),#calls-table td:nth-child(8),#calls-table th:nth-child(9),#calls-table td:nth-child(9){display:none}";
  html += "}";
  html += "</style>";
  html += "</head><body>";

  html += getNavigation("home");

  html += "<div class='container'>";
  html += "<div class='hero'>";
  html += "<h1>" + htmlEscape(station) + "</h1>";

  // Page for N0CALL with no callsign set up yet
  if (userCallsign == "N0CALL") {
    html += "<p style='color:var(--text-secondary);margin-bottom:0;'>Multi-mode digital voice hotspot</p>";
    html += "</div>"; // end hero
    html += "<div style='display:flex;flex-direction:column;gap:20px;margin-bottom:30px;'>";
    html += "<div class='feature'>";
    html += "<h3 style='margin-top:0;'>Welcome to ESP32 MMDVM</h3>";
    html += "<p style='color:var(--text-secondary);margin-bottom:16px;'>This is an <strong style='color:var(--text-primary);'>ESP32-based MMDVM hotspot</strong> for amateur radio operators. It connects your station to digital radio networks and amateur paging systems over the internet &mdash; all configured and monitored from this web interface.</p>";
    html += "<p style='color:var(--text-secondary);font-size:0.85em;font-weight:bold;margin-bottom:8px;letter-spacing:0.05em;text-transform:uppercase;'>Digital Voice &amp; Paging</p>";
    html += "<div style='display:flex;flex-direction:column;gap:8px;margin-bottom:16px;'>";
    html += "<div style='display:flex;gap:12px;align-items:flex-start;'><span style='color:var(--ok-color);font-size:1.1em;flex-shrink:0;'>&#9679;</span><div><strong style='color:var(--text-primary);'>DMR &mdash; Digital Mobile Radio</strong><br><span style='color:var(--text-secondary);font-size:0.9em;'>Connect to worldwide talkgroups via BrandMeister or DMR+ networks. Talk to amateur radio operators around the globe with your DMR radio.</span></div></div>";
    html += "<div style='display:flex;gap:12px;align-items:flex-start;'><span style='color:var(--ok-color);font-size:1.1em;flex-shrink:0;'>&#9679;</span><div><strong style='color:var(--text-primary);'>DAPNET &mdash; Decentralised Amateur Paging Network</strong><br><span style='color:var(--text-secondary);font-size:0.9em;'>Receive paging messages from the DAPNET network, used by amateur radio operators and emergency services across Europe and beyond.</span></div></div>";
    html += "<div style='display:flex;gap:12px;align-items:flex-start;'><span style='color:var(--ok-color);font-size:1.1em;flex-shrink:0;'>&#9679;</span><div><strong style='color:var(--text-primary);'>POCSAG &mdash; RF Pager Transmitter</strong><br><span style='color:var(--text-secondary);font-size:0.9em;'>Transmit DAPNET messages over the air via POCSAG to compatible pager receivers in your area &mdash; turning this hotspot into a local POCSAG transmitter (with API support, no DAPNET needed).</span></div></div>";
    html += "</div>";
    html += "<p style='color:var(--text-secondary);font-size:0.85em;font-weight:bold;margin-bottom:8px;letter-spacing:0.05em;text-transform:uppercase;'>Connectivity &amp; Integration</p>";
    html += "<div style='display:flex;flex-direction:column;gap:8px;margin-bottom:16px;'>";
    html += "<div style='display:flex;gap:12px;align-items:flex-start;'><span style='color:var(--ok-color);font-size:1.1em;flex-shrink:0;'>&#9679;</span><div><strong style='color:var(--text-primary);'>MQTT</strong><br><span style='color:var(--text-secondary);font-size:0.9em;'>Publish DMR activity, POCSAG messages, and system events to any MQTT broker. Integrate with Home Assistant, Node-RED, or your own automation.</span></div></div>";
    html += "<div style='display:flex;gap:12px;align-items:flex-start;'><span style='color:var(--ok-color);font-size:1.1em;flex-shrink:0;'>&#9679;</span><div><strong style='color:var(--text-primary);'>WireGuard VPN</strong><br><span style='color:var(--text-secondary);font-size:0.9em;'>Built-in WireGuard client. Securely connect your hotspot to a private network or access it remotely without port forwarding.</span></div></div>";
    html += "<div style='display:flex;gap:12px;align-items:flex-start;'><span style='color:var(--ok-color);font-size:1.1em;flex-shrink:0;'>&#9679;</span><div><strong style='color:var(--text-primary);'>WiFi &amp; Ethernet</strong><br><span style='color:var(--text-secondary);font-size:0.9em;'>Connect via WiFi or wired Ethernet. Supports mDNS for easy local hostname access.</span></div></div>";
    html += "<div style='display:flex;gap:12px;align-items:flex-start;'><span style='color:var(--ok-color);font-size:1.1em;flex-shrink:0;'>&#9679;</span><div><strong style='color:var(--text-primary);'>OLED Display</strong><br><span style='color:var(--text-secondary);font-size:0.9em;'>Optional OLED screen shows live call info, callsign, and system status. Preview the display in real time from this web interface.</span></div></div>";
    html += "<div style='display:flex;gap:12px;align-items:flex-start;'><span style='color:var(--ok-color);font-size:1.1em;flex-shrink:0;'>&#9679;</span><div><strong style='color:var(--text-primary);'>SD Card &mdash; DMR User Database</strong><br><span style='color:var(--text-secondary);font-size:0.9em;'>Store the full DMR user database on a microSD card for fast local callsign lookups. Users are resolved from an in-memory cache first, then from the SD card, with a fallback to RadioID.net for any missing entries.</span></div></div>";
    html += "</div>";
    html += "<p style='color:var(--text-secondary);font-size:0.85em;font-weight:bold;margin-bottom:8px;letter-spacing:0.05em;text-transform:uppercase;'>Firmware Updates</p>";
    html += "<div style='display:flex;flex-direction:column;gap:8px;margin-bottom:4px;'>";
    html += "<div style='display:flex;gap:12px;align-items:flex-start;'><span style='color:var(--ok-color);font-size:1.1em;flex-shrink:0;'>&#9679;</span><div><strong style='color:var(--text-primary);'>ESP32 OTA &mdash; Over-the-Air Updates</strong><br><span style='color:var(--text-secondary);font-size:0.9em;'>Update the ESP32 firmware directly from this web interface or via Arduino IDE OTA &mdash; no USB cable, no disassembly needed.</span></div></div>";
    html += "<div style='display:flex;gap:12px;align-items:flex-start;'><span style='color:var(--ok-color);font-size:1.1em;flex-shrink:0;'>&#9679;</span><div><strong style='color:var(--text-primary);'>Modem Firmware OTA</strong><br><span style='color:var(--text-secondary);font-size:0.9em;'>Flash the MMDVM modem firmware over the air directly from the web interface, keeping your modem up to date without any tools.</span></div></div>";
    html += "</div>";
    html += "</div>";
    html += "<div class='feature'>";
    html += "<h3 style='margin-top:0;color:var(--bad-color);'>&#9888; First-time Setup</h3>";
    html += "<p style='color:var(--text-secondary);margin-bottom:16px;'>Enter your callsign and DMR ID to get started. All other settings can be configured from the menu afterwards.</p>";
    html += "<div style='display:flex;flex-direction:column;gap:12px;max-width:320px;'>";
    html += "<div><label style='display:block;font-size:0.85em;color:var(--text-secondary);margin-bottom:4px;'>Callsign</label>";
    html += "<input id='setup-callsign' type='text' maxlength='10' placeholder='e.g. N0CALL' style='width:100%;box-sizing:border-box;background:var(--bg-primary);color:var(--text-primary);border:1px solid var(--border-color);border-radius:6px;padding:8px 10px;font-size:1em;text-transform:uppercase;'></div>";
    html += "<div><label style='display:block;font-size:0.85em;color:var(--text-secondary);margin-bottom:4px;'>DMR ID</label>";
    html += "<input id='setup-dmrid' type='number' min='1' max='9999999' placeholder='e.g. 1234567' style='width:100%;box-sizing:border-box;background:var(--bg-primary);color:var(--text-primary);border:1px solid var(--border-color);border-radius:6px;padding:8px 10px;font-size:1em;'></div>";
    html += "<div id='setup-msg' style='font-size:0.85em;min-height:1.2em;'></div>";
    html += "<button onclick='saveSetup()' style='background:#28a745;color:#fff;border:none;border-radius:6px;padding:10px 20px;font-size:1em;font-weight:bold;cursor:pointer;width:fit-content;'>Save &amp; Continue &#8594;</button>";
    html += "</div></div>";
    html += "</div>"; // end setup cards
    html += "<script>";
    html += "document.getElementById('setup-callsign').addEventListener('input',function(){ this.value=this.value.toUpperCase(); });";
    html += "function saveSetup(){";
    html += "  var cs=document.getElementById('setup-callsign').value.trim().toUpperCase();";
    html += "  var id=document.getElementById('setup-dmrid').value.trim();";
    html += "  var msg=document.getElementById('setup-msg');";
    html += "  if(cs.length<3||cs.length>10){ msg.style.color='var(--bad-color)'; msg.textContent='Callsign must be 3-10 characters.'; return; }";
    html += "  if(!id||parseInt(id)<1||parseInt(id)>9999999){ msg.style.color='var(--bad-color)'; msg.textContent='Enter a valid DMR ID (1-7 digits).'; return; }";
    html += "  msg.style.color='var(--text-secondary)'; msg.textContent='Saving...';";
    html += "  var fd=new FormData(); fd.append('callsign',cs); fd.append('dmrid',id); fd.append('ssid','0');";
    html += "  fetch('/api/save-station',{method:'POST',body:fd}).then(function(r){ return r.text(); }).then(function(){";
    html += "    msg.style.color='var(--ok-color)'; msg.textContent='Saved! Reloading...'; setTimeout(function(){ location.reload(); },1000);";
    html += "  }).catch(function(){ msg.style.color='var(--bad-color)'; msg.textContent='Save failed. Check connection.'; });";
    html += "}";
    html += "</script>";
  } else {
    html += "</div>"; // end hero

    html += "<div style='display:flex;flex-direction:column;gap:20px;margin-bottom:30px;'>";
  //
  // Page after callsign is configured - stacked cards section
  // Stacked cards section
  if (anyVoiceModeEnabled) {
    // Card 1: On Air
    html += "<div class='feature' id='onair-card' style='transition:box-shadow 0.4s,border-color 0.4s;'>";
    html += "<div style='display:flex;align-items:center;margin-bottom:16px;'>";
    html += "<div style='flex:1;'></div>";
    html += "<div id='onair-badge' style='display:inline-block;padding:6px 20px;border-radius:20px;font-size:1.1em;font-weight:bold;background:#555;color:#fff;'>IDLE</div>";
    html += "<div style='flex:1;display:flex;justify-content:flex-end;'><span id='onair-timer' style='font-size:1.1em;font-weight:bold;letter-spacing:1px;'></span></div>";
    html += "</div>";
    html += "<div id='onair-info' style='display:flex;align-items:center;justify-content:center;gap:10px;flex-wrap:wrap;min-height:2em;'></div>";
    html += "</div>";

    // Card 2: Last 15 Calls
    html += "<div class='feature'>";
    html += "<div style='display:flex;justify-content:space-between;align-items:center;margin-bottom:10px;'>";
    html += "<h3 style='margin:0;'>Last 15 Calls</h3>";
    html += "<select id='dur-filter' style='background:var(--bg-primary);color:var(--text-secondary);border:1px solid var(--border-color);border-radius:6px;padding:3px 8px;font-size:0.8em;cursor:pointer;'>";
    html += "<option value='0'>All</option>";
    html += "<option value='1'>&gt; 1s</option>";
    html += "<option value='2'>&gt; 2s</option>";
    html += "<option value='3'>&gt; 3s</option>";
    html += "<option value='4'>&gt; 4s</option>";
    html += "<option value='5'>&gt; 5s</option>";
    html += "</select>";
    html += "</div>";
    html += "<div style='overflow-x:auto;'>";
    html += "<table id='calls-table' style='width:100%;border-collapse:collapse;font-size:0.85em;'>";
    html += "<thead><tr style='border-bottom:1px solid var(--border-color);'>";
    html += "<th style='text-align:left;padding:4px 6px;color:var(--text-secondary);'>Time</th>";
    html += "<th style='text-align:left;padding:4px 6px;color:var(--text-secondary);'>Dur.</th>";
    html += "<th style='text-align:left;padding:4px 6px;color:var(--text-secondary);' title='Bit error rate (AMBE errors, as MMDVMHost)'>BER</th>";
    html += "<th style='text-align:left;padding:4px 6px;color:var(--text-secondary);' title='Network calls: voice packets that did not arrive'>Loss</th>";
    html += "<th style='text-align:left;padding:4px 6px;color:var(--text-secondary);'>Callsign</th>";
    html += "<th style='text-align:left;padding:4px 6px;color:var(--text-secondary);'>Name</th>";
    html += "<th style='text-align:left;padding:4px 6px;color:var(--text-secondary);'>City</th>";
    html += "<th style='text-align:left;padding:4px 6px;color:var(--text-secondary);'>Country</th>";
    html += "<th style='text-align:left;padding:4px 6px;color:var(--text-secondary);'>TG</th>";
    html += "</tr></thead>";
    html += "<tbody id='call-history-body'><tr><td colspan='9' style='padding:8px 6px;color:var(--text-secondary);'>Loading...</td></tr></tbody>";
    html += "</table></div></div>";
  } else if (!dapnetEnabled && !modePocsagEnabled) {
    // No voice mode, no DAPNET, no POCSAG — nothing else will render below, show the notice
    html += "<div class='feature' style='text-align:center;padding:30px 20px;'>";
    html += "<div style='font-size:2.4em;margin-bottom:12px;'>&#128263;</div>";
    html += "<h3 style='margin-top:0;color:var(--text-secondary);'>No Mode Enabled</h3>";
    html += "<p style='color:var(--text-secondary);margin-bottom:20px;'>Enable at least one digital voice mode &mdash; DMR, D-STAR, YSF / C4FM, P25, or NXDN &mdash; or POCSAG / DAPNET to see live activity here.</p>";
    html += "<button onclick=\"setTimeout(function(){document.getElementById('navbar').classList.add('open');document.getElementById('menuDropdown').classList.add('active');var s=document.querySelectorAll('.dropdown-submenu');s.forEach(function(e){e.classList.remove('active');});for(var i=0;i<s.length;i++){var sp=s[i].querySelector('span');if(sp&&sp.textContent.indexOf('Mode')>=0){s[i].classList.add('active');break;}}},0)\" style='padding:8px 22px;background:#007bff;color:#fff;border:none;border-radius:6px;font-size:0.95em;cursor:pointer;'>Go to Mode Settings</button>";
    html += "</div>";
  }

  if (modePocsagEnabled) {
    // Card 3: Last Received DAPNET Messages (only if DAPNET client is enabled)
    if (dapnetEnabled) {
    html += "<div class='feature'>";
    html += "<div style='display:flex;justify-content:space-between;align-items:center;margin-bottom:10px;'>";
    html += "<h3 style='margin:0;'>Last Received DAPNET</h3>";
    html += "<span id='dapnet-hist-count' style='font-size:0.8em;color:var(--text-secondary);'></span>";
    html += "</div>";
    html += "<div style='overflow-x:auto;'>";
    html += "<table style='width:100%;border-collapse:collapse;font-size:0.85em;'>";
    html += "<thead><tr style='border-bottom:1px solid var(--border-color);'>";
    html += "<th style='text-align:left;padding:4px 6px;color:var(--text-secondary);white-space:nowrap;'>Time</th>";
    html += "<th style='text-align:left;padding:4px 6px;color:var(--text-secondary);'>RIC</th>";
    html += "<th style='text-align:left;padding:4px 6px;color:var(--text-secondary);'>Message</th>";
    html += "</tr></thead>";
    html += "<tbody id='dapnet-hist-body'><tr><td colspan='3' style='padding:8px 6px;color:var(--text-secondary);'>No messages yet</td></tr></tbody>";
    html += "</table></div></div>";
    } // end if (dapnetEnabled)

    // Card 4: POCSAG Queue
    html += "<div class='feature'>";
    html += "<div style='display:flex;justify-content:space-between;align-items:center;margin-bottom:10px;'>";
    html += "<h3 style='margin:0;'>POCSAG Queue</h3>";
    html += "<span id='queue-status' style='font-size:0.8em;color:var(--text-secondary);'>0 / 0</span>";
    html += "</div>";
    html += "<div style='overflow-x:auto;'>";
    html += "<table style='width:100%;border-collapse:collapse;font-size:0.85em;'>";
    html += "<thead><tr style='border-bottom:1px solid var(--border-color);'>";
    html += "<th style='text-align:left;padding:4px 6px;color:var(--text-secondary);'>RIC</th>";
    html += "<th style='text-align:left;padding:4px 6px;color:var(--text-secondary);'>Message</th>";
    html += "</tr></thead>";
    html += "<tbody id='pocsag-queue-body'><tr><td colspan='2' style='padding:8px 6px;color:var(--text-secondary);'>Queue empty</td></tr></tbody>";
    html += "</table></div></div>";

    // Card 4: Last 15 Transmitted POCSAG
    html += "<div class='feature'>";
    html += "<div style='display:flex;justify-content:space-between;align-items:center;margin-bottom:10px;'>";
    html += "<h3 style='margin:0;'>Last 15 Transmitted POCSAG</h3>";
    html += "<span id='pocsag-count' style='font-size:0.8em;color:var(--text-secondary);'></span>";
    html += "</div>";
    html += "<div style='overflow-x:auto;'>";
    html += "<table style='width:100%;border-collapse:collapse;font-size:0.85em;'>";
    html += "<thead><tr style='border-bottom:1px solid var(--border-color);'>";
    html += "<th style='text-align:left;padding:4px 6px;color:var(--text-secondary);white-space:nowrap;'>Time</th>";
    html += "<th style='text-align:left;padding:4px 6px;color:var(--text-secondary);'>RIC</th>";
    html += "<th style='text-align:left;padding:4px 6px;color:var(--text-secondary);'>Message</th>";
    html += "</tr></thead>";
    html += "<tbody id='pocsag-tx-body'><tr><td colspan='3' style='padding:8px 6px;color:var(--text-secondary);'>No messages yet</td></tr></tbody>";
    html += "</table></div></div>";
  }

  // Cards 5/6/7: row grid
  html += "<div style='display:grid;grid-template-columns:repeat(auto-fit,minmax(280px,1fr));gap:20px;'>";

#if BOARD_HAS_TFT
  // Card 5: live TFT display (TFT boards)
  html += "<div class='feature'>";
  html += "<div style='display:flex;justify-content:space-between;align-items:center;margin-bottom:14px;'>";
  html += "<h3 style='margin:0;'>TFT Display</h3>";
  html += "<button onclick='openTftFullscreen()' title='Full screen' style='background:none;border:none;color:var(--text-secondary);cursor:pointer;font-size:1.3em;padding:2px 6px;line-height:1;'>&#x26F6;</button>";
  html += "</div>";
  html += "<div style='display:flex;justify-content:center;'>";
  html += "<div style='background:#1a1a2e;border-radius:8px;padding:12px;border:2px solid #333;box-shadow:0 4px 15px rgba(0,0,0,0.5);max-width:100%;'>";
  html += "<canvas id='tft-canvas' width='320' height='170' style='display:block;width:100%;max-width:320px;border-radius:4px;'></canvas>";
  html += "</div>";
  html += "</div>";
  // Controls: same as the OLED card (power + 3 brightness steps), also on the device's button 1
  html += "<div style='display:flex;align-items:center;justify-content:center;gap:10px;margin-top:12px;'>";
  html += "<span style='font-size:0.85em;color:var(--text-secondary);'>Display power</span>";
  html += "<label style='position:relative;display:inline-block;width:44px;height:24px;'>";
  html += "<input type='checkbox' id='tft-power-toggle' style='opacity:0;width:0;height:0;' onchange='toggleTftPower()'>";
  html += "<span id='tft-power-slider' style='position:absolute;cursor:pointer;top:0;left:0;right:0;bottom:0;background:#555;border-radius:24px;transition:0.3s;'>";
  html += "<span style='position:absolute;height:18px;width:18px;left:3px;bottom:3px;background:#fff;border-radius:50%;transition:0.3s;display:block;' id='tft-power-knob'></span></span></label>";
  html += "</div>";
  html += "<div style='display:flex;align-items:center;justify-content:center;gap:8px;margin-top:10px;'>";
  html += "<span style='font-size:0.85em;color:var(--text-secondary);'>Brightness</span>";
  html += "<button id='tft-br-dim'  onclick='setTftBrightness(\"dim\")'  style='padding:3px 10px;border-radius:6px;border:1px solid #555;cursor:pointer;font-size:0.8em;'>Dim</button>";
  html += "<button id='tft-br-mid'  onclick='setTftBrightness(\"mid\")'  style='padding:3px 10px;border-radius:6px;border:1px solid #555;cursor:pointer;font-size:0.8em;'>Mid</button>";
  html += "<button id='tft-br-full' onclick='setTftBrightness(\"full\")' style='padding:3px 10px;border-radius:6px;border:1px solid #555;cursor:pointer;font-size:0.8em;'>Full</button>";
  html += "</div>";
  html += "<div style='display:flex;align-items:center;justify-content:center;gap:8px;margin-top:10px;'>";
  html += "<span style='font-size:0.85em;color:var(--text-secondary);'>Screen timeout</span>";
  html += "<select id='tft-timeout' onchange='setTftTimeout(this.value)' style='font-size:0.8em;padding:2px 6px;'>";
  html += "<option value='0'>Never</option><option value='1'>1 min</option><option value='5'>5 min</option>";
  html += "<option value='15'>15 min</option><option value='30'>30 min</option><option value='60'>60 min</option></select>";
  html += "</div>";
  html += "<div style='display:flex;align-items:center;justify-content:center;gap:8px;margin-top:10px;'>";
  html += "<label style='font-size:0.85em;color:var(--text-secondary);cursor:pointer;'><input type='checkbox' id='tft-flip' onchange='setTftFlip(this.checked)'> Rotate screen 180&deg;</label>";
  html += "</div>";
  // Remote control: same as the rotary encoder (turn left / push / turn right)
  html += "<div style='display:flex;align-items:center;justify-content:center;gap:8px;margin-top:10px;'>";
  html += "<span style='font-size:0.85em;color:var(--text-secondary);'>Control</span>";
  html += "<button onclick='tftInput(\"left\")' title='Turn left: previous screen' style='padding:3px 12px;border-radius:6px;border:1px solid #555;cursor:pointer;'>&#9664;</button>";
  html += "<button onclick='tftInput(\"push\")' title='Push: brightness' style='padding:3px 12px;border-radius:6px;border:1px solid #555;cursor:pointer;'>&#9679;</button>";
  html += "<button onclick='tftInput(\"right\")' title='Turn right: next screen' style='padding:3px 12px;border-radius:6px;border:1px solid #555;cursor:pointer;'>&#9654;</button>";
  html += "</div>";
  html += "</div>";

#else
  // Card 5: Virtual OLED Display
  html += "<div class='feature'>";
  html += "<div style='display:flex;justify-content:space-between;align-items:center;margin-bottom:14px;'>";
  html += "<h3 style='margin:0;'>OLED Display</h3>";
  html += "<button onclick='openOledFullscreen()' title='Full screen' style='background:none;border:none;color:var(--text-secondary);cursor:pointer;font-size:1.3em;padding:2px 6px;line-height:1;'>&#x26F6;</button>";
  html += "</div>";
  html += "<div style='display:flex;justify-content:center;'>";
  html += "<div style='background:#1a1a2e;border-radius:8px;padding:12px 16px;border:2px solid #333;box-shadow:0 4px 15px rgba(0,0,0,0.5);'>";
  html += "<canvas id='oled-canvas' width='256' height='128' style='display:block;border-radius:4px;image-rendering:pixelated;'></canvas>";
  html += "</div>";
  html += "</div>";
  html += "<div style='display:flex;align-items:center;justify-content:center;gap:10px;margin-top:12px;'>";
  html += "<span style='font-size:0.85em;color:var(--text-secondary);'>Display power</span>";
  html += "<label style='position:relative;display:inline-block;width:44px;height:24px;'>";
  html += "<input type='checkbox' id='oled-power-toggle' style='opacity:0;width:0;height:0;' onchange='toggleOledPower(this.checked)'>";
  html += "<span id='oled-power-slider' style='position:absolute;cursor:pointer;top:0;left:0;right:0;bottom:0;background:#555;border-radius:24px;transition:0.3s;'>";
  html += "<span style='position:absolute;height:18px;width:18px;left:3px;bottom:3px;background:#fff;border-radius:50%;transition:0.3s;display:block;' id='oled-power-knob'></span></span></label>";
  html += "</div>";
  html += "<div style='display:flex;align-items:center;justify-content:center;gap:8px;margin-top:10px;'>";
  html += "<span style='font-size:0.85em;color:var(--text-secondary);'>Brightness</span>";
  html += "<button id='oled-br-dim'  onclick='setOledBrightness(\"dim\")'  style='padding:3px 10px;border-radius:6px;border:1px solid #555;cursor:pointer;font-size:0.8em;'>Dim</button>";
  html += "<button id='oled-br-mid'  onclick='setOledBrightness(\"mid\")'  style='padding:3px 10px;border-radius:6px;border:1px solid #555;cursor:pointer;font-size:0.8em;'>Mid</button>";
  html += "<button id='oled-br-full' onclick='setOledBrightness(\"full\")' style='padding:3px 10px;border-radius:6px;border:1px solid #555;cursor:pointer;font-size:0.8em;'>Full</button>";
  html += "</div>";
  html += "</div>";

#endif
  // Card 6: Mode Status
  html += "<div class='feature'>";
  html += "<h3 style='margin-top:0;margin-bottom:14px;'>Modes</h3>";
  // Active voice mode (multi-mode core): one at a time, switched without a reboot. First, since
  // it's the one control in this card - the rows below just show its effect.
  html += "<div style='display:flex;align-items:center;justify-content:space-between;margin-bottom:12px;'>";
  html += "<span style='font-size:0.9em;'>Active mode</span>";
  html += "<select id='active-mode' onchange='selectMode(this.value)' style='background:var(--bg-primary);color:var(--text-primary);border:1px solid var(--border-color);border-radius:6px;padding:3px 8px;'></select>";
  html += "</div>";
  // Divider: the switch (control) above, the modes it affects (status) below
  html += "<div style='border-top:1px solid var(--border-color);margin-bottom:12px;'></div>";
  // The active mode with its state, then the other modes grouped by the radio they are for
  // (as the Cross Modes menu): one click switches. Only one voice mode runs at a time, so a
  // DISABLED badge on every other row would only be noise.
  html += "<div id='mode-status-active' style='display:flex;flex-direction:column;gap:8px;margin-bottom:8px;'>";
  html += "<span style='color:var(--text-secondary);font-size:0.85em;'>Loading...</span>";
  html += "</div>";
  // POCSAG right under it: it runs next to the voice mode (it borrows the modem briefly to send a page), so both
  // are "running now". Off = DISABLED in the same place, the card doesn't jump
  html += "<div id='mode-status-pocsag' style='display:flex;flex-direction:column;gap:8px;margin-bottom:12px;'></div>";
  // Below the line: the modes to switch to
  html += "<div style='border-top:1px solid var(--border-color);padding-top:12px;'>";
  html += "<div style='font-weight:bold;font-size:0.9em;margin-bottom:8px;'>Switch to</div>";
  html += "<div id='mode-status-list' style='display:flex;flex-direction:column;gap:10px;'></div>";
  html += "</div>";
  html += "</div>";

  // Card 7: Service Status
  html += "<div class='feature'>";
  html += "<h3 style='margin-top:0;margin-bottom:14px;'>Services</h3>";
  html += "<div id='service-status-list' style='display:flex;flex-direction:column;gap:8px;'>";
  html += "<span style='color:var(--text-secondary);font-size:0.85em;'>Loading...</span>";
  html += "</div>";
  html += "</div>";

  html += "</div>"; // end cards 5/6/7 row

  html += "</div>"; // end stacked cards section

  } // end else (configured callsign)

#if BOARD_HAS_TFT
  // Live TFT JavaScript: RGB565 little-endian framebuffer → canvas, once per second
  html += "<script>";
  html += "(function(){";
  html += "var c=document.getElementById('tft-canvas'); if(!c) return;";
  html += "var ctx=c.getContext('2d'); var img=ctx.createImageData(320,170); var started=false;";
  // The ESP32 web server handles one request at a time: ask for the next frame only after the previous one has
  // arrived (or failed), and pause while the tab is hidden
  html += "function next(){setTimeout(poll,1000);}";
  html += "function poll(){if(document.hidden){next();return;}";
  html += "fetch('/api/tft-framebuffer').then(function(r){return r.ok?r.arrayBuffer():null;}).then(function(ab){";
  html += "if(!ab) return; var dv=new DataView(ab), d=img.data, n=Math.min(ab.byteLength>>1,320*170);";
  html += "for(var i=0;i<n;i++){var p=dv.getUint16(i*2,true),j=i*4;";
  html += "d[j]=((p>>11)&31)*255/31; d[j+1]=((p>>5)&63)*255/63; d[j+2]=(p&31)*255/31; d[j+3]=255;}";
  html += "ctx.putImageData(img,0,0);}).catch(function(){}).then(next);}";
  // Started by the call list script after its first answer, so the 108 KB frames do not delay the call list
  html += "window.tftLiveStart=function(){if(started) return; started=true; poll();};";
  html += anyVoiceModeEnabled ? "setTimeout(window.tftLiveStart,5000);" : "window.tftLiveStart();";
  html += "})();";
  // Full screen: reparent the live canvas into an overlay (same element/context, polling keeps drawing
  // into it) instead of duplicating the draw loop; moved back to its card on close.
  html += "function openTftFullscreen(){";
  html += "var c=document.getElementById('tft-canvas'); if(!c||c._fsHome) return;";
  html += "c._fsHome=c.parentNode; c._fsNext=c.nextSibling;";
  html += "var ov=document.createElement('div'); ov.id='tft-fs-overlay';";
  html += "ov.style.cssText='position:fixed;inset:0;background:rgba(0,0,0,0.92);z-index:9999;display:flex;align-items:center;justify-content:center;';";
  html += "ov.addEventListener('click',function(e){if(e.target===ov) closeTftFullscreen();});";
  html += "var cl=document.createElement('button'); cl.innerHTML='&times;';";
  html += "cl.style.cssText='position:absolute;top:16px;right:20px;background:none;border:none;color:#fff;font-size:2.2em;cursor:pointer;line-height:1;';";
  html += "cl.onclick=closeTftFullscreen;";
  html += "c.style.width='min(95vw, calc(95vh * 320 / 170))'; c.style.maxWidth='none';";
  html += "ov.appendChild(cl); ov.appendChild(c); document.body.appendChild(ov);";
  html += "document.addEventListener('keydown',tftFsEsc);}";
  html += "function tftFsEsc(e){if(e.key==='Escape') closeTftFullscreen();}";
  html += "function closeTftFullscreen(){";
  html += "var c=document.getElementById('tft-canvas'); if(!c||!c._fsHome) return;";
  html += "c.style.width='100%'; c.style.maxWidth='320px';";
  html += "if(c._fsNext) c._fsHome.insertBefore(c,c._fsNext); else c._fsHome.appendChild(c);";
  html += "c._fsHome=null; c._fsNext=null;";
  html += "var ov=document.getElementById('tft-fs-overlay'); if(ov) ov.remove();";
  html += "document.removeEventListener('keydown',tftFsEsc);}";
  // TFT power / brightness controls (state also follows the device button: refreshed every 5 s)
  html += "function setTftState(d){";
  html += "var cb=document.getElementById('tft-power-toggle'); if(!cb) return; cb.checked=d.on;";
  html += "document.getElementById('tft-power-slider').style.background=d.on?'#28a745':'#555';";
  html += "document.getElementById('tft-power-knob').style.transform=d.on?'translateX(20px)':'translateX(0)';";
  html += "['dim','mid','full'].forEach(function(l){var b=document.getElementById('tft-br-'+l); var a=d.on&&d.level===l;";
  html += "b.style.background=a?'#007bff':''; b.style.color=a?'#fff':''; b.style.borderColor=a?'#007bff':'#555';});}";
  html += "function refreshTftState(){fetch('/api/tft-brightness').then(function(r){return r.json();}).then(setTftState).catch(function(){});}";
  html += "function toggleTftPower(){fetch('/api/tft-power',{method:'POST'}).then(function(){setTimeout(refreshTftState,300);}).catch(function(){});}";
  html += "function setTftBrightness(l){fetch('/api/tft-brightness?level='+l,{method:'POST'}).then(function(r){return r.json();}).then(setTftState).catch(function(){});}";
  html += "refreshTftState(); setInterval(refreshTftState,5000);";
  html += "function setTftTimeout(m){fetch('/api/tft-timeout?min='+m,{method:'POST'}).catch(function(){});}";
  html += "function setTftFlip(on){fetch('/api/tft-flip?on='+(on?1:0),{method:'POST'}).catch(function(){});}";
  html += "function tftInput(k){fetch('/api/tft-input?key='+k,{method:'POST'}).catch(function(){});}";
  html += "fetch('/api/tft-flip').then(function(r){return r.json();}).then(function(d){var c=document.getElementById('tft-flip'); if(c) c.checked=d.on;}).catch(function(){});";
  html += "fetch('/api/tft-timeout').then(function(r){return r.json();}).then(function(d){var s=document.getElementById('tft-timeout'); if(!s) return;";
  html += "if(![].some.call(s.options,function(o){return o.value==d.min;})){var o=document.createElement('option');o.value=d.min;o.text=d.min+' min';s.add(o);} s.value=d.min;}).catch(function(){});";
  // (script tag stays open: the DMR activity JS below continues in the same <script>, as with the OLED)

#else
  // Virtual OLED JavaScript
  html += "<script>";
  html += "var oledCanvas = document.getElementById('oled-canvas');";
  html += "var oledCtx = oledCanvas.getContext('2d');";
  html += "oledCtx.fillStyle = '#000';";
  html += "oledCtx.fillRect(0, 0, 256, 128);";
  html += "function renderOled(buf) {";
  html += "  var img = oledCtx.createImageData(128, 64);";
  html += "  for (var page = 0; page < 8; page++) {";
  html += "    for (var x = 0; x < 128; x++) {";
  html += "      var b = buf[page * 128 + x];";
  html += "      for (var bit = 0; bit < 8; bit++) {";
  html += "        var y = page * 8 + bit;";
  html += "        var on = (b >> bit) & 1;";
  html += "        var idx = (y * 128 + x) * 4;";
  html += "        img.data[idx] = on ? 0 : 0;";
  html += "        img.data[idx+1] = on ? 191 : 0;";
  html += "        img.data[idx+2] = on ? 255 : 0;";
  html += "        img.data[idx+3] = 255;";
  html += "      }";
  html += "    }";
  html += "  }";
  html += "  var tmp = document.createElement('canvas');";
  html += "  tmp.width = 128; tmp.height = 64;";
  html += "  tmp.getContext('2d').putImageData(img, 0, 0);";
  html += "  oledCtx.imageSmoothingEnabled = false;";
  html += "  oledCtx.drawImage(tmp, 0, 0, 256, 128);";
  html += "}";
  html += "function pollOled() {";
  html += "  fetch('/api/oled-framebuffer').then(function(r) { return r.arrayBuffer(); }).then(function(ab) {";
  html += "    renderOled(new Uint8Array(ab));";
  html += "  }).catch(function(){});";
  html += "}";
  html += "setInterval(pollOled, 500);";
  html += "pollOled();";
  // Full screen: reparent the live canvas into an overlay (same element/context, pollOled keeps
  // drawing into it) instead of duplicating the draw loop; moved back to its card on close.
  html += "function openOledFullscreen(){";
  html += "var c=document.getElementById('oled-canvas'); if(!c||c._fsHome) return;";
  html += "c._fsHome=c.parentNode; c._fsNext=c.nextSibling;";
  html += "var ov=document.createElement('div'); ov.id='oled-fs-overlay';";
  html += "ov.style.cssText='position:fixed;inset:0;background:rgba(0,0,0,0.92);z-index:9999;display:flex;align-items:center;justify-content:center;';";
  html += "ov.addEventListener('click',function(e){if(e.target===ov) closeOledFullscreen();});";
  html += "var cl=document.createElement('button'); cl.innerHTML='&times;';";
  html += "cl.style.cssText='position:absolute;top:16px;right:20px;background:none;border:none;color:#fff;font-size:2.2em;cursor:pointer;line-height:1;';";
  html += "cl.onclick=closeOledFullscreen;";
  html += "c.style.width='min(95vw, calc(95vh * 256 / 128))'; c.style.height='auto';";
  html += "ov.appendChild(cl); ov.appendChild(c); document.body.appendChild(ov);";
  html += "document.addEventListener('keydown',oledFsEsc);}";
  html += "function oledFsEsc(e){if(e.key==='Escape') closeOledFullscreen();}";
  html += "function closeOledFullscreen(){";
  html += "var c=document.getElementById('oled-canvas'); if(!c||!c._fsHome) return;";
  html += "c.style.width='256px'; c.style.height='128px';";
  html += "if(c._fsNext) c._fsHome.insertBefore(c,c._fsNext); else c._fsHome.appendChild(c);";
  html += "c._fsHome=null; c._fsNext=null;";
  html += "var ov=document.getElementById('oled-fs-overlay'); if(ov) ov.remove();";
  html += "document.removeEventListener('keydown',oledFsEsc);}";
  html += "function setOledToggleState(on) {";
  html += "  var cb = document.getElementById('oled-power-toggle'); if(!cb) return;";
  html += "  cb.checked = on;";
  html += "  var sl = document.getElementById('oled-power-slider');";
  html += "  var kn = document.getElementById('oled-power-knob');";
  html += "  if(sl) sl.style.background = on ? '#28a745' : '#555';";
  html += "  if(kn) kn.style.transform = on ? 'translateX(20px)' : 'translateX(0)';";
  html += "}";
  html += "function toggleOledPower(on) {";
  html += "  fetch('/api/oled-power', {method:'POST'}).then(function(r){return r.json();}).then(function(d){ setOledToggleState(d.on); }).catch(function(){});";
  html += "}";
  html += "fetch('/api/oled-power').then(function(r){return r.json();}).then(function(d){ setOledToggleState(d.on); }).catch(function(){});";
  html += "function setOledBrightnessState(level) {";
  html += "  var btns = {dim:'oled-br-dim',mid:'oled-br-mid',full:'oled-br-full'};";
  html += "  Object.keys(btns).forEach(function(k) {";
  html += "    var b = document.getElementById(btns[k]); if(!b) return;";
  html += "    b.style.background = (k === level) ? '#28a745' : '';";
  html += "    b.style.color      = (k === level) ? '#fff'    : '';";
  html += "    b.style.borderColor= (k === level) ? '#28a745' : '#555';";
  html += "  });";
  html += "}";
  html += "function setOledBrightness(level) {";
  html += "  fetch('/api/oled-brightness?level='+level, {method:'POST'}).then(function(r){return r.json();}).then(function(d){ setOledBrightnessState(d.level); }).catch(function(){});";
  html += "}";
  html += "fetch('/api/oled-brightness').then(function(r){return r.json();}).then(function(d){ setOledBrightnessState(d.level); }).catch(function(){});";

#endif
  // DMR activity JS — only injected when at least one voice mode is enabled
  if (anyVoiceModeEnabled) {
  html += "var dmrHistory = [];";
  html += "var dmrLoaded = false; var dmrErr = '';";
  html += getCountryFlagJS();
  html += "var onairCallsign = '';";
  html += "var onairStart = 0;";
  html += "var titleBase = '" + stationJs + "';";
  html += "var titleIdle = titleBase;";

  // Live On Air timer (ticks every second)
  html += "function fmtSec(s) { return Math.floor(s/60)+':'+(s%60<10?'0':'')+s%60; }";
  html += "setInterval(function() {";
  html += "  if (onairStart > 0) {";
  html += "    var elapsed = Math.floor((Date.now() - onairStart) / 1000);";
  html += "    var col = elapsed <= 120 ? 'var(--ok-color)' : elapsed <= 150 ? 'var(--warn-color)' : 'var(--bad-color)';";
  html += "    var txt = fmtSec(elapsed);";
  html += "    var timer = document.getElementById('onair-timer'); if(timer){timer.textContent=txt;timer.style.color=col;}";
  html += "    var liveDur = document.getElementById('live-dur'); if(liveDur){liveDur.textContent=txt;liveDur.style.color=col;}";
  html += "  }";
  html += "}, 1000);";

  // Callsign as a link to its QRZ.com page (new tab). Only a real callsign (letters and digits, 3-8
  // characters, at least one of each): a bare DMR ID or a POCSAG RIC stays plain text. Suffixes such as
  // /P, -ESP or the D-Star module letter after a space are left out of the link.
  html += "function qrzLink(cs) {";
  html += "  cs = cs || ''; var b = cs.trim().split(/[\\/\\s-]/)[0].toUpperCase();";
  html += "  if (!/^[A-Z0-9]{3,8}$/.test(b) || !/[A-Z]/.test(b) || !/[0-9]/.test(b)) return cs;";
  html += "  return '<a href=\"https://www.qrz.com/db/' + b + '\" target=\"_blank\" rel=\"noopener\" title=\"' + b + ' on QRZ.com\" style=\"color:inherit;text-decoration:none;\" onmouseover=\"this.style.textDecoration=\\'underline\\'\" onmouseout=\"this.style.textDecoration=\\'none\\'\">' + cs + '</a>';";
  html += "}";

  // Star: this callsign on the watch list (system_watchlist.h). Not for your own calls or a bare DMR ID.
  // The list is read once and after each change; no stars until then.
  html += "var watched = null, ownCall = '" + String(userCallsign) + "'.toUpperCase().split('-')[0];";
  html += R"WSTAR(
function watchLoad() { fetch('/api/watchlist').then(function(r) { if (!r.ok) throw 0; return r.json(); }).then(function(d) {
  watched = d.items.map(function(e) { return e.t; }); renderHistory(); }).catch(function() {}); }
function watchParts(cs) { return (cs || '').toUpperCase().trim().split(/[-\/ .]+/); }
function watchStar(h) {
  if (!watched || h.rf) return '';
  var p = watchParts(h.callsign), base = p.filter(function(x) { return /^[A-Z0-9]{3,8}$/.test(x) && /[A-Z]/.test(x) && /[0-9]/.test(x); })[0];
  if (!base || p.indexOf(ownCall) >= 0) return '';
  var full = h.callsign.toUpperCase().trim(), on = watched.filter(function(t) { return t === full || p.indexOf(t) >= 0; })[0];
  return ' <span role="button" onclick="watchToggle(\'' + (on ? encodeURIComponent(on).replace(/'/g, '%27') : base) + '\',' + !on + ')" title="' + (on ? 'On the watch list: click to remove' : 'Tell me when ' + base + ' is heard (watch list)') +
    '" style="cursor:pointer;padding:0 4px;font-weight:normal;' + (on ? 'color:var(--star-color)' : 'opacity:0.45') + '">' + (on ? '\u2605' : '\u2606') + '</span>';
}
function watchToggle(t, add) {
  fetch(add ? '/api/watchlist-add' : '/api/watchlist-del', {method: 'POST', headers: {'Content-Type': 'application/x-www-form-urlencoded'}, body: 'text=' + (add ? encodeURIComponent(t) : t)})
    .then(function(r) { return r.text().then(function(m) { if (!r.ok) alert(m); watchLoad(); }); }).catch(function() { alert('No answer from the hotspot.'); });
}
watchLoad();
)WSTAR";

  // Render history table
  html += "function renderHistory() {";
  html += "  var minDur = parseInt(document.getElementById('dur-filter').value, 10);";
  html += "  var tbody = document.getElementById('call-history-body');";
  html += "  if (!tbody) return;";
  html += "  var filtered = dmrHistory.filter(function(h, i) {";
  html += "    var isActiveLive = (i === 0 && onairStart > 0 && h.duration === 0);";
  html += "    return isActiveLive || h.duration >= minDur;";
  html += "  });";
  html += "  if (filtered.length === 0) {";
  html += "    tbody.innerHTML = '<tr><td colspan=\"9\" style=\"padding:8px 6px;color:var(--text-secondary);\">'+(!dmrLoaded?'Loading... (no answer from the hotspot yet, retrying' + (dmrErr ? ': ' + dmrErr : '') + ')':dmrHistory.length===0?'No calls yet':'No calls match filter')+'</td></tr>';";
  html += "    return;";
  html += "  }";
  html += "  var rows = '';";
  html += "  for (var i = 0; i < filtered.length; i++) {";
  html += "    var h = filtered[i];";
  html += "    var isLive = (i === 0 && onairStart > 0 && onairCallsign && h.callsign === onairCallsign && h.duration === 0);";
  html += "    var bg = isLive ? 'background:rgba(220,53,69,0.07);' : (i%2===0 ? '' : 'background:rgba(128,128,128,0.05);');";
  html += "    var durHtml, durStyle;";
  html += "    if (isLive) {";
  html += "      var el0 = Math.floor((Date.now() - onairStart) / 1000);";
  html += "      var lc = el0 <= 120 ? 'var(--ok-color)' : el0 <= 150 ? 'var(--warn-color)' : 'var(--bad-color)';";
  html += "      durHtml = '<span id=\"live-dur\" style=\"color:'+lc+';font-weight:bold;\">'+fmtSec(el0)+'</span>';";
  html += "      durStyle = 'padding:4px 6px;white-space:nowrap;';";
  html += "    } else {";
  html += "      durHtml = (h.duration > 0) ? fmtSec(h.duration) : '-';";
  html += "      durStyle = 'padding:4px 6px;color:var(--text-secondary);white-space:nowrap;';";
  html += "    }";
  html += "    rows += '<tr style=\"' + bg + '\">';";
  html += "    rows += '<td style=\"padding:4px 6px;color:var(--text-secondary);white-space:nowrap;\">' + (h.time||'') + (isLive ? ' <span style=\"color:var(--bad-color);font-size:0.7em;\">&#9679;</span>' : '') + '</td>';";
  html += "    rows += '<td style=\"'+durStyle+'\">' + durHtml + '</td>';";
  // BER: green < 1 %, orange < 3 %, red above
  html += "    var berHtml = '';";
  html += "    if (h.ber !== null && h.ber !== undefined) { var bc = h.ber < 1 ? 'var(--ok-color)' : h.ber < 3 ? 'var(--warn-color)' : 'var(--bad-color)'; berHtml = '<span style=\"color:'+bc+';\">' + h.ber.toFixed(1) + '%</span>'; }";
  html += "    rows += '<td style=\"padding:4px 6px;white-space:nowrap;\">' + berHtml + '</td>';";
  // Loss (network calls): green < 1 %, orange < 5 %, red above
  html += "    var lossHtml = '';";
  html += "    if (h.loss !== null && h.loss !== undefined) { var lcl = h.loss < 1 ? 'var(--ok-color)' : h.loss < 5 ? 'var(--warn-color)' : 'var(--bad-color)'; lossHtml = '<span style=\"color:'+lcl+';\">' + h.loss.toFixed(1) + '%</span>'; }";
  html += "    rows += '<td style=\"padding:4px 6px;white-space:nowrap;\">' + lossHtml + '</td>';";
  html += "    var flag = countryFlag(h.country||'');";
  html += "    var flagHtml = flag ? '<span title=\"'+(h.country||'')+'\" style=\"cursor:default;\">'+flag+'</span> ' : '';";
  html += "    rows += '<td style=\"padding:4px 6px;font-weight:bold;\">' + flagHtml + qrzLink(h.callsign) + watchStar(h) + '</td>';";
  // TG column: destination + direction (RF = from the user's radio, NET = from BrandMeister)
  html += "    var dir = h.rf ? '<span style=\"background:#28a745;color:#fff;border-radius:3px;padding:0 4px;font-size:0.75em;margin-left:4px;\">RF</span>' : '<span style=\"background:#6c757d;color:#fff;border-radius:3px;padding:0 4px;font-size:0.75em;margin-left:4px;\">NET</span>';";
  html += "    var tg = (h.mode && h.mode !== 'dmr') ? '<span style=\"background:#6f42c1;color:#fff;border-radius:3px;padding:0 4px;font-size:0.75em;margin-right:4px;\">' + h.mode.toUpperCase() + '</span>' + (h.dest||'') : h.tg ? ((h.group ? 'TG ' : '') + h.tg) : '';";
  // BrandMeister talkgroup name (system_tgdir.cpp), cut to keep the column narrow; full name on hover
  html += "    if (h.tgn) { var te = function(x){return String(x).replace(/[&<>\"']/g, function(c){return {'&':'&amp;','<':'&lt;','>':'&gt;','\"':'&quot;',\"'\":'&#39;'}[c];});}; tg += ' <span title=\"' + te(h.tgn) + '\" style=\"opacity:0.7;\">' + (h.tgn.length > 18 ? te(h.tgn.substring(0, 17)) + '&hellip;' : te(h.tgn)) + '</span>'; }";
  html += "    rows += '<td style=\"padding:4px 6px;\">' + (h.name||'') + '</td>';";
  html += "    rows += '<td style=\"padding:4px 6px;\">' + placeStr(h,true) + '</td>';";
  html += "    rows += '<td style=\"padding:4px 6px;\">' + (h.country||'') + '</td>';";
  html += "    rows += '<td style=\"padding:4px 6px;white-space:nowrap;\">' + tg + dir + '</td>';";
  html += "    rows += '</tr>';";
  html += "  }";
  html += "  tbody.innerHTML = rows;";
  html += "}";
  html += "var durFilter = document.getElementById('dur-filter');";
  html += "var savedDur = localStorage.getItem('durFilter');";
  html += "if (savedDur !== null) { durFilter.value = savedDur; }";
  html += "durFilter.addEventListener('change', function() {";
  html += "  localStorage.setItem('durFilter', durFilter.value);";
  html += "  renderHistory();";
  html += "});";

  // DMR activity poll
  // Self-scheduling: the next request starts 2 s after the previous one ended, never overlapping
  html += "function pollDmrActivity() {";
  html += "  var ac = new AbortController(); var to = setTimeout(function(){ac.abort();}, 10000);";
  html += "  fetch('/api/dmr-activity', {signal: ac.signal}).then(function(r){if(!r.ok) throw new Error('HTTP '+r.status); return r.json();}).then(function(d){";
  html += "    dmrLoaded = true;";
  // On Air badge
  html += "    var badge = document.getElementById('onair-badge');";
  html += "    if (badge) {";
  html += "      if (d.active && d.current.rf) { badge.textContent='RF \u2192 NET'; badge.style.background='#28a745'; badge.style.fontSize='1.1em'; badge.style.padding='6px 20px'; }";
  html += "      else if (d.active) { badge.textContent='ON AIR'; badge.style.background='#dc3545'; badge.style.fontSize='1.1em'; badge.style.padding='6px 20px'; }";
  html += "      else          { badge.textContent='IDLE';   badge.style.background='#555';    badge.style.fontSize='1.1em'; badge.style.padding='6px 20px'; }";
  html += "    }";
  html += "    document.title = (d.active && d.current.callsign) ? '>>' + d.current.callsign + '<< - ' + titleBase : titleIdle;";
  // On Air timer: reset on new callsign, clear on IDLE
  html += "    var c = d.current;";
  html += "    if (d.active && c.callsign && c.callsign !== onairCallsign) {";
  html += "      onairCallsign = c.callsign;";
  html += "      onairStart = Date.now() - (d.elapsed || 0) * 1000;";
  html += "      var initSec = d.elapsed || 0;";
  html += "      var col = initSec <= 120 ? 'var(--ok-color)' : initSec <= 150 ? 'var(--warn-color)' : 'var(--bad-color)';";
  html += "      var timer=document.getElementById('onair-timer'); if(timer){timer.textContent=fmtSec(initSec);timer.style.color=col;}";
  html += "    } else if (!d.active && onairCallsign !== '') {";
  html += "      onairCallsign = '';";
  html += "      onairStart = 0;";
  html += "      var timer=document.getElementById('onair-timer'); if(timer)timer.textContent='';";
  html += "    }";
  // Current call info — card glow + info line
  html += "    var loc = placeStr(c);";
  html += "    var card = document.getElementById('onair-card');";
  html += "    if(card) {";
  html += "      var gc = (d.active && c.rf) ? '#28a745' : '#dc3545', gs = (d.active && c.rf) ? 'rgba(40,167,69,0.25)' : 'rgba(220,53,69,0.25)';";
  html += "      card.style.borderColor = d.active ? gc : '';";
  html += "      card.style.boxShadow   = d.active ? '0 0 0 1px '+gc+',0 4px 24px '+gs : '';";
  html += "    }";
  html += "    var info = document.getElementById('onair-info');";
  html += "    if(info) {";
  html += "      if(d.active && c.callsign) {";
  html += "        var flag = countryFlag(c.country||'');";
  html += "        var ih = '';";
  html += "        if(flag) ih += '<span style=\"font-size:2.2em;line-height:1;\" title=\"'+(c.country||'')+'\">'+flag+'</span>';";
  html += "        ih += '<span style=\"font-size:1.6em;font-weight:bold;letter-spacing:2px;color:var(--text-primary);\">'+qrzLink(c.callsign)+'</span>';";
  html += "        if(c.name) ih += '<span style=\"color:var(--text-secondary);padding:0 4px;\">·</span><span style=\"font-size:1em;\">'+c.name+'</span>';";
  html += "        if(loc)    ih += '<span style=\"color:var(--text-secondary);padding:0 4px;\">·</span><span style=\"font-size:0.9em;color:var(--text-secondary);\">'+loc+'</span>';";
  html += "        if(c.mode && c.mode !== 'dmr') ih += '<span style=\"color:var(--text-secondary);padding:0 4px;\">·</span><span style=\"background:#6f42c1;color:#fff;border-radius:3px;padding:0 6px;font-size:0.8em;\">'+c.mode.toUpperCase()+'</span> <span style=\"font-size:0.9em;\">'+(c.dest||'')+'</span>';";
  html += "        info.innerHTML = ih;";
  html += "      } else { info.innerHTML = ''; }";
  html += "    }";
  // Update history and re-render
  html += "    dmrHistory = d.history || [];";
  html += "    renderHistory();";
  html += "  }).catch(function(e){ dmrErr = (e && e.name === 'AbortError') ? 'timeout after 10 s' : (e && e.message) || 'error'; if (!dmrLoaded) renderHistory(); }).then(function(){";
  html += "    clearTimeout(to);";
  html += "    if (window.tftLiveStart) window.tftLiveStart();";
  html += "    setTimeout(pollDmrActivity, 2000);";
  html += "  });";
  html += "}";
  html += "pollDmrActivity();";
  } // end anyVoiceModeEnabled JS block

  // POCSAG TX history polling
  html += "function pollPocsagTx() {";
  html += "  fetch('/api/pocsag-tx-history').then(function(r){return r.json();}).then(function(d){";
  html += "    var cnt = document.getElementById('pocsag-count'); if(cnt) cnt.textContent = d.count+' / 15';";
  html += "    var tbody = document.getElementById('pocsag-tx-body'); if(!tbody) return;";
  html += "    if (!d.items || d.items.length===0) { tbody.innerHTML='<tr><td colspan=\"3\" style=\"padding:8px 6px;color:var(--text-secondary);\">No messages yet</td></tr>'; return; }";
  html += "    var rows='';";
  html += "    for(var i=0;i<d.items.length;i++){";
  html += "      var p=d.items[i]; var bg=(i%2===0)?'':'background:rgba(128,128,128,0.05);';";
  html += "      rows+='<tr style=\"'+bg+'\"><td style=\"padding:4px 6px;color:var(--text-secondary);white-space:nowrap;\">'+(p.time||'')+'</td>';";
  html += "      rows+='<td style=\"padding:4px 6px;font-weight:bold;white-space:nowrap;\">'+(p.ric||'')+'</td>';";
  html += "      rows+='<td style=\"padding:4px 6px;word-break:break-word;\">'+(p.msg||'')+'</td></tr>';";
  html += "    }";
  html += "    tbody.innerHTML=rows;";
  html += "  }).catch(function(){});";
  html += "}";
  html += "setInterval(pollPocsagTx, 5000);";
  html += "pollPocsagTx();";

  // POCSAG queue polling
  html += "function pollPocsagQueue() {";
  html += "  fetch('/api/pocsag-queue').then(function(r){return r.json();}).then(function(d){";
  html += "    var st=document.getElementById('queue-status'); if(st) st.textContent=d.count+' / '+d.capacity;";
  html += "    var tbody=document.getElementById('pocsag-queue-body'); if(!tbody) return;";
  html += "    if(!d.items||d.items.length===0){tbody.innerHTML='<tr><td colspan=\"2\" style=\"padding:8px 6px;color:var(--text-secondary);\">Queue empty</td></tr>';return;}";
  html += "    var rows='';";
  html += "    for(var i=0;i<d.items.length;i++){";
  html += "      var q=d.items[i]; var bg=(i%2===0)?'':'background:rgba(128,128,128,0.05);';";
  html += "      rows+='<tr style=\"'+bg+'\"><td style=\"padding:4px 6px;font-weight:bold;white-space:nowrap;\">'+(q.ric||'')+'</td>';";
  html += "      rows+='<td style=\"padding:4px 6px;word-break:break-word;\">'+(q.msg||'')+'</td></tr>';";
  html += "    }";
  html += "    tbody.innerHTML=rows;";
  html += "  }).catch(function(){});";
  html += "}";
  html += "setInterval(pollPocsagQueue, 3000);";
  html += "pollPocsagQueue();";

  // DAPNET received message history polling
  html += "function pollDapnetHistory() {";
  html += "  var tbody=document.getElementById('dapnet-hist-body'); if(!tbody) return;";
  html += "  fetch('/api/dapnet-history').then(function(r){return r.json();}).then(function(d){";
  html += "    var cnt=document.getElementById('dapnet-hist-count'); if(cnt) cnt.textContent=d.count+' / 15';";
  html += "    if(!d.items||d.items.length===0){tbody.innerHTML='<tr><td colspan=\"3\" style=\"padding:8px 6px;color:var(--text-secondary);\">No messages yet</td></tr>';return;}";
  html += "    var rows='';";
  html += "    for(var i=d.items.length-1;i>=0;i--){";
  html += "      var m=d.items[i]; var bg=(i%2===0)?'':'background:rgba(128,128,128,0.05);';";
  html += "      rows+='<tr style=\"'+bg+'\">';";
  html += "      rows+='<td style=\"padding:4px 6px;white-space:nowrap;\">'+m.time+'</td>';";
  html += "      rows+='<td style=\"padding:4px 6px;font-weight:bold;\">'+m.ric+'</td>';";
  html += "      rows+='<td style=\"padding:4px 6px;word-break:break-word;\">'+m.msg+'</td>';";
  html += "      rows+='</tr>';";
  html += "    }";
  html += "    tbody.innerHTML=rows;";
  html += "  }).catch(function(){});";
  html += "}";
  html += "setInterval(pollDapnetHistory, 10000);";
  html += "pollDapnetHistory();";

  // Service status polling
  html += "function renderStatusList(listId, items, order) {";
  html += "  var list = document.getElementById(listId); if(!list) return;";
  html += "  if (order) {";
  html += "    items.sort(function(a,b){ return order.indexOf(a.id) - order.indexOf(b.id); });";
  html += "  } else {";
  html += "    items.sort(function(a,b){";
  html += "      function pri(m){ if(!m.enabled)return 3; if(m.nomodem||m.unread112)return -1; if(m.unread)return 0; if('connected'in m&&!m.connected)return 0; if('connected'in m&&m.connected)return 1; return 2; }";
  html += "      var d=pri(a)-pri(b); return d!==0?d:a.label.localeCompare(b.label);";
  html += "    });";
  html += "  }";
  html += "  var h='';";
  html += "  for(var i=0;i<items.length;i++){";
  html += "    var m=items[i]; var col,txt; var soon = ('implemented' in m) && !m.implemented;";
  html += "    if(soon){ col='#333'; txt='NOT YET'; }";
  html += "    else if(!m.enabled){ col='#555'; txt='DISABLED'; }";
  html += "    else if(m.nomodem){ col='#dc3545'; txt='NO MODEM'; }";
  html += "    else if(m.badpass){ col='#dc3545'; txt='WRONG PASSWORD'; }";
  html += "    else if(m.unread112){ col='#dc3545'; txt='112 NEW'; }";
  html += "    else if(m.unread){ col=m.unreadHome?'#0d6efd':'#fd7e14'; txt=m.unread+' NEW'; }";
  html += "    else if('connected'in m&&!m.connected){ col='#fd7e14'; txt='NOT CONNECTED'; }";
  html += "    else if('connected'in m&&m.connected&&m.softap){ col='#17a2b8'; txt='SOFTAP'; }";
  html += "    else if('connected'in m&&m.connected){ col='#28a745'; txt='CONNECTED'; }";
  html += "    else{ col='#28a745'; txt='ENABLED'; }";
  html += "    h+='<div style=\"display:flex;align-items:center;justify-content:space-between;' + (soon?'opacity:0.55;':'') + '\">';";
  html += "    h+='<span style=\"font-weight:bold;font-size:0.9em;\">'+m.label+(soon?' <span style=\"font-weight:normal;font-size:0.85em;\">(not implemented yet)</span>':'')+'</span>';";
  html += "    h+='<span style=\"font-size:0.75em;font-weight:bold;padding:2px 10px;border-radius:12px;background:'+col+';color:#fff;\">'+txt+'</span>';";
  html += "    h+='</div>';";
  html += "  }";
  html += "  list.innerHTML=h;";
  html += "}";
  html += "function pollServiceStatus() {";
  html += "  fetch('/api/service-status').then(function(r){return r.json();}).then(function(d){";
  html += "    renderStatusList('service-status-list', d);";
  html += "  }).catch(function(){});";
  html += "}";
  html += "setInterval(pollServiceStatus, 5000);";
  html += "pollServiceStatus();";

  // Mode status polling
  html += "function pollModeStatus() {";
  html += "  fetch('/api/mode-status').then(function(r){return r.json();}).then(function(d){";
  html += "    var pocsag = d.filter(function(m){ return m.id === 'pocsag'; });";
  html += "    var voice = d.filter(function(m){ return m.id !== 'pocsag'; });";
  html += "    renderModeCard(voice);";
  html += "    renderStatusList('mode-status-pocsag', pocsag);";
  html += "  }).catch(function(){});";
  html += "}";
  // Modes grouped by the radio they are for (keys of /api/mode-core = ids of /api/mode-status);
  // a mode missing here (a new one) lands in "Other"
  html += R"JS(
var MODE_GROUPS=[['DMR radio',['dmr','dmr2ysf','dmr2nxdn']],['Yaesu C4FM',['ysf','ysf2dmr','ysf2nxdn','ysf2p25']],
  ['NXDN radio',['nxdn','nxdn2dmr','nxdn2ysf']],['P25 radio',['p25','p252ysf']],['D-Star / M17',['dstar','m17']]];
function modeGroupsFor(keys){
  var g=[],seen={};
  MODE_GROUPS.forEach(function(x){ var k=x[1].filter(function(id){ return keys.indexOf(id)>=0; });
    k.forEach(function(id){ seen[id]=1; }); if(k.length) g.push([x[0],k]); });
  var rest=keys.filter(function(id){ return !seen[id]; }); if(rest.length) g.push(['Other',rest]);
  return g;
}
function renderModeCard(items){
  // "YSF" as in the Active mode list: the Yaesu C4FM group name already says C4FM
  items.forEach(function(m){ if(m.id==='ysf') m.label='YSF'; });
  var by={},keys=[]; items.forEach(function(m){ by[m.id]=m; keys.push(m.id); });
  var act=items.filter(function(m){ return m.enabled; });
  if(act.length) renderStatusList('mode-status-active',act);
  else document.getElementById('mode-status-active').innerHTML="<span style='font-size:0.9em;color:var(--text-secondary);'>No voice mode active (Off)</span>";
  var h='';
  modeGroupsFor(keys).forEach(function(g){
    var c='';
    g[1].forEach(function(id){ var m=by[id]; if(m.enabled) return;
      var soon=('implemented' in m)&&!m.implemented;
      c+="<span data-k='"+id+"' "+(soon?"title='Not implemented yet' style='opacity:0.4;":"onclick='pickMode(this)' title='Make this the active mode' style='cursor:pointer;")+
         "font-size:0.78em;padding:2px 9px;border-radius:12px;border:1px solid var(--border-color);color:var(--text-secondary);white-space:nowrap;'>"+m.label+"</span>"; });
    // The group name on its own line: the chips get the whole card width
    if(c) h+="<div><div style='font-size:0.78em;color:var(--text-secondary);margin-bottom:4px;'>"+g[0]+
             "</div><div style='display:flex;flex-wrap:wrap;gap:5px;'>"+c+"</div></div>";
  });
  document.getElementById('mode-status-list').innerHTML=h;
}
function pickMode(el){
  var k=el.getAttribute('data-k');
  uiConfirm('Make '+el.textContent+' the active mode?',function(){
    var s=document.getElementById('active-mode'); if(s) s.value=k;
    selectMode(k);
  });
}
function pollModeCore() {
  fetch('/api/mode-core').then(function(r){return r.json();}).then(function(d){
    var s=document.getElementById('active-mode'); if(!s||document.activeElement===s) return;
    var name={},keys=[]; d.modes.forEach(function(m){ if(m.implemented){ name[m.key]=m.name; keys.push(m.key); } });
    var o='';
    modeGroupsFor(keys).forEach(function(g){ o+='<optgroup label="'+g[0]+'">';
      g[1].forEach(function(k){ o+='<option value="'+k+'">'+name[k]+'</option>'; }); o+='</optgroup>'; });
    o+='<option value="off">Off</option>';
    if(s.getAttribute('data-o')!==o){ s.innerHTML=o; s.setAttribute('data-o',o); } s.value=d.active;
  }).catch(function(){});
}
)JS";
  html += "function selectMode(m) {";
  html += "  fetch('/api/mode-select',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:'mode='+m}).then(function(){setTimeout(function(){pollModeStatus();pollModeCore();},2500);});";
  html += "}";
  html += "setInterval(pollModeStatus, 5000);";
  html += "pollModeStatus();";
  html += "setInterval(pollModeCore, 5000);";
  html += "pollModeCore();";

  html += "</script>";

  html += "</div>";
  html += getFooter();
  html += "</body></html>";

  return html;
}

#endif // WEB_MAIN_H
