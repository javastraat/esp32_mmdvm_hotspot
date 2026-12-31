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
 * service_wireguard.h - WireGuard VPN Client Task
 */

#ifndef SERVICE_WIREGUARD_H
#define SERVICE_WIREGUARD_H

#include <Arduino.h>
#include "src/wireguard/WireGuardVPN.h"

// WireGuard status
extern bool wireguardConnected;
extern TaskHandle_t wireguardTaskHandle;

// Start the WireGuard task; nothing happens when it runs already. It ends by itself when WireGuard is off.
void initWireguardTask();

// WireGuard switched on / off, or other tunnel settings (web page, TFT menu): applied without a restart
void wireguardApply();

// What it does now, in a few words: "Connected", "Waiting for an answer", ...
const char *wireguardState();

// WireGuard task function
void wireguardTask(void *parameter);

#endif // SERVICE_WIREGUARD_H
