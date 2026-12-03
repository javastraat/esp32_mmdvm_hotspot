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
 * Sensor System Module
 * Handles sensor reading and monitoring
 */

#ifndef SYSTEM_SENSOR_H
#define SYSTEM_SENSOR_H

#include <Arduino.h>
#include "../include/config.h"

// Task handle
extern TaskHandle_t sensorTaskHandle;

// Function to create and start sensor task
void initSensorTask();

// Sensor task function
void sensorTask(void *parameter);

#endif // SYSTEM_SENSOR_H
