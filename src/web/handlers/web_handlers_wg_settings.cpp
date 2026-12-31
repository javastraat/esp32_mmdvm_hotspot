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
 * web_handlers_wg_settings.cpp - WireGuard VPN Settings Routes
 *
 * Extracted from web_handlers_settings.cpp.
 * All routes registered here use the global `server` object (extern WebServer server).
 *
 * Routes:
  *   /api/save-wg-service + reset
  *   /api/save-wg-config + reset
 */

#include "src/web/handlers/web_handlers_wg_settings.h"
#include "src/system/system_webserver.h"
#include "src/system/system_logger.h"
#include "include/config.h"
#include "src/services/service_wireguard.h"   // wireguardApply, wireguardState

extern bool wgEnabled;
extern String wgLocalIp;
extern String wgPrivateKey;
extern String wgPublicKey;
extern String wgEndpoint;
extern uint16_t wgEndpointPort;
extern String wgDns;
extern String wgAllowedIps;
extern void saveSettings();

void registerWgSettingsRoutes()
{
  server.on("/api/wg-status", HTTP_GET, []()
            {
    server.send(200, "application/json", String("{\"enabled\":") + (wgEnabled ? "true" : "false") +
                ",\"connected\":" + (wireguardConnected ? "true" : "false") +
                ",\"state\":\"" + wireguardState() + "\"}"); });

  // WireGuard VPN Settings: applied at once, see wireguardApply()
  server.on("/api/save-wg-service", HTTP_POST, []()
            {
    if (!server.hasArg("enabled")) {
      server.send(400, "text/plain", "ERROR: Missing parameters");
      return;
    }
    wgEnabled = (server.arg("enabled") == "1");
    saveSettings();
    wireguardApply();
    addLogMessage("[Settings] WireGuard " + String(wgEnabled ? "enabled" : "disabled"));
    server.send(200, "text/plain", "WireGuard " + String(wgEnabled ? "enabled" : "disabled")); });

  server.on("/api/reset-wg-service", HTTP_POST, []()
            {
    wgEnabled = WG_ENABLED;
    saveSettings();
    wireguardApply();
    addLogMessage("[Settings] WireGuard service reset to default");
    server.send(200, "text/plain", "WireGuard service reset to default"); });

  server.on("/api/save-wg-config", HTTP_POST, []()
            {
    if (!server.hasArg("local_ip") || !server.hasArg("private_key") ||
        !server.hasArg("public_key") || !server.hasArg("endpoint") || !server.hasArg("port") ||
        !server.hasArg("dns") || !server.hasArg("allowed_ips")) {
      server.send(400, "text/plain", "ERROR: Missing parameters");
      return;
    }
    String localIp = server.arg("local_ip");
    String privateKey = server.arg("private_key");
    String publicKey = server.arg("public_key");
    String endpoint = server.arg("endpoint");
    long port = server.arg("port").toInt();
    String dns = server.arg("dns");
    String allowedIps = server.arg("allowed_ips");

    if (localIp.isEmpty()) {
      server.send(400, "text/plain", "ERROR: Local IP is required");
      return;
    }
    IPAddress ip;
    if (!ip.fromString(localIp)) {
      server.send(400, "text/plain", "ERROR: Local IP is not a valid address");
      return;
    }
    if (privateKey.isEmpty()) {
      server.send(400, "text/plain", "ERROR: Private key is required");
      return;
    }
    if (publicKey.isEmpty()) {
      server.send(400, "text/plain", "ERROR: Public key is required");
      return;
    }
    if (endpoint.isEmpty()) {
      server.send(400, "text/plain", "ERROR: Endpoint is required");
      return;
    }
    if (port < 1 || port > 65535) {
      server.send(400, "text/plain", "ERROR: Port must be 1-65535");
      return;
    }

    wgLocalIp = localIp;
    wgPrivateKey = privateKey;
    wgPublicKey = publicKey;
    wgEndpoint = endpoint;
    wgEndpointPort = port;
    wgDns = dns;
    wgAllowedIps = allowedIps;
    saveSettings();
    wireguardApply();

    addLogMessage("[Settings] WireGuard config saved: " + wgEndpoint + ":" + String(wgEndpointPort) + ", DNS: " + wgDns + ", Allowed IPs: " + wgAllowedIps);
    server.send(200, "text/plain", "WireGuard configuration saved"); });

  server.on("/api/reset-wg-config", HTTP_POST, []()
            {
    wgLocalIp = WG_LOCAL_IP;
    wgPrivateKey = WG_PRIVATE_KEY;
    wgPublicKey = WG_PUBLIC_KEY;
    wgEndpoint = WG_ENDPOINT;
    wgEndpointPort = WG_ENDPOINT_PORT;
    wgDns = WG_DNS;
    wgAllowedIps = WG_ALLOWED_IPS;
    saveSettings();
    wireguardApply();
    addLogMessage("[Settings] WireGuard configuration reset to default");
    server.send(200, "text/plain", "WireGuard configuration reset to default"); });

}
