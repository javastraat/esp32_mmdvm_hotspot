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
 * web_handlers_wifi.h - WiFi Scan/Slot & NVS Utility Route Registration
 *
 * Declares registerWifiRoutes() which registers HTTP routes for:
 *  - /api/list-nvs-namespaces - list NVS namespaces (JSON)
 *  - /api/wifiscan            - scan WiFi networks (JSON)
 *  - /api/get-wifi-slot       - read one WiFi credential slot
 *  - /api/save-wifi-slot      - write one WiFi credential slot
 *  - /api/reset-wifi-slot     - reset one slot to config.h defaults
 *  - /api/prefs-reset         - erase the mmdvm NVS namespace
 */

#ifndef WEB_HANDLERS_WIFI_H
#define WEB_HANDLERS_WIFI_H

// Register WiFi scan/slot and NVS utility HTTP routes on the global web server instance.
// Must be called from webServerTask() after the WebServer object is reconstructed
// but before server.begin().
void registerWifiRoutes();

// Scan and answer {"networks":[{"ssid","rssi","encryption"}]} (Wi-Fi page and the setup wizard)
void sendWifiScanJson();

#endif // WEB_HANDLERS_WIFI_H
