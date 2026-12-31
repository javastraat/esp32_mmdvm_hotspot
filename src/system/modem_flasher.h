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
 * modem_flasher.h - MMDVM Modem Firmware Flasher
 *
 * STM32 bootloader protocol implementation for RTOS version
 * Allows flashing MMDVM modem firmware via web interface
 */

#ifndef MODEM_FLASHER_H
#define MODEM_FLASHER_H

#include <Arduino.h>
#include "include/config.h"

// Serial2 for MMDVM communication
#define MMDVM_SERIAL Serial2

// STM32 Bootloader Protocol Constants
#define STM32_SYNC_BYTE 0x7F
#define STM32_ACK 0x79
#define STM32_NACK 0x1F

// STM32 Commands
#define STM32_CMD_GET 0x00
#define STM32_CMD_GID 0x02
#define STM32_CMD_RM 0x11
#define STM32_CMD_WM 0x31

// Flash Memory
#define FLASH_START_ADDR 0x08000000
#define MAX_WRITE_SIZE 256

// Global state for modem flasher
extern bool modemInBootloaderMode;
extern bool modemFlashInProgress;
extern int modemFlashProgress; // 0-100 percentage
extern String modemFlashStatus;
extern bool modemFlashLocked;    // the last update stopped at a lock of the chip: the page offers to unlock
extern bool modemNeedsRestart;   // the modem was in update mode, the radio works again after a restart
extern uint8_t* modemFirmwareBuffer;
extern size_t modemFirmwareSize;

// Function declarations
void initModemSerial();
String getModemVersion();
bool modemWaitForAck(const char *context);
bool modemSendCommand(uint8_t cmd);
bool modemSyncBootloader();
bool modemEraseFlash(bool unlock);       // unlock = also remove a lock (wipes the old firmware)
void modemFlashFailed(const String &why); // modem back to normal mode, "ERROR: why" on the page
bool modemWriteMemory(uint32_t address, uint8_t *data, uint16_t length);
void modemEnterBootloader();
void modemExitBootloader();

#endif // MODEM_FLASHER_H
