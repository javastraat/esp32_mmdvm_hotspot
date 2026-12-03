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
#include "../src/wireguard/WireGuardVPN.h"

// WireGuard status
extern bool wireguardConnected;
extern TaskHandle_t wireguardTaskHandle;

// Initialize WireGuard task
void initWireguardTask();

// WireGuard task function
void wireguardTask(void *parameter);

#endif // SERVICE_WIREGUARD_H
