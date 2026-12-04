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
 * system_heapdebug.h - Internal heap measurement (diagnostics only)
 *
 * Enable with HEAP_DEBUG true in include/config.h. When it is false, HEAP_MARK() compiles to
 * nothing and no measurement code ends up in the firmware.
 *
 * Output goes to the log (USB serial and the web Serial Monitor), lines start with "[HEAP]":
 *   [HEAP] <where>: int=<free internal> min=<lowest ever> blk=<largest free block> ps=<free PSRAM>
 * plus a line for every new low, a stack report per task every 60 s, and a warning for every
 * failed allocation.
 */

#ifndef SYSTEM_HEAPDEBUG_H
#define SYSTEM_HEAPDEBUG_H

#include "include/config.h"

#if HEAP_DEBUG

void heapDebugInit();                 // call once in setup(), after the logger
void heapDebugMark(const char* where); // log the heap state at this point

#define HEAP_MARK(where) heapDebugMark(where)

#else

#define HEAP_MARK(where) do { } while (0)

#endif // HEAP_DEBUG

#endif // SYSTEM_HEAPDEBUG_H
