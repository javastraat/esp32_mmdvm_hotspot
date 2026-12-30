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
 * Navigation Bar Component with Dropdown Menu and Dark/Light Mode Toggle
 */

#ifndef WEB_NAVIGATION_H
#define WEB_NAVIGATION_H

#include <Arduino.h>
#include "include/config.h"
#include "src/system/system_quiet.h"   // clock in the bar
#include "src/web/include/utils.h"   // htmlEscape (callsign in the phone menu bar)

extern String userCallsign;
extern bool sdcardEnabled;
extern int    settingsSaveFailures;    // last saveSettings(): number of failed NVS writes
extern String settingsSaveFailedKey;
extern bool   fwBannerEnabled;          // firmware update banner (Firmware page switch)

String getNavigation(String currentPage = "home", String currentTime = "") {
  String nav = getSharedStyles();
  // Navigation HTML
  nav += "<nav class='navbar' id='navbar'>";
  // Phones (<= 700px): only the callsign and a hamburger button in the bar; the button opens
  // .nav-panel (menu + icons) as a full-width list. Wider screens: both are hidden, the bar is as before.
  nav += "<a href='/' class='nav-brand-m'>" + htmlEscape(userCallsign) + "</a>";
  nav += "<button class='nav-burger' onclick='toggleNavPanel(event)' title='Menu' aria-label='Menu'>&#9776;</button>";
  nav += "<div class='nav-panel'>";
  nav += "<div class='nav-menu'>";
  
  // Home link
  nav += "<div class='nav-item'>";
  nav += "<a href='/' class='nav-link" + String(currentPage == "home" ? " active" : "") + "'>Home</a>";
  nav += "</div>";

  // Live View link
  nav += "<div class='nav-item'>";
  nav += "<a href='/live' class='nav-link" + String(currentPage == "live" ? " active" : "") + "'>Live View</a>";
  nav += "</div>";

  // Dropdown menu
  nav += "<div class='nav-item dropdown' id='menuDropdown'>";
  nav += "<div class='nav-link dropdown-toggle' onclick='toggleDropdown()'>Menu</div>";
  nav += "<div class='dropdown-menu'>";
  // nav += "<a href='/system-serialmonitor'>Serial Monitor</a>";
  // nav += "<a href='/system-status'>System Status</a>";
  // nav += "<a href='/system-info'>System Info</a>";
  
  //Submenu Info
  nav += "<div class='dropdown-submenu' onclick='toggleSubmenu(event)'>";
  nav += "<span>Information</span>";
  nav += "<div class='dropdown-submenu-menu'>";
  nav += "<a href='/system-serialmonitor'>Serial Monitor</a>";
  nav += "<a href='/system-status'>System Status</a>";
  nav += "<a href='/system-info'>System Info</a>";
  nav += "<a href='/system-bands'>Band Conditions</a>";
  nav += "<a href='/license'>License</a>";
  nav += "</div>";
  nav += "</div>";
  
  // Submenu Mode Config
  nav += "<div class='dropdown-submenu' onclick='toggleSubmenu(event)'>";
  nav += "<span>Modes</span>";
  nav += "<div class='dropdown-submenu-menu'>";
  //nav += "<a href='/mode-select'>Mode Selection</a>";
  nav += "<a href='/mode-dmr'>DMR Mode</a>";
  nav += "<a href='/mode-dstar'>D-Star Mode</a>";
  nav += "<a href='/mode-ysf'>YSF / C4FM Mode</a>";
  nav += "<a href='/mode-m17'>M17 Mode</a>";
  nav += "<a href='/mode-nxdn'>NXDN Mode</a>";
  nav += "<a href='/mode-p25'>P25 Mode</a>";
  nav += "<a href='/mode-pocsag'>POCSAG Mode</a>";
  nav += "</div>";
  nav += "</div>";

  // Submenu Cross Modes: the radio in one mode, the network in another (no vocoder)
  nav += "<div class='dropdown-submenu' onclick='toggleSubmenu(event)'>";
  nav += "<span>Cross Modes</span>";
  nav += "<div class='dropdown-submenu-menu'>";
  nav += "<a href='/mode-ysf2dmr'>C4FM &gt; DMR</a>";     // grouped by the radio: C4FM, NXDN, P25, DMR
  nav += "<a href='/mode-ysf2nxdn'>C4FM &gt; NXDN</a>";
  nav += "<a href='/mode-ysf2p25'>C4FM &gt; P25</a>";
  nav += "<a href='/mode-nxdn2dmr'>NXDN &gt; DMR</a>";
  nav += "<a href='/mode-nxdn2ysf'>NXDN &gt; YSF</a>";
  nav += "<a href='/mode-p252ysf'>P25 &gt; YSF</a>";
  nav += "<a href='/mode-dmr2ysf'>DMR &gt; YSF</a>";
  nav += "<a href='/mode-dmr2nxdn'>DMR &gt; NXDN</a>";
  nav += "</div>";
  nav += "</div>";
  
  //Submenu Network Config
  nav += "<div class='dropdown-submenu' onclick='toggleSubmenu(event)'>";
  nav += "<span>Network</span>";
  nav += "<div class='dropdown-submenu-menu'>";
  nav += "<a href='/system-wifi'>WiFi Config</a>";
  nav += "<a href='/system-network'>Network Config</a>";
  nav += "<a href='/service-wireguard'>WireGuard VPN</a>";
  nav += "<a href='/service-espnow'>UniversalMesh</a>";
  nav += "</div>";
  nav += "</div>";

  //Submenu Services
  nav += "<div class='dropdown-submenu' onclick='toggleSubmenu(event)'>";
  nav += "<span>Messaging</span>";
  nav += "<div class='dropdown-submenu-menu'>";
  nav += "<a href='/service-dapnet'>DAPNET Config</a>";
  nav += "<a href='/service-hampager'>HamPager Config</a>";
  nav += "<a href='/service-telegram'>Telegram Config</a>";
  nav += "<a href='/service-watchlist'>Watch List</a>";
  nav += "<a href='/service-nets'>Net Reminder</a>";
  nav += "<a href='/service-mqtt'>MQTT Config</a>";
  nav += "</div>";
  nav += "</div>";
  
  //Submenu Settings Config
  nav += "<div class='dropdown-submenu' onclick='toggleSubmenu(event)'>";
  nav += "<span>Settings</span>";
  nav += "<div class='dropdown-submenu-menu'>";
  if (userCallsign == DMR_CALLSIGN)        // only while not set up yet; afterwards linked from Hotspot Config
    nav += "<a href='/setup'>Setup Wizard</a>";
  nav += "<a href='/system-hotspot'>Hotspot Config</a>";
  nav += "<a href='/system-modem'>Modem Settings</a>";
  nav += "<a href='/system-hardware'>Hardware Settings</a>";
  nav += "</div>";
  nav += "</div>";
  

  //Admin Settings Config
  nav += "<div class='dropdown-submenu' onclick='toggleSubmenu(event)'>";
  nav += "<span>System</span>";
  nav += "<div class='dropdown-submenu-menu'>";
  if (sdcardEnabled) {
    nav += "<a href='/system-sdcard'>SD Card</a>";
    nav += "<a href='/system-database'>DMR Database</a>";
  }
  nav += "<a href='/system-littlefs'>LittleFS</a>";
  nav += "<a href='/system-lists'>Server Lists</a>";
  nav += "<a href='/system-firmware'>Firmware</a>";
  nav += "<a href='/system-backup'>Backup/Restore</a>";
  nav += "<a href='/system-extra'>Extras</a>";
  nav += "<a href='/system-admin'>Administration</a>";
  nav += "</div>";
  nav += "</div>";
  

  nav += "</div>";
  nav += "</div>";
  
  nav += "</div>";
  
  // Round buttons: right side of the bar, on phones a row at the bottom of the menu panel
  nav += "<div class='nav-icons'>";
  // Quiet hours (Hotspot Config): a clock while they are switched on, grey, or yellow when it is quiet now
  {
    QuietHours q = quietHoursGet();
    char from[8], to[8];
    quietText(q.from, from, sizeof(from));
    quietText(q.to, to, sizeof(to));
    nav += "<button class='theme-toggle' id='quietIcon' style='display:none' onclick=\"location.href='/system-hotspot#quiet'\">&#128338;</button>";
    nav += "<script>function quietIcon(d){var b=document.getElementById('quietIcon');b.style.display=d.on?'':'none';"
           "b.style.background=d.now?'#ffc107':'';b.style.filter=d.now?'':'grayscale(1)';b.style.opacity=d.now?'':'0.6';"
           "b.title='Quiet hours '+d.from+' - '+d.to+(d.now?': it is quiet now':'');}";
    nav += "quietIcon({on:" + String(q.on ? "true" : "false") + ",now:" + String(quietHoursNow() ? "true" : "false") + ",from:'" + String(from) + "',to:'" + String(to) + "'});";
    if (q.on)                                  // the page can stay open for hours
      nav += "setInterval(function(){fetch('/api/quiet-hours').then(function(r){return r.json();}).then(quietIcon).catch(function(){});},60000);";
    nav += "</script>";
  }
  // Web player (/player): on a computer in its own small window (the same window is reused from every page);
  // on a phone in the same tab, so the back button / gesture brings you back (a phone has no small windows)
  nav += "<button class='theme-toggle' onclick='openPlayer()' "
         "title='Player: listen in the browser'>&#128266;</button>";
  // Theme toggle button
  nav += "<button class='theme-toggle' onclick='toggleTheme()' title='Toggle Dark/Light Mode'>";
  nav += "<span id='themeIcon'>&#127769;</span>";  // Moon emoji
  nav += "</button>";
  nav += "<button class='theme-toggle' onclick='logoutNow()' title='Log out'>&#128274;</button>";
  nav += "</div>";   // nav-icons
  nav += "</div>";   // nav-panel

  nav += "</nav>";
  
  // JavaScript for dropdown and theme toggle
  nav += "<script>";
  
  // Dropdown toggle
  nav += "function toggleDropdown(){";
  nav += "document.getElementById('menuDropdown').classList.toggle('active');";
  nav += "}";
  nav += "document.addEventListener('click',function(e){";
  nav += "if(!e.target.closest('.dropdown')){document.getElementById('menuDropdown').classList.remove('active');}";
  nav += "if(!e.target.closest('.navbar')){document.getElementById('navbar').classList.remove('open');}";
  nav += "});";
  nav += "function openPlayer(){if(window.matchMedia('(max-width:700px)').matches)location.href='/player';"
         "else window.open('/player','hsplayer','width=440,height=470');}";
  // Hamburger (phones): open/close the menu panel
  nav += "function toggleNavPanel(e){e.stopPropagation();document.getElementById('navbar').classList.toggle('open');}";
  nav += "function logoutNow(){ fetch('/api/logout',{method:'POST'}).then(function(){ location.reload(); }); }";
  
  // Submenu toggle — close any other open submenus before opening the clicked one
  nav += "function toggleSubmenu(e){";
  nav += "e.stopPropagation();";
  nav += "var clicked=e.currentTarget;";
  nav += "document.querySelectorAll('.dropdown-submenu.active').forEach(function(el){";
  nav += "if(el!==clicked)el.classList.remove('active');";
  nav += "});";
  nav += "clicked.classList.toggle('active');";
  nav += "}";
  
  // Theme toggle
  nav += "function toggleTheme(){";
  nav += "const html=document.documentElement;";
  nav += "const currentTheme=html.getAttribute('data-theme');";
  nav += "const newTheme=currentTheme==='dark'?'light':'dark';";
  nav += "html.setAttribute('data-theme',newTheme);";
  nav += "localStorage.setItem('theme',newTheme);";
  nav += "var icon=document.getElementById('themeIcon'); if(icon) icon.innerHTML=newTheme==='dark'?'&#9728;':'&#127769;';";
  nav += "}";
  
  // Load saved theme on page load
  nav += "window.addEventListener('DOMContentLoaded',function(){";
  nav += "const savedTheme=localStorage.getItem('theme')||'light';";
  nav += "document.documentElement.setAttribute('data-theme',savedTheme);";
  nav += "var icon=document.getElementById('themeIcon'); if(icon) icon.innerHTML=savedTheme==='dark'?'&#9728;':'&#127769;';";
  nav += "});";

  // Inline dialogs for every page, instead of the browser's alert() / confirm() / prompt().
  // Own names: most pages still define their own showAlert / showConfirm, those stay as they are.
  // The text is set as text (not HTML), line breaks (\n) are kept.
  nav += "function uiModal(msg,btns,input){";
  nav += "var o=document.createElement('div');o.className='modal-overlay';";
  nav += "var b=document.createElement('div');b.className='modal-box';";
  nav += "var h=document.createElement('h4');h.style.whiteSpace='pre-line';h.textContent=msg;b.appendChild(h);";
  nav += "var inp=null;if(input){inp=document.createElement('input');inp.type='text';b.appendChild(inp);}";
  nav += "var row=document.createElement('div');row.className='modal-buttons';";
  nav += "function close(){if(o.parentNode)o.parentNode.removeChild(o);}";
  nav += "btns.forEach(function(d){var e=document.createElement('button');e.textContent=d[0];e.className='btn '+d[1];";
  nav += "e.onclick=function(){close();if(d[2])d[2](inp?inp.value:undefined);};row.appendChild(e);});";
  nav += "b.appendChild(row);o.appendChild(b);document.body.appendChild(o);";
  nav += "if(inp){inp.focus();inp.onkeydown=function(ev){if(ev.key==='Enter')row.firstChild.click();};}}";
  nav += "function uiAlert(msg,onOk){uiModal(msg,[['OK','btn-primary',onOk]]);}";
  nav += "function uiConfirm(msg,onYes){uiModal(msg,[['Yes','btn-success',onYes],['Cancel','btn-danger',null]]);}";
  nav += "function uiPrompt(msg,onOk){uiModal(msg,[['OK','btn-success',onOk],['Cancel','btn-danger',null]],true);}";

  // Highlight current page in dropdown menu (runs immediately - nav DOM already exists)
  nav += "(function(){";
  nav += "var path=window.location.pathname;";
  nav += "document.querySelectorAll('.dropdown-menu a, .dropdown-submenu-menu a').forEach(function(a){";
  nav += "if(a.getAttribute('href')===path) a.classList.add('active');";
  nav += "});";
  nav += "})();";
  
  nav += "</script>";

  // Firmware update banner: asks /api/fw-banner after the page loads (the check runs in the background,
  // at most once an hour). Not on the Firmware page itself, which shows the same in its ESP32 card.
  // Closing it is remembered per release (version + file size) in this browser.
  if (fwBannerEnabled && currentPage != "system-firmware") {
    nav += "<div id='fw-banner' style='display:none;background:#0d6efd;color:#fff;padding:8px 16px;text-align:center;'></div>";
    nav += "<script>(function(){";
    nav += "var n=0;";
    nav += "function ask(){fetch('/api/fw-banner').then(function(r){return r.json();}).then(function(d){";
    nav += "if(d.pending){if(++n<20)setTimeout(ask,3000);return;}";
    nav += "if(!d.show||localStorage.getItem('fwBannerClosed')===d.key)return;";
    nav += "var b=document.getElementById('fw-banner');";
    nav += "var what=d.kind==='newer'?'Firmware update available: <strong>'+d.latest+'</strong>':'A new build of <strong>'+d.latest+'</strong> is available';";
    nav += "b.innerHTML=what+' &middot; <a href=\"/system-firmware\" style=\"color:#fff;text-decoration:underline;\">Go to Firmware</a> ';";
    nav += "var x=document.createElement('button');x.innerHTML='&times;';x.title='Close';";
    nav += "x.style.cssText='background:none;border:0;color:#fff;font-size:1.2em;cursor:pointer;margin-left:10px;';";
    nav += "x.onclick=function(){localStorage.setItem('fwBannerClosed',d.key);b.style.display='none';};";
    nav += "b.appendChild(x);";
    nav += "b.style.display='block';";
    nav += "}).catch(function(){});}";
    nav += "window.addEventListener('load',function(){setTimeout(ask,1000);});";
    nav += "})();</script>";
  }

  // Settings could not be saved (NVS full): red bar on every page until a save succeeds again
  if (settingsSaveFailures > 0) {
    nav += "<div style='background:#dc3545;color:#fff;padding:10px 16px;text-align:center;font-weight:bold;'>"
           "Settings could not be saved: settings memory (NVS) full (" + String(settingsSaveFailures) +
           " setting(s), first: " + settingsSaveFailedKey + "). See System Info for the NVS usage.</div>";
  }

  return nav;
}

#endif // WEB_NAVIGATION_H
