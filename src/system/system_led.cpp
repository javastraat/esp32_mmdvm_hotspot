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
 * LED System Module Implementation
 */

#include "src/system/system_led.h"
#include "src/system/system_logger.h"
#include "src/system/psram_task.h"
#include "src/services/service_mqtt.h"
#include <WiFi.h>
#include "src/system/system_eth.h"
#include "src/system/sdcard_handlers.h"

extern String mqttLedTaskTopic; // MQTT topic for LED task status updates

TaskHandle_t ledTaskHandle = NULL;

void initLedTask()
{
  // Stack in PSRAM: this task may not use the flash (psram_task.h)
  BaseType_t result = startPsramTask(
      ledTask,
      "LED Task",
      LED_TASK_STACK,
      NULL,
      LED_TASK_PRIORITY,
      &ledTaskHandle,
      0 // Run on core 0 (less critical tasks)
  );
  if (result != pdPASS)
    log_e("[LED] Task creation FAILED! Free heap: %u", ESP.getFreeHeap());
}

/*
 * TASK: LED Status Indicator
 * Priority: Low - Visual indicator, not critical
 *
 * LED behavior based on network status and download activity:
 * - Fast blinking (100ms): Database download in progress
 * - Solid ON: Network connected
 * - Normal blinking: Network disconnected or connecting
 */
void ledTask(void *parameter)
{
  addLogMessage("[LED Task] Started");
  publishMqtt(mqttLedTaskTopic.c_str(), "{\"event\":\"started\"}");
  pinMode(LED_PIN, OUTPUT);

  while (true)
  {
    // Check if downloading database
    bool isDownloading = csvDownloadActive || sqliteDownloadActive;

    // Check if ANY network is connected
    bool isConnected = (WiFi.status() == WL_CONNECTED) || ethConnected;

    if (isDownloading)
    {
      // Fast blink during download (100ms on, 100ms off)
      digitalWrite(LED_PIN, HIGH);
      vTaskDelay(100 / portTICK_PERIOD_MS);
      digitalWrite(LED_PIN, LOW);
      vTaskDelay(100 / portTICK_PERIOD_MS);
    }
    else if (isConnected)
    {
      // Network connected - LED stays on
      digitalWrite(LED_PIN, HIGH);
      vTaskDelay(1000 / portTICK_PERIOD_MS);
    }
    else
    {
      // Network disconnected or connecting - LED blinks
      digitalWrite(LED_PIN, HIGH);
      vTaskDelay(LED_ON_TIME / portTICK_PERIOD_MS);
      digitalWrite(LED_PIN, LOW);
      vTaskDelay(LED_OFF_TIME / portTICK_PERIOD_MS);
    }
  }
}
