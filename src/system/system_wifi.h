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
 * WiFi System Module
 * Handles WiFi connection and monitoring
 */

#ifndef SYSTEM_WIFI_H
#define SYSTEM_WIFI_H

#include <WiFi.h>
#include <DNSServer.h>
#include "include/config.h"

// Task handle
extern TaskHandle_t wifiTaskHandle;

// WiFi AP state
extern bool softAPActive;

// Captive portal DNS server (active only while softAPActive)
extern DNSServer dnsServer;

// Function to create and start WiFi task
void initWiFiTask();

// WiFi task function
void wifiTask(void *parameter);

// One-off try of new credentials (Improv Wi-Fi from the web flasher). The WiFi task connects with
// them; only when that works they become slot 0 (Default) and are saved to NVS, otherwise the old
// settings stay. wifiRequestTry() returns false while an earlier try is still running.
enum WifiTryState : uint8_t { WIFI_TRY_IDLE, WIFI_TRY_REQUESTED, WIFI_TRY_BUSY, WIFI_TRY_OK, WIFI_TRY_FAILED };
bool         wifiRequestTry(const String &ssid, const String &pass);
WifiTryState wifiTryState();
void         wifiTryClear();   // back to idle after the result was reported

#endif // SYSTEM_WIFI_H
