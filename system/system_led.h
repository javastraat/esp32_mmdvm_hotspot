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
 * LED System Module
 * Handles LED blinking for visual feedback
 */

#ifndef SYSTEM_LED_H
#define SYSTEM_LED_H

#include <Arduino.h>
#include "../include/config.h"

// Task handle
extern TaskHandle_t ledTaskHandle;

// Function to create and start LED task
void initLedTask();

// LED task function
void ledTask(void *parameter);

#endif // SYSTEM_LED_H
