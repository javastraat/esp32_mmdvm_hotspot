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
 * system_fwcheck.h - Remote firmware check (latest version + OTA file size) in the background
 *
 * The Firmware page used to make two HTTPS requests to GitHub while building the page, inside
 * the web server task. An HTTPS connection needs ~40-50 KB of internal RAM, which made the heap
 * drop to ~1.7 KB with failed allocations. Now the page only shows the stored result and the check
 * runs later from the web server's main loop.
 */

#ifndef SYSTEM_FWCHECK_H
#define SYSTEM_FWCHECK_H

#include <Arduino.h>

struct RemoteFirmwareInfo {
  bool          checked;        // at least one check has finished
  bool          running;        // a check is in progress right now
  String        latestVersion;  // "N/A" if the version file could not be read
  size_t        otaSize;        // 0 if the OTA file size could not be read
  unsigned long checkedAtMs;    // millis() of the last finished check
};

// Copy of the current result (thread-safe)
RemoteFirmwareInfo getRemoteFirmwareInfo();

// Ask for a check unless one is already pending/running. force=false only asks when there is no
// result yet or the last one is older than maxAgeMs.
// why: shown in the log line of the result ("Firmware page", "Check now", "after boot"...)
void requestRemoteFirmwareCheck(bool force, unsigned long maxAgeMs = 60UL * 60UL * 1000UL, const char *why = nullptr);

// Update banner: what the last check says about the running firmware. FW_UPDATE_PENDING while there is
// no result yet. NEWER = the latest version has a later date; REBUILD = same version, but the update file
// differs in size from the running firmware (a second release on the same day).
enum FwUpdateKind { FW_UPDATE_PENDING = -1, FW_UPDATE_NONE = 0, FW_UPDATE_NEWER = 1, FW_UPDATE_REBUILD = 2 };
FwUpdateKind firmwareUpdateKind(const RemoteFirmwareInfo &r);

// Also starts the automatic check (update banner on, fwCheckHours > 0): once after boot and then every
// fwCheckHours, each time only when the radio, the list downloads and the web pages are quiet.
// Runs a requested check (~1.5 s after the request). Call from the web server task's main loop,
// after server.handleClient(), so the HTTPS connection uses that task's stack (no extra task).
void processRemoteFirmwareCheck();

#endif // SYSTEM_FWCHECK_H
