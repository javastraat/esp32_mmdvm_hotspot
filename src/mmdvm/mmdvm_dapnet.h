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
 * DAPNET Network Client Task
 * Connects to a DAPNET server via TCP and queues received pages for POCSAG TX
 */

#ifndef MMDVM_DAPNET_H
#define MMDVM_DAPNET_H

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include "include/config.h"

extern TaskHandle_t dapnetTaskHandle;
extern volatile bool dapnetLoggedIn;

void initDapnetTask();
void dapnetRequestReconnect();   // log out and in again with the saved settings (or go idle when off)
void pocsagDapnetApply();        // web page changed POCSAG / DAPNET: start tasks, reconnect, no reboot
void dapnetTask(void* parameter);
String getDapnetMessageHistoryJson();

#endif // MMDVM_DAPNET_H
