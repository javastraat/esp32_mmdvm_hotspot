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
 * MMDVM YSF (System Fusion) Protocol Module
 * Handles Yaesu System Fusion protocol processing
 */

#ifndef MMDVM_YSF_H
#define MMDVM_YSF_H

#include <Arduino.h>
#include "../include/config.h"

// Task handle
extern TaskHandle_t ysfTaskHandle;

// Function to create and start YSF task
void initYsfTask();

// YSF task function
void ysfTask(void *parameter);

#endif // MMDVM_YSF_H
