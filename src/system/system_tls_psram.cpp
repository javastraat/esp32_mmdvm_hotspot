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
 * system_tls_psram.cpp - HTTPS (mbedTLS) memory in PSRAM, see system_tls_psram.h
 */

#include "src/system/system_tls_psram.h"
#include <Arduino.h>
#include <esp_heap_caps.h>
#include "src/system/system_logger.h"

// Exported by the core's mbedTLS (platform.c); declared here so no mbedTLS config header is needed.
extern "C" int mbedtls_platform_set_calloc_free(void *(*calloc_func)(size_t, size_t),
                                                void (*free_func)(void *));

static void *tlsCalloc(size_t n, size_t size) {
  void *p = heap_caps_calloc(n, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!p) p = heap_caps_calloc(n, size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  return p;
}

static void tlsFree(void *p) {
  heap_caps_free(p);     // works for PSRAM and internal blocks
}

void initTlsPsram() {
  if (!psramFound()) {
    addLogMessage("[TLS] No PSRAM: HTTPS buffers stay in internal RAM");
    return;
  }
  mbedtls_platform_set_calloc_free(tlsCalloc, tlsFree);
  addLogMessage("[TLS] HTTPS buffers in PSRAM");
  // Every malloc up to 4 KB (the core's CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL) went to internal RAM, so
  // web pages, JSON and Strings slowly ate it: after some hours the minimum reached 0 KB, the web
  // server stopped answering and HTTPS failed in esp-aes (its DMA bounce buffer must be internal).
  // From here on only allocations up to 128 bytes prefer internal RAM; the rest goes to PSRAM first.
  // Code that needs internal or DMA memory (Wi-Fi, lwIP, display, AES, FreeRTOS) asks for it explicitly.
  heap_caps_malloc_extmem_enable(128);
  addLogMessage("[MEM] Allocations above 128 bytes in PSRAM");
}
