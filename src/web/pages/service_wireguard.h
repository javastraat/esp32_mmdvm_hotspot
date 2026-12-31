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
 * Service WireGuard Page
 * WireGuard VPN configuration and status
 */

#ifndef WEB_SERVICE_WIREGUARD_H
#define WEB_SERVICE_WIREGUARD_H

#include <Arduino.h>
#include "src/web/include/html_out.h"
#include "src/web/include/styles.h"
#include "src/web/include/navigation.h"
#include "src/web/include/utils.h"
#include "src/services/service_wireguard.h"   // wireguardConnected, wireguardState

// External references to runtime WireGuard settings
extern bool wgEnabled;
extern String wgLocalIp;
extern String wgPrivateKey;
extern String wgPublicKey;
extern String wgEndpoint;
extern String wgDns;
extern String wgAllowedIps;
extern uint16_t wgEndpointPort;

String getServiceWireguardPageHTML()
{
  HtmlOut html;
  html.reserve(38000);
  html = "<!DOCTYPE html><html lang='en'><head>";
  html += "<meta charset='UTF-8'>";
  html += "<meta name='viewport' content='width=device-width, initial-scale=1.0'>";
  html += "<title>WireGuard VPN</title>";
  html += getSharedStyles();
  html += "</head><body>";
  html += getNavigation("service-wireguard");

  html += "<div class='container'>";
  html += "<h1>WireGuard VPN</h1>";
  html += "<p>Configure WireGuard VPN tunnel to securely connect this hotspot to your network</p>";

  html += "<div class='admin-grid'>";

  // Card 1: WireGuard Status & Enable
  html += "<div class='card'>";
  html += "<h3>WireGuard Service</h3>";
  html += "<div class='metric'>";
  html += "<span class='metric-label'>Enable WireGuard:</span>";
  html += "<label class='switch'><input type='checkbox' id='wg-enabled'" + String(wgEnabled ? " checked" : "") + "><span class='slider'></span></label>";
  html += "</div>";
  html += "<div class='metric'><span class='metric-label'>Status:</span><span class='metric-value' id='wg-state'>";
  if (!wgEnabled)
    html += "Disabled";
  else
    html += String("<span style='color:var(") + (wireguardConnected ? "--ok-color" : "--warn-color") + ");'>" + wireguardState() + "</span>";
  html += "</span></div>";
  html += "<div class='action-buttons-vertical' style='margin-top:15px;'>";
  html += "<button class='btn btn-success' onclick='saveWgService()'>Save</button>";
  html += "<button class='btn btn-danger' onclick='resetWgService()'>Reset to Default</button>";
  html += "</div>";
  html += "</div>";

  // Card 2: WireGuard Configuration
  html += "<div class='card'>";
  html += "<h3>Tunnel Configuration</h3>";
  html += "<form onsubmit=\"return false;\">";
  html += "<div class='metric'>";
  html += "<span class='metric-label'>Local IP:</span>";
  html += "<input type='text' id='wg-local-ip' value='" + htmlEscape(wgLocalIp) + "' placeholder='10.0.0.2' style='width: 140px; padding-right: 8px;'>";
  html += "</div>";
  html += "<div class='metric'>";
  html += "<span class='metric-label'>Private Key:</span>";
  html += "<input type='password' id='wg-private-key' value='" + htmlEscape(wgPrivateKey) + "' placeholder='Base64 private key' style='width: 140px; padding-right: 8px;' autocomplete='off'>";
  html += "</div>";
  html += "<div class='metric'>";
  html += "<span class='metric-label'>Peer Public Key:</span>";
  html += "<input type='password' id='wg-public-key' value='" + htmlEscape(wgPublicKey) + "' placeholder='Base64 private key' style='width: 140px; padding-right: 8px;' autocomplete='off'>";
  html += "</div>";
  html += "<div class='metric'>";
  html += "<span class='metric-label'>Endpoint:</span>";
  html += "<input type='text' id='wg-endpoint' value='" + htmlEscape(wgEndpoint) + "' placeholder='vpn.example.com' style='width: 140px; padding-right: 8px;'>";
  html += "</div>";
  html += "<div class='metric'>";
  html += "<span class='metric-label'>Endpoint Port:</span>";
  html += "<input type='text' id='wg-endpoint-port' value='" + String(wgEndpointPort) + "' placeholder='51820' style='width: 140px; padding-right: 8px;'>";
  html += "</div>";
  html += "<div class='metric'>";
  html += "<span class='metric-label'>DNS Server:</span>";
  html += "<input type='text' id='wg-dns' value='" + htmlEscape(wgDns) + "' placeholder='10.0.0.1' style='width: 140px; padding-right: 8px;'>";
  html += "</div>";
  html += "<div class='metric'>";
  html += "<span class='metric-label'>Allowed IPs:</span>";
  html += "<input type='text' id='wg-allowed-ips' value='" + htmlEscape(wgAllowedIps) + "' placeholder='0.0.0.0/0' style='width: 140px; padding-right: 8px;'>";
  html += "</div>";
  html += "<p style='font-size:0.85em;color:var(--text-muted);margin-top:10px;'>WireGuard requires NTP time sync to be enabled for the handshake</p>";
  html += "<div class='action-buttons-vertical' style='margin-top:15px;'>";
  html += "<button class='btn btn-success' type='button' onclick='saveWgConfig()'>Save</button>";
  html += "<button class='btn btn-danger' type='button' onclick='resetWgConfig()'>Reset to Default</button>";
  html += "</div>";
  html += "</form>";
  html += "</div>";

  html += "</div>"; // Close admin-grid

  // Save All button
  html += "<div class='action-buttons-vertical' style='margin-top:20px;'>";
  html += "<button class='btn btn-success' onclick='saveAllWgSettings()'>Save All</button>";
  html += "</div>";
  html += "<div class='info' style='margin-top:20px'>";
  html += "<strong>Note:</strong> Changes work at once, without a reboot. The internet traffic goes through the tunnel as soon as the server answers, between two calls (at most a minute later). DMR, DAPNET and MQTT then log in again.";
  html += "</div>";

  // JavaScript functions
  html += "<script>";

  // Styled modal helpers
  html += "window.showModal = function(contentFn) {";
  html += "  var overlay = document.createElement('div');";
  html += "  overlay.className = 'modal-overlay';";
  html += "  var box = document.createElement('div');";
  html += "  box.className = 'modal-box';";
  html += "  contentFn(box, function() { document.body.removeChild(overlay); });";
  html += "  overlay.appendChild(box);";
  html += "  overlay.addEventListener('click', function(e) { if (e.target === overlay) document.body.removeChild(overlay); });";
  html += "  document.body.appendChild(overlay);";
  html += "  return overlay;";
  html += "};";
  html += "window.showAlert = function(msg) {";
  html += "  showModal(function(box, close) {";
  html += "    box.innerHTML = '<h4>' + msg + '</h4>';";
  html += "    var btns = document.createElement('div');";
  html += "    btns.className = 'modal-buttons';";
  html += "    var ok = document.createElement('button');";
  html += "    ok.textContent = 'OK';";
  html += "    ok.className = 'btn btn-primary';";
  html += "    ok.onclick = close;";
  html += "    btns.appendChild(ok);";
  html += "    box.appendChild(btns);";
  html += "  });";
  html += "};";
  html += "window.showConfirm = function(msg, onYes) {";
  html += "  showModal(function(box, close) {";
  html += "    box.innerHTML = '<h4>' + msg + '</h4>';";
  html += "    var btns = document.createElement('div');";
  html += "    btns.className = 'modal-buttons';";
  html += "    var yes = document.createElement('button');";
  html += "    yes.textContent = 'Yes';";
  html += "    yes.className = 'btn btn-success';";
  html += "    yes.onclick = function() { close(); onYes(); };";
  html += "    var no = document.createElement('button');";
  html += "    no.textContent = 'Cancel';";
  html += "    no.className = 'btn btn-danger';";
  html += "    no.onclick = close;";
  html += "    btns.appendChild(yes);";
  html += "    btns.appendChild(no);";
  html += "    box.appendChild(btns);";
  html += "  });";
  html += "};";

  // Is this page open through the tunnel? Then a change can close the way to it
  const bool throughTunnel = wireguardConnected && server.client().localIP().toString() == wgLocalIp;
  html += "var wgThrough = " + String(throughTunnel ? "true" : "false") + ";";
  html += "function wgAsk(msg, yes) {";
  html += "  var warn = wgThrough ? 'You opened this page through the tunnel: it can stop working now.' : '';";
  html += "  if (!msg && !warn) { yes(); return; }";
  html += "  showConfirm((msg || '') + (msg && warn ? '<br><br>' : '') + warn + (msg ? '' : '<br><br>Save?'), yes);";
  html += "}";
  html += "function wgPost(url, body) {";
  html += "  return fetch(url, {method: 'POST', headers: {'Content-Type': 'application/x-www-form-urlencoded'}, body: body || ''}).then(function(r) {";
  html += "    return r.text().then(function(t) { if (!r.ok) throw t; return t; });";
  html += "  });";
  html += "}";
  html += "function wgFail(e) { showAlert(typeof e === 'string' ? e : 'No answer from the hotspot'); }";
  html += "function wgService() { return 'enabled=' + (document.getElementById('wg-enabled').checked ? '1' : '0'); }";

  // The tunnel settings, or null after telling what is missing
  html += "function wgConfig() {";
  html += "  var f = {local_ip: ['wg-local-ip', 'Local IP is required'], private_key: ['wg-private-key', 'Private key is required'],";
  html += "    public_key: ['wg-public-key', 'Peer public key is required'], endpoint: ['wg-endpoint', 'Endpoint address is required'],";
  html += "    port: ['wg-endpoint-port', ''], dns: ['wg-dns', ''], allowed_ips: ['wg-allowed-ips', '']};";
  html += "  var body = [];";
  html += "  for (var k in f) {";
  html += "    var v = document.getElementById(f[k][0]).value.trim();";
  html += "    if (!v && f[k][1]) { showAlert(f[k][1]); return null; }";
  html += "    if (k == 'port' && !(v >= 1 && v <= 65535)) { showAlert('Port must be 1-65535'); return null; }";
  html += "    body.push(k + '=' + encodeURIComponent(v));";
  html += "  }";
  html += "  return body.join('&');";
  html += "}";

  html += "function saveWgService() {";
  html += "  wgAsk('', function() { wgPost('/api/save-wg-service', wgService()).then(showAlert).then(wgPoll).catch(wgFail); });";
  html += "}";
  html += "function saveWgConfig() {";
  html += "  var body = wgConfig();";
  html += "  if (body) wgAsk('', function() { wgPost('/api/save-wg-config', body).then(showAlert).then(wgPoll).catch(wgFail); });";
  html += "}";
  html += "function saveAllWgSettings() {";
  html += "  var body = wgConfig();";
  html += "  if (body) wgAsk('', function() {";
  html += "    wgPost('/api/save-wg-config', body).then(function() { return wgPost('/api/save-wg-service', wgService()); })";
  html += "      .then(function() { showAlert('All WireGuard settings saved'); wgPoll(); }).catch(wgFail);";
  html += "  });";
  html += "}";
  html += "function resetWgService() {";
  html += "  wgAsk('Reset the WireGuard service to default?', function() { wgPost('/api/reset-wg-service').then(function() { location.reload(); }).catch(wgFail); });";
  html += "}";
  html += "function resetWgConfig() {";
  html += "  wgAsk('Reset the tunnel configuration to default? Your keys are removed.', function() { wgPost('/api/reset-wg-config').then(function() { location.reload(); }).catch(wgFail); });";
  html += "}";

  // The status goes along by itself
  html += "function wgPoll() {";
  html += "  fetch('/api/wg-status').then(function(r) { return r.json(); }).then(function(d) {";
  html += "    var s = document.getElementById('wg-state');";
  html += "    s.textContent = d.enabled || d.state != 'Off' ? d.state : 'Disabled';";
  html += "    s.style.color = d.connected ? 'var(--ok-color)' : d.enabled ? 'var(--warn-color)' : '';";
  html += "  }).catch(function() {});";
  html += "}";
  html += "setInterval(function() { if (!document.hidden) wgPoll(); }, 2000);";

  html += "</script>";

  html += "</div>"; // Close container
  html += getFooter();
  html += "</body></html>";
  return html;
}

#endif // WEB_SERVICE_WIREGUARD_H
