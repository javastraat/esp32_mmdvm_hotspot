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
 * MMDVM D-Star Protocol Module
 * Handles D-Star protocol processing
 */

#ifndef MMDVM_DSTAR_H
#define MMDVM_DSTAR_H

#include <Arduino.h>
#include "../include/config.h"

// Task handle
extern TaskHandle_t dstarTaskHandle;

// Function to create and start D-Star task
void initDstarTask();

// D-Star task function
void dstarTask(void *parameter);

#endif // MMDVM_DSTAR_H
