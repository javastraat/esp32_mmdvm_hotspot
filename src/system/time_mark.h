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
 * time_mark.h - "when did it happen" marks where 0 means "never"
 *
 * "millis() | 1" kept a mark from being 0, but on an even millisecond it lies 1 ms in the future:
 * "now - mark" in that same millisecond wraps to 4294967295, so "less than 3 s ago" is false. The POCSAG
 * task sets its marks and tests them right after, so half the tests said "radio quiet" during a call.
 *
 * For deadlines ("until", compared signed) "| 1" is fine: 1 ms later does not matter there.
 */

#pragma once
#include <stdint.h>

// The mark for "now": never 0, never ahead of the clock
inline uint32_t timeMark(uint32_t now) { return now ? now : 1; }

// Was the mark set less than span ms ago? Read the mark before the clock when another task sets it.
inline bool timeMarkWithin(uint32_t mark, uint32_t now, uint32_t span) { return mark && now - mark < span; }
