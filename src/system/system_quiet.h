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
 * system_quiet.h - Quiet hours (Hotspot Config page)
 *
 * From - to, every day: the screen goes dark and calls do not wake it (the knob or button does, for a
 * minute), no pop-ups, no Telegram messages, and the watch list tells nothing. A 112 always comes through.
 * The radio, DAPNET pages and everything on the web page go on as always. Not without a clock (NTP).
 * NVS "mmdvm/quiet_hours" (one string, see quiet_logic.h).
 */
#pragma once
#include <Arduino.h>
#include "src/system/quiet_logic.h"

static const uint32_t QUIET_SCREEN_MS = 60000;     // how long the screen stays on after an input

void       quietHoursLoad(const String &text);     // loadSettings()
QuietHours quietHoursGet();
bool       quietHoursSet(const QuietHours &q);     // applies at once; false = could not be saved
bool       quietHoursNow();                        // any task, cheap
void       processQuietHours();                    // web server loop: the log
