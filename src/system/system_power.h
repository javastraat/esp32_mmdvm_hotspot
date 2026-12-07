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
 * system_power.h - CPU clock and Wi-Fi power save by activity
 *
 * Idea and the three profiles from fernandofatech's Community Edition fork
 * (github.com/fernandofatech/esp32-mmdvm-hotspot-ce), reimplemented here.
 *
 * Profiles (NVS "pwr_mode", web and TFT menu):
 *   0 performance  240 MHz always, Wi-Fi modem sleep off (lowest latency, highest drain)
 *   1 balanced     240 MHz while busy, 80 MHz when idle; Wi-Fi minimum modem sleep (default)
 *   2 saver        like balanced, plus maximum Wi-Fi modem sleep while idle (longer battery life,
 *                  the first packets of a call may arrive a little later)
 * Busy = a call on the radio or from the network, web use, OTA. Idle after 20 s.
 */

#ifndef SYSTEM_POWER_H
#define SYSTEM_POWER_H

#include <Arduino.h>

extern uint8_t powerMode;            // 0 performance, 1 balanced, 2 saver

const char *powerModeName(uint8_t mode);

// Called once from setup()
void initPower();

// Called periodically (every loop() is fine, debounced internally)
void powerTick();

bool powerIsIdle();

// Mark CPU-clock activity now (full speed while busy). Called from the web server on every request.
void powerActivity();

#endif // SYSTEM_POWER_H
