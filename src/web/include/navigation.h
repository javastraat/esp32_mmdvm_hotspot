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
 * Navigation Bar Component with Dropdown Menu, Dark/Light Mode Toggle
 * and an English / Chinese language switch (NVS "ui_lang": "en" or "zh").
 * The menu labels below are built with L(english, chinese); the 中/EN button
 * in the bar POSTs /api/lang and reloads, so the choice survives across
 * browsers and devices (it is stored on the hotspot, not in the browser).
 */

#ifndef WEB_NAVIGATION_H
#define WEB_NAVIGATION_H

#include <Arduino.h>
#include "include/config.h"

extern String userCallsign;
extern bool sdcardEnabled;
extern int    settingsSaveFailures;    // last saveSettings(): number of failed NVS writes
extern String settingsSaveFailedKey;
extern bool   fwBannerEnabled;          // firmware update banner (Firmware page switch)
extern String uiLang;                   // web UI language: "en" or "zh" (NVS "ui_lang")

String getNavigation(String currentPage = "home", String currentTime = "") {
  const bool zhUi = (uiLang == "zh");
  // Pick the menu label for the current language
  auto L = [zhUi](const char* en, const char* zh) -> const char* { return zhUi ? zh : en; };

  String nav = getSharedStyles();
  // Navigation HTML
  nav += "<nav class='navbar'>";
  // Callsign button removed as per new design
  nav += "<div class='nav-menu'>";
  
  // Home link
  nav += "<div class='nav-item'>";
  nav += "<a href='/' class='nav-link" + String(currentPage == "home" ? " active" : "") + "'>" + String(L("Home", "首页")) + "</a>";
  nav += "</div>";

  // Live View link
  nav += "<div class='nav-item'>";
  nav += "<a href='/live' class='nav-link" + String(currentPage == "live" ? " active" : "") + "'>" + String(L("Live View", "实时视图")) + "</a>";
  nav += "</div>";

  // Dropdown menu
  nav += "<div class='nav-item dropdown' id='menuDropdown'>";
  nav += "<div class='nav-link dropdown-toggle' onclick='toggleDropdown()'>" + String(L("Menu", "菜单")) + "</div>";
  nav += "<div class='dropdown-menu'>";
  // nav += "<a href='/system-serialmonitor'>Serial Monitor</a>";
  // nav += "<a href='/system-status'>System Status</a>";
  // nav += "<a href='/system-info'>System Info</a>";
  
  //Submenu Info
  nav += "<div class='dropdown-submenu' onclick='toggleSubmenu(event)'>";
  nav += "<span>" + String(L("Information", "信息")) + "</span>";
  nav += "<div class='dropdown-submenu-menu'>";
  nav += "<a href='/system-serialmonitor'>" + String(L("Serial Monitor", "串口监视器")) + "</a>";
  nav += "<a href='/system-status'>" + String(L("System Status", "系统状态")) + "</a>";
  nav += "<a href='/system-info'>" + String(L("System Info", "系统信息")) + "</a>";
  nav += "<a href='/license'>" + String(L("License", "许可证")) + "</a>";
  nav += "</div>";
  nav += "</div>";
  
  // Submenu Mode Config
  nav += "<div class='dropdown-submenu' onclick='toggleSubmenu(event)'>";
  nav += "<span>" + String(L("Modes", "工作模式")) + "</span>";
  nav += "<div class='dropdown-submenu-menu'>";
  //nav += "<a href='/mode-select'>Mode Selection</a>";
  nav += "<a href='/mode-dmr'>" + String(L("DMR Mode", "DMR 模式")) + "</a>";
  nav += "<a href='/mode-dstar'>" + String(L("D-Star Mode", "D-Star 模式")) + "</a>";
  nav += "<a href='/mode-ysf'>" + String(L("YSF / C4FM Mode", "YSF / C4FM 模式")) + "</a>";
  nav += "<a href='/mode-m17'>" + String(L("M17 Mode", "M17 模式")) + "</a>";
  nav += "<a href='/mode-nxdn'>" + String(L("NXDN Mode", "NXDN 模式")) + "</a>";
  nav += "<a href='/mode-p25'>" + String(L("P25 Mode", "P25 模式")) + "</a>";
  nav += "<a href='/mode-pocsag'>" + String(L("POCSAG Mode", "POCSAG 模式")) + "</a>";
  nav += "</div>";
  nav += "</div>";

  // Submenu Cross Modes: the radio in one mode, the network in another (no vocoder)
  // The protocol names (C4FM, DMR, NXDN, P25, YSF) are the same in Chinese.
  nav += "<div class='dropdown-submenu' onclick='toggleSubmenu(event)'>";
  nav += "<span>" + String(L("Cross Modes", "交叉模式")) + "</span>";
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
  nav += "<span>" + String(L("Network", "网络")) + "</span>";
  nav += "<div class='dropdown-submenu-menu'>";
  nav += "<a href='/system-wifi'>" + String(L("WiFi Config", "WiFi 设置")) + "</a>";
  nav += "<a href='/system-network'>" + String(L("Network Config", "网络设置")) + "</a>";
  nav += "<a href='/service-wireguard'>WireGuard VPN</a>";
  nav += "<a href='/service-espnow'>UniversalMesh</a>";
  nav += "</div>";
  nav += "</div>";

  //Submenu Services
  nav += "<div class='dropdown-submenu' onclick='toggleSubmenu(event)'>";
  nav += "<span>" + String(L("Messaging", "消息服务")) + "</span>";
  nav += "<div class='dropdown-submenu-menu'>";
  nav += "<a href='/service-dapnet'>" + String(L("DAPNET Config", "DAPNET 设置")) + "</a>";
  nav += "<a href='/service-hampager'>" + String(L("HamPager Config", "HamPager 设置")) + "</a>";
  nav += "<a href='/service-telegram'>" + String(L("Telegram Config", "Telegram 设置")) + "</a>";
  nav += "<a href='/service-mqtt'>" + String(L("MQTT Config", "MQTT 设置")) + "</a>";
  nav += "</div>";
  nav += "</div>";
  
  //Submenu Settings Config
  nav += "<div class='dropdown-submenu' onclick='toggleSubmenu(event)'>";
  nav += "<span>" + String(L("Settings", "设置")) + "</span>";
  nav += "<div class='dropdown-submenu-menu'>";
  if (userCallsign == DMR_CALLSIGN)        // only while not set up yet; afterwards linked from Hotspot Config
    nav += "<a href='/setup'>" + String(L("Setup Wizard", "设置向导")) + "</a>";
  nav += "<a href='/system-hotspot'>" + String(L("Hotspot Config", "热点设置")) + "</a>";
  nav += "<a href='/system-modem'>" + String(L("Modem Settings", "Modem 设置")) + "</a>";
  nav += "<a href='/system-hardware'>" + String(L("Hardware Settings", "硬件设置")) + "</a>";
  nav += "</div>";
  nav += "</div>";
  

  //Admin Settings Config
  nav += "<div class='dropdown-submenu' onclick='toggleSubmenu(event)'>";
  nav += "<span>" + String(L("System", "系统")) + "</span>";
  nav += "<div class='dropdown-submenu-menu'>";
  if (sdcardEnabled) {
    nav += "<a href='/system-sdcard'>" + String(L("SD Card", "SD 卡")) + "</a>";
    nav += "<a href='/system-database'>" + String(L("DMR Database", "DMR 数据库")) + "</a>";
  }
  nav += "<a href='/system-littlefs'>LittleFS</a>";
  nav += "<a href='/system-lists'>" + String(L("Server Lists", "服务器列表")) + "</a>";
  nav += "<a href='/system-firmware'>" + String(L("Firmware", "固件")) + "</a>";
  nav += "<a href='/system-backup'>" + String(L("Backup/Restore", "备份/恢复")) + "</a>";
  nav += "<a href='/system-extra'>" + String(L("Extras", "附加功能")) + "</a>";
  nav += "<a href='/system-admin'>" + String(L("Administration", "系统管理")) + "</a>";
  nav += "</div>";
  nav += "</div>";
  

  nav += "</div>";
  nav += "</div>";
  
  nav += "</div>";
  
  // Web player (/player) in its own small window; the same window is reused from every page
  nav += "<button class='theme-toggle' onclick=\"window.open('/player','hsplayer','width=440,height=470')\" "
         "title='" + String(L("Player: listen in the browser", "播放器:在浏览器中收听")) + "'>&#128266;</button>";
  // Language switch button: shows the language it switches to (中文 in an English UI, EN in a Chinese UI)
  nav += "<button class='theme-toggle' style='border-radius:12px;font-size:0.85em;padding:9px 10px;' onclick='switchLang()' title='" + String(zhUi ? "Switch to English" : "切换到中文") + "'>" + String(zhUi ? "EN" : "中文") + "</button>";
  // Theme toggle button
  nav += "<button class='theme-toggle' onclick='toggleTheme()' title='" + String(L("Toggle Dark/Light Mode", "切换深色/浅色模式")) + "'>";
  nav += "<span id='themeIcon'>&#127769;</span>";  // Moon emoji
  nav += "</button>";
  nav += "<button class='theme-toggle' onclick='logoutNow()' title='" + String(L("Log out", "退出登录")) + "'>&#128274;</button>";

  nav += "</nav>";
  
  // JavaScript for dropdown and theme toggle
  nav += "<script>";
  
  // Dropdown toggle
  nav += "function toggleDropdown(){";
  nav += "document.getElementById('menuDropdown').classList.toggle('active');";
  nav += "}";
  nav += "document.addEventListener('click',function(e){";
  nav += "if(!e.target.closest('.dropdown')){document.getElementById('menuDropdown').classList.remove('active');}";
  nav += "});";
  nav += "function logoutNow(){ fetch('/api/logout',{method:'POST'}).then(function(){ location.reload(); }); }";
  // Language switch: store the choice on the hotspot (NVS) and reload in the new language
  nav += "function switchLang(){var l='" + String(zhUi ? "en" : "zh") + "';fetch('/api/lang',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:'lang='+l}).then(function(){location.reload();});}";
  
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
  nav += "function uiAlert(msg,onOk){uiModal(msg,[['" + String(L("OK", "确定")) + "','btn-primary',onOk]]);}";
  nav += "function uiConfirm(msg,onYes){uiModal(msg,[['" + String(L("Yes", "是")) + "','btn-success',onYes],['" + String(L("Cancel", "取消")) + "','btn-danger',null]]);}";
  nav += "function uiPrompt(msg,onOk){uiModal(msg,[['" + String(L("OK", "确定")) + "','btn-success',onOk],['" + String(L("Cancel", "取消")) + "','btn-danger',null]],true);}";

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
    if (zhUi) {
      nav += "var what=d.kind==='newer'?'有固件更新: <strong>'+d.latest+'</strong>':'<strong>'+d.latest+'</strong> 有新构建可用';";
    } else {
      nav += "var what=d.kind==='newer'?'Firmware update available: <strong>'+d.latest+'</strong>':'A new build of <strong>'+d.latest+'</strong> is available';";
    }
    nav += "b.innerHTML=what+' &middot; <a href=\"/system-firmware\" style=\"color:#fff;text-decoration:underline;'>" + String(L("Go to Firmware", "前往固件页")) + "</a> ';";
    nav += "var x=document.createElement('button');x.innerHTML='&times;';x.title='" + String(L("Close", "关闭")) + "';";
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
           + String(L("Settings could not be saved: settings memory (NVS) full (", "设置保存失败:设置存储(NVS)已满("))
           + String(settingsSaveFailures)
           + String(L(" setting(s), first: ", " 项设置,第一项: "))
           + settingsSaveFailedKey
           + String(L("). See System Info for the NVS usage.", ")。NVS 使用详情见系统信息页。"))
           + "</div>";
  }

  return nav;
}

#endif // WEB_NAVIGATION_H