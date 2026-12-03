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
 * MMDVM P25 Protocol Module
 * Handles P25 (Project 25) protocol processing
 */

#ifndef MMDVM_P25_H
#define MMDVM_P25_H

#include <Arduino.h>
#include "../include/config.h"

// Task handle
extern TaskHandle_t p25TaskHandle;

// Function to create and start P25 task
void initP25Task();

// P25 task function
void p25Task(void *parameter);

#endif // MMDVM_P25_H
