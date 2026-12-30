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
 * system_bands.h - Band conditions (HF) and solar data from HamQSL.com, by N0NBH, with storm warnings from NOAA
 *
 * Off until switched on (Information > Band Conditions, or the TFT menu). Then downloaded every 3 hours (plus up to 20 minutes, other
 * for each hotspot) while the radio is quiet, through the gate of the lists (system_dirgate.h). Kept in LittleFS, so
 * a restart does not download again. N0NBH asks for at most one request an hour and credit to HAMQSL.com.
 * When HamQSL.com does not answer and its data is old: the numbers of NOAA, without the conditions per band.
 * NVS "mmdvm/bands" (bool). Shown on the web page and on a main screen of the TFT boards.
 */
#pragma once
#include <Arduino.h>
#include "src/system/bands_logic.h"

void   bandsLoad(bool on);                         // loadSettings()
bool   bandsOn();
bool   bandsSet(bool on);                          // false = could not be saved
bool   bandsGet(BandData &out);                    // any task. false = off, or nothing yet
String bandsWhy();                                 // why there is no (new) data, "" = nothing to tell
String bandsWhen(const BandData &d);               // local time of the data: "16:49", another day "29 Dec 16:49"
String bandsWarning(const BandData &d);            // storm or radio blackout, "" = none
int    bandsDayNow();                              // at the place of the hotspot: 1 = day, 0 = night, -1 = unknown
bool   bandsRefresh();                             // Server Lists page; false = off, or less than an hour ago
uint32_t bandsFetched();                           // clock of the last download, 0 = none
int    bandsHttpCode();
void   processBands();                             // web server loop
