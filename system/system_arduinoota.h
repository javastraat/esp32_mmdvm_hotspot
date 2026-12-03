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
 * ArduinoOTA System Module
 * Allows firmware upload from Arduino IDE over network
 */

#ifndef SYSTEM_ARDUINOOTA_H
#define SYSTEM_ARDUINOOTA_H

#include <Arduino.h>
#include <ArduinoOTA.h>
#include "../include/config.h"

// Task handle
extern TaskHandle_t arduinoOtaTaskHandle;

// Progress tracking for OLED display
extern volatile bool arduinoOtaUpdateActive;
extern volatile int arduinoOtaProgress;
extern volatile unsigned long arduinoOtaBytesWritten;
extern volatile unsigned long arduinoOtaBytesTotal;

// Function to create and start ArduinoOTA task
void initArduinoOtaTask();

// ArduinoOTA task function
void arduinoOtaTask(void *parameter);

#endif // SYSTEM_ARDUINOOTA_H
