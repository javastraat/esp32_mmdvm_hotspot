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
 * system_nets.h - Net reminder: a message a few minutes before a net starts
 *
 * The rules are in nets_logic.h. NVS "mmdvm/nets" (one string), so the configuration export and the
 * snapshots carry the list. Needs the clock (NTP) and the time zone; in the quiet hours nothing is told.
 * Screen: a notice at once, also over a call. Telegram: at once. Pager: a page to your own number (as the watch
 * list); it waits in the POCSAG queue until the radio is quiet.
 */
#pragma once
#include <Arduino.h>
#include "src/system/nets_logic.h"

void        netsLoad(const String &text);          // loadSettings()
int         netsGet(NetEntry *out);                // out[NETS_MAX]
NetResult   netsPut(uint32_t id, const NetEntry &n);   // id 0 = a new one
NetResult   netsSetWays(uint32_t id, uint8_t ways);
NetResult   netsRemove(uint32_t id);               // NET_SAVED = removed
const char *netsResultText(NetResult r);
bool        netsClock(int &wday, int &minute);     // the local time now, false = the clock is not set
void        processNets();                         // web server loop: looks at the clock
