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
 * MMDVM NXDN Protocol Module
 * Handles NXDN protocol processing
 */

#ifndef MMDVM_NXDN_H
#define MMDVM_NXDN_H

#include <Arduino.h>
#include "../include/config.h"

// Task handle
extern TaskHandle_t nxdnTaskHandle;

// Function to create and start NXDN task
void initNxdnTask();

// NXDN task function
void nxdnTask(void *parameter);

#endif // MMDVM_NXDN_H
