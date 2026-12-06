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
 * system_ntp.h - NTP Time Synchronization
 */

#ifndef SYSTEM_NTP_H
#define SYSTEM_NTP_H

#include <Arduino.h>
#include <time.h>
#include "include/config.h"

// NTP status
extern volatile bool ntpSynced;
extern time_t lastSyncTime;

// Initialize NTP time synchronization
void initNtpTask();

// Applies the saved time settings (server, time zone or offsets, sync interval). Called by the NTP
// task at start and by the Time Settings save handler, so a change takes effect without a reboot.
void applyTimeConfig();

// Get current time as formatted string
String getCurrentTime();
String getCurrentDate();
String getCurrentDateTime();

// Get Unix timestamp
time_t getUnixTime();

// Check if time is synced
bool isTimeSynced();

#endif
