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
 * system_login.h - Login page: replaces the browser's native HTTP Basic Auth popup with our own
 * styled form (POST /api/login, session cookie - see the auth middleware in system_webserver.cpp).
 */

#ifndef WEB_SYSTEM_LOGIN_H
#define WEB_SYSTEM_LOGIN_H

#include <Arduino.h>
#include "src/web/include/html_out.h"
#include "src/web/include/styles.h"
#include "src/web/include/utils.h"

String getLoginPageHTML() {
  extern String userCallsign;
  extern String hotspotLocation;
  // Which hotspot asks for the login: "PD2EMC - Mobile" (callsign + Location, as on Home but without the
  // ESSID). The Location is public anyway (it also goes to the DMR network).
  String station = userCallsign.length() ? userCallsign : String("ESP32 MMDVM Hotspot");
  String loc = hotspotLocation;
  loc.trim();
  if (loc.length()) station += " - " + loc;
  station = htmlEscape(station);
  HtmlOut html;
  html.reserve(4000);
  html = "<!DOCTYPE html><html><head><meta charset='UTF-8'>";
  html += "<meta name='viewport' content='width=device-width, initial-scale=1.0'><title>Login - " + station + "</title>";
  html += getSharedStyles();
  html += "<style>";
  html += "body{display:flex;flex-direction:column;align-items:center;justify-content:center;min-height:100vh;margin:0;background:var(--bg-color)}";
  html += ".login-box{width:280px;margin-bottom:20px}";
  html += ".login-box h4{text-align:center}";
  html += "#login-error{color:var(--bad-color);font-size:0.9em;margin-bottom:10px;display:none;text-align:center}";
  html += "</style></head><body>";
  html += "<div class='modal-box login-box'>";
  html += "<h4>&#128274; " + station + "</h4>";
  html += "<div id='login-error'></div>";
  html += "<input type='text' id='login-user' placeholder='Username' autocomplete='username' autocapitalize='off'>";
  html += "<input type='password' id='login-pass' placeholder='Password' autocomplete='current-password'>";
  html += "<div class='modal-buttons'><button class='btn btn-primary' onclick='doLogin()'>Log in</button></div>";
  html += "</div>";
  html += "<script>";
  html += "function doLogin(){";
  html += "  var u=document.getElementById('login-user').value;";
  html += "  var p=document.getElementById('login-pass').value;";
  html += "  var err=document.getElementById('login-error');";
  html += "  err.style.display='none';";
  html += "  fetch('/api/login',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},";
  html += "    body:'user='+encodeURIComponent(u)+'&pass='+encodeURIComponent(p)})";
  html += "  .then(function(r){ if(r.ok){ location.reload(); } else { err.textContent='Wrong username or password'; err.style.display='block'; } })";
  html += "  .catch(function(){ err.textContent='Connection error'; err.style.display='block'; });";
  html += "}";
  html += "function loginKey(e){ if(e.key==='Enter') doLogin(); }";
  html += "document.getElementById('login-user').addEventListener('keydown',loginKey);";
  html += "document.getElementById('login-pass').addEventListener('keydown',loginKey);";
  html += "document.getElementById('login-user').focus();";
  html += "</script>";
  html += getFooter();
  html += "</body></html>";
  return html;
}

#endif // WEB_SYSTEM_LOGIN_H
