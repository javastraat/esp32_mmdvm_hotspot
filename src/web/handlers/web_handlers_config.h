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
 * web_handlers_config.h - Configuration Export/Import Route Registration
 *
 * Declares registerConfigRoutes() which registers HTTP routes for:
 *  - /api/export-config  - dump all settings as key=value text file
 *  - /api/import-config  - restore settings from key=value text
 */

#ifndef WEB_HANDLERS_CONFIG_H
#define WEB_HANDLERS_CONFIG_H

#include <Arduino.h>

// Register config export/import HTTP routes on the global web server instance.
// Must be called from webServerTask() after the WebServer object is reconstructed
// but before server.begin().
void registerConfigRoutes();

// Shared helpers — also used by the snapshot save/load handler.
String generateConfigString();          // serialize all current settings, those of the modes too → key=value text
// parse key=value text → globals, returns count. radioOnly (knob menu "Snapshots"): skip the device
// settings and favourites (Wi-Fi, Ethernet, WireGuard, web login, OTA, MQTT, mDNS, DNS, NTP, board pins, screen,
// power profile), so only the radio / network / mode part of a snapshot is applied.
int    applyConfigString(const String& body, bool radioOnly = false);
bool   configKeyIsDevice(const String& key);

#endif // WEB_HANDLERS_CONFIG_H
