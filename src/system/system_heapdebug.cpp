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
 * system_heapdebug.cpp - Internal heap measurement (diagnostics only, see system_heapdebug.h)
 */

#include "src/system/system_heapdebug.h"

#if HEAP_DEBUG

#include <Arduino.h>
#include <esp_heap_caps.h>
#include "src/system/system_logger.h"

static const uint32_t INTERNAL_CAPS = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;

// Filled by the failed-allocation callback (which must not allocate or log itself)
static volatile uint32_t failedCount = 0;
static volatile size_t   failedSize  = 0;
static volatile uint32_t failedCaps  = 0;
static const char* volatile failedFunc = nullptr;

static void onAllocFailed(size_t size, uint32_t caps, const char* functionName) {
  failedSize = size;
  failedCaps = caps;
  failedFunc = functionName;
  failedCount = failedCount + 1;
}

void heapDebugMark(const char* where) {
  char line[120];
  snprintf(line, sizeof(line), "[HEAP] %s: int=%u min=%u blk=%u ps=%u",
           where,
           (unsigned)heap_caps_get_free_size(INTERNAL_CAPS),
           (unsigned)heap_caps_get_minimum_free_size(INTERNAL_CAPS),
           (unsigned)heap_caps_get_largest_free_block(INTERNAL_CAPS),
           (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
  addLogMessage(String(line));
}

// Free stack of every task, a few tasks per log line
static void logTaskStacks() {
  UBaseType_t count = uxTaskGetNumberOfTasks();
  TaskStatus_t* tasks = (TaskStatus_t*)heap_caps_malloc(count * sizeof(TaskStatus_t), MALLOC_CAP_SPIRAM);
  if (!tasks) return;
  count = uxTaskGetSystemState(tasks, count, nullptr);

  char line[120];
  int len = snprintf(line, sizeof(line), "[HEAP] stack free:");
  for (UBaseType_t i = 0; i < count; i++) {
    char item[40];
    int n = snprintf(item, sizeof(item), " %s=%u", tasks[i].pcTaskName,
                     (unsigned)tasks[i].usStackHighWaterMark);
    if (len + n >= (int)sizeof(line)) {
      addLogMessage(String(line));
      len = snprintf(line, sizeof(line), "[HEAP] stack free:");
    }
    len += snprintf(line + len, sizeof(line) - len, "%s", item);
  }
  addLogMessage(String(line));
  heap_caps_free(tasks);
}

static void heapDebugTask(void*) {
  size_t   reportedMin    = SIZE_MAX;
  uint32_t reportedFailed = 0;
  uint32_t ticks          = 0;

  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(1000));
    ticks++;

    // New low point (report steps of 1 KB or more)
    size_t minNow = heap_caps_get_minimum_free_size(INTERNAL_CAPS);
    if (reportedMin == SIZE_MAX || minNow + 1024 <= reportedMin) {
      char where[48];
      snprintf(where, sizeof(where), "NEW LOW (uptime %lus)", (unsigned long)(millis() / 1000));
      heapDebugMark(where);
      reportedMin = minNow;
    }

    // Failed allocations since the last check
    uint32_t failedNow = failedCount;
    if (failedNow != reportedFailed) {
      char line[120];
      snprintf(line, sizeof(line), "[HEAP] ALLOC FAILED x%u: last %u bytes, caps=0x%x, in %s",
               (unsigned)(failedNow - reportedFailed), (unsigned)failedSize,
               (unsigned)failedCaps, failedFunc ? failedFunc : "?");
      addLogMessage(String(line));
      reportedFailed = failedNow;
    }

    // Periodic summary
    if (ticks % 120 == 0) {
      heapDebugMark("periodic");
      logTaskStacks();
    }
  }
}

void heapDebugInit() {
  heap_caps_register_failed_alloc_callback(onAllocFailed);
  heapDebugMark("boot");
  xTaskCreatePinnedToCore(heapDebugTask, "Heap Debug", 4096, nullptr, 1, nullptr, 0);
  addLogMessage("[HEAP] Heap debug active (HEAP_DEBUG true in include/config.h)");
}

#endif // HEAP_DEBUG
