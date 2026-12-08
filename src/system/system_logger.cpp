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
 * System Logger Implementation
 */

#include "src/system/system_logger.h"
#include <esp_heap_caps.h>

extern String mqttLoggerTaskTopic;

// Circular buffer for log messages: LOG_BUFFER_SIZE lines of LOG_LINE_MAX_LENGTH chars.
// Allocated once in initLogger(), in PSRAM when available (6.4 KB less internal RAM),
// otherwise in internal RAM. Used exactly like a 2D array: logBuffer[line][char].
char (*logBuffer)[LOG_LINE_MAX_LENGTH] = nullptr;
int logBufferIndex = 0;
int logBufferCount = 0;

// Mutex for thread-safe access
SemaphoreHandle_t logMutex = NULL;

/*
 * Initialize logger
 */
void initLogger()
{
  // Allocate the buffer before the mutex: nothing touches logBuffer until logMutex exists
  const size_t bytes = (size_t)LOG_BUFFER_SIZE * LOG_LINE_MAX_LENGTH;
  logBuffer = (char (*)[LOG_LINE_MAX_LENGTH])heap_caps_calloc(1, bytes, MALLOC_CAP_SPIRAM);
  if (!logBuffer)
    logBuffer = (char (*)[LOG_LINE_MAX_LENGTH])heap_caps_calloc(1, bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!logBuffer) {
    Serial.println("[Logger] ERROR: could not allocate log buffer - web log disabled");
    return;   // logMutex stays NULL: addLogMessage() then only prints to Serial
  }
  logMutex = xSemaphoreCreateMutex();
  Serial.println("[Logger] Initialized - capturing last 50 messages");
}

/*
 * Add a log message to circular buffer (thread-safe)
 */
void addLogMessage(const String &message)
{
  if (logMutex == NULL)
  {
    // If mutex not ready, just print to serial
    Serial.println(message);
    return;
  }

  // Take mutex
  if (xSemaphoreTake(logMutex, pdMS_TO_TICKS(100)) == pdTRUE)
  {
    // Add to circular buffer
    strlcpy(logBuffer[logBufferIndex], message.c_str(), LOG_LINE_MAX_LENGTH);
    logBufferIndex = (logBufferIndex + 1) % LOG_BUFFER_SIZE;

    if (logBufferCount < LOG_BUFFER_SIZE)
    {
      logBufferCount++;
    }

    // Print to Serial while holding mutex (prevents interleaved output)
    Serial.println(message);

    // Release mutex
    xSemaphoreGive(logMutex);
  }
}

/*
 * Get all log messages as JSON array
 */
String getLogMessagesJSON()
{
  if (logMutex == NULL)
    return "[]";

  String json = "[";

  if (xSemaphoreTake(logMutex, pdMS_TO_TICKS(100)) == pdTRUE)
  {
    // Calculate starting index (oldest message)
    int startIdx = (logBufferCount < LOG_BUFFER_SIZE) ? 0 : logBufferIndex;

    for (int i = 0; i < logBufferCount; i++)
    {
      int idx = (startIdx + i) % LOG_BUFFER_SIZE;

      if (i > 0)
        json += ",";

      // JSON-escape the log line character by character
      json += "\"";
      for (int j = 0; logBuffer[idx][j] != '\0'; j++) {
        char c = logBuffer[idx][j];
        if      (c == '\\') json += "\\\\";
        else if (c == '"')  json += "\\\"";
        else if (c == '\n') json += "\\n";
        else if (c == '\r') { /* skip */ }
        else if (c == '\t') json += "\\t";
        else if ((uint8_t)c < 0x20) { char u[8]; snprintf(u, sizeof(u), "\\u%04x", (uint8_t)c); json += u; }
        else                json += c;
      }
      json += "\"";
    }

    xSemaphoreGive(logMutex);
  }

  json += "]";
  return json;
}

/*
 * Get all log messages as HTML (for direct display)
 */
String getLogMessagesHTML()
{
  if (logMutex == NULL)
    return "";

  String html = "";

  if (xSemaphoreTake(logMutex, pdMS_TO_TICKS(100)) == pdTRUE)
  {
    // Calculate starting index (oldest message)
    int startIdx = (logBufferCount < LOG_BUFFER_SIZE) ? 0 : logBufferIndex;

    for (int i = 0; i < logBufferCount; i++)
    {
      int idx = (startIdx + i) % LOG_BUFFER_SIZE;

      // HTML-escape the log line character by character
      for (int j = 0; logBuffer[idx][j] != '\0'; j++) {
        char c = logBuffer[idx][j];
        if      (c == '&') html += "&amp;";
        else if (c == '<') html += "&lt;";
        else if (c == '>') html += "&gt;";
        else               html += c;
      }
      html += "<br>";
    }

    xSemaphoreGive(logMutex);
  }

  return html;
}
