/*
 * ESP32 MMDVM Hotspot
 * Copyright (c) 2025-2026 PD2EMC and PD8JO
 *
 * Amateur Radio Non-Commercial License: free for licensed radio amateurs,
 * no commercial use without the written consent of the authors.
 * See LICENSE in the project root:
 * https://github.com/javastraat/esp32_mmdvm_hotspot
 */

// ── twatch-espnow default configuration ──────────────────────────────────────
// Edit these values and re-flash to change factory defaults.
// At runtime, values are stored in NVS and can be edited from the web UI.
#pragma once

// ── WiFi ──────────────────────────────────────────────────────────────────────
#define DEFAULT_WIFI_SSID   "YourSSID"
#define DEFAULT_WIFI_PASS   "YourPassword"
#define DEFAULT_HOSTNAME    "twatch-espnow"

// ── Watchface ─────────────────────────────────────────────────────────────────
#define DEFAULT_WATCHFACE   0   // 0 = Analog, 1 = Digital
#define DEFAULT_CLOCK_24H   false

// ── POCSAG ────────────────────────────────────────────────────────────────────
#define DEFAULT_TIME_RIC    224     // RIC carrying date/time sync packets

// Hidden RICs — silently processed but never shown on the POCSAG screen.
// Comma-separated list, no spaces.
#define DEFAULT_HIDDEN_RICS "224,208,200,216"
#define MAX_HIDDEN_RICS     16
