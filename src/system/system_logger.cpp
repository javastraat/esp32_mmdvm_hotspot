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
#include <esp_timer.h>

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

// "[hh:mm:ss] " uptime in front of every line ("[2d 03:04:05] " after a day), USB and web log alike.
// esp_timer is 64-bit: no wrap after 49 days like millis().
static void uptimePrefix(char *out, size_t n)
{
  uint64_t s = (uint64_t)esp_timer_get_time() / 1000000ULL;
  unsigned d = (unsigned)(s / 86400), h = (unsigned)(s / 3600 % 24), m = (unsigned)(s / 60 % 60), sec = (unsigned)(s % 60);
  if (d) snprintf(out, n, "[%ud %02u:%02u:%02u] ", d, h, m, sec);
  else snprintf(out, n, "[%02u:%02u:%02u] ", h, m, sec);
}

// USB only: a few symbols the log uses become plain ASCII, so a terminal that does not read UTF-8
// (it showed "Net‚ÜíRF") prints them right. Other characters (accented names) are left as they are.
// Work buffers, used only under logMutex (or before it exists, single-threaded at boot). Not on the
// stack of every logging task (~1 KB, the LED task has about 1 KB free) and not static in internal RAM:
// allocated once, in PSRAM when there is some.
static const size_t SERIAL_OUT_SIZE = 600, LOG_LINE_SIZE = 512;
static char *serialOut = nullptr;
static char *logLine = nullptr;

static bool workBuffers()
{
  if (serialOut && logLine) return true;
  if (!serialOut) serialOut = (char *)heap_caps_malloc(SERIAL_OUT_SIZE, MALLOC_CAP_SPIRAM);
  if (!serialOut) serialOut = (char *)heap_caps_malloc(SERIAL_OUT_SIZE, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!logLine) logLine = (char *)heap_caps_malloc(LOG_LINE_SIZE, MALLOC_CAP_SPIRAM);
  if (!logLine) logLine = (char *)heap_caps_malloc(LOG_LINE_SIZE, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  return serialOut && logLine;
}

static void printSerialLine(const char *line)
{
  char *out = serialOut;
  const size_t outSize = SERIAL_OUT_SIZE;
  size_t o = 0;
  for (const uint8_t *p = (const uint8_t *)line; *p && o < outSize - 4; p++) {
    if (p[0] == 0xE2 && p[1] == 0x86 && (p[2] == 0x92 || p[2] == 0x90)) {          // → ←
      out[o++] = p[2] == 0x92 ? '-' : '<';
      out[o++] = p[2] == 0x92 ? '>' : '-';
      p += 2;
    } else if (p[0] == 0xE2 && p[1] == 0x80 && (p[2] == 0x93 || p[2] == 0x94)) {   // – —
      out[o++] = '-';
      p += 2;
    } else if (p[0] == 0xE2 && p[1] == 0x80 && p[2] == 0xA6) {                     // …
      out[o++] = '.'; out[o++] = '.'; out[o++] = '.';
      p += 2;
    } else {
      out[o++] = (char)*p;
    }
  }
  out[o] = 0;
  Serial.println(out);
}

/*
 * Add a log message to circular buffer (thread-safe)
 */
void addLogMessage(const String &message)
{
  // Blank lines (the boot banner) stay blank; every other line gets the uptime in front.
  // USB gets the whole line, the web log buffer keeps LOG_LINE_MAX_LENGTH of it (as before).
  auto build = [&]() {
    if (message.length()) {
      uptimePrefix(logLine, LOG_LINE_SIZE);
      strlcat(logLine, message.c_str(), LOG_LINE_SIZE);
    } else {
      logLine[0] = 0;
    }
  };

  if (!workBuffers()) {                            // no memory at all: plain line, as before
    Serial.println(message);
    return;
  }

  if (logMutex == NULL)
  {
    // If mutex not ready (boot, one task), just print to serial
    build();
    printSerialLine(logLine);
    return;
  }

  // Take mutex
  if (xSemaphoreTake(logMutex, pdMS_TO_TICKS(100)) == pdTRUE)
  {
    build();
    // Add to circular buffer
    strlcpy(logBuffer[logBufferIndex], logLine, LOG_LINE_MAX_LENGTH);
    logBufferIndex = (logBufferIndex + 1) % LOG_BUFFER_SIZE;

    if (logBufferCount < LOG_BUFFER_SIZE)
    {
      logBufferCount++;
    }

    // Print to Serial while holding mutex (prevents interleaved output)
    printSerialLine(logLine);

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
