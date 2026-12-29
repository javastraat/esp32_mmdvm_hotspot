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
 * psram_task.h - start a task with its stack in PSRAM, internal RAM is scarce
 *
 * PSRAM can't be reached while the flash is written or read directly. So a task started here must NEVER use the flash
 * itself: no settings (NVS), no LittleFS, no OTA, no ESP.getSketchSize(). Network, TLS and the log are fine, and another
 * task may use the flash meanwhile. A task that saves something belongs in internal RAM (xTaskCreatePinnedToCore).
 */

#pragma once
#include <Arduino.h>
#include <esp_heap_caps.h>
#include <esp_memory_utils.h>
#include "freertos/idf_additions.h"

// As xTaskCreatePinnedToCore(). Without PSRAM (or when it is full) the stack is in internal RAM as before
inline BaseType_t startPsramTask(TaskFunction_t fn, const char *name, uint32_t stack, void *param, UBaseType_t priority,
                                 TaskHandle_t *handle, BaseType_t core)
{
  if (psramFound() && xTaskCreatePinnedToCoreWithCaps(fn, name, stack, param, priority, handle, core,
                                                      MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) == pdPASS) return pdPASS;
  return xTaskCreatePinnedToCore(fn, name, stack, param, priority, handle, core);
}

// A task started with startPsramTask() ends itself with this, not with vTaskDelete(NULL)
inline void endPsramTask()
{
  int onStack;
  if (esp_ptr_external_ram(&onStack)) vTaskDeleteWithCaps(NULL);
  else vTaskDelete(NULL);
}
