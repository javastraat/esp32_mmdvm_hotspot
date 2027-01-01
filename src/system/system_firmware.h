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
 * system_firmware.h - Firmware OTA Update Handler Declarations
 */

#ifndef SYSTEM_FIRMWARE_H
#define SYSTEM_FIRMWARE_H

#include <Arduino.h>
#include <FS.h>

// Firmware version strings
extern String firmwareVersion;
extern String modemFirmwareVersion;

// Parsed modem firmware fields (populated by parseModemFirmwareVersion())
extern String modemFwHardware;   // e.g. "MMDVM_HS_Hat"
extern String modemFwVersion;    // e.g. "v1.6.1"
extern String modemFwDate;       // e.g. "20260130"
extern String modemFwCrystal;    // e.g. "14.7456MHz"
extern String modemFwChip;       // e.g. "ADF7021"
extern String modemFwAuthors;    // e.g. "CA6JAU, G4KLX, PD2EMC"
extern String modemFwGitId;      // e.g. "#192cba3"
extern volatile bool modemFwLights;   // it takes CMD_SET_LIGHTS

// Newer modem firmware lists what it can do after the authors ("... CA6JAU Lights ModeOffsets SerialSpeed"):
// cuts that off the authors and returns it, empty = nothing listed
String splitModemFeatures(String &authors);

// Initialize firmware versions
void initFirmwareVersions();

// Parse modemFirmwareVersion into its component fields
void parseModemFirmwareVersion();

// Partition switch handler
void handleSwitchPartition(const char *targetLabel);

#endif // SYSTEM_FIRMWARE_H
