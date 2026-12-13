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
 * SD Card System Module
 * Handles SD card initialization, mounting, and database management
 */

#ifndef SYSTEM_SDCARD_H
#define SYSTEM_SDCARD_H

#include <SD.h>
#include <SPI.h>
#include "include/config.h"

// Custom SPI instance for SD Card
extern SPIClass sdSPI;

// SD Card mutex for thread-safe access
extern SemaphoreHandle_t sdCardMutex;

// SD Card status
extern bool sdCardMounted;
extern uint64_t sdCardSize;
extern uint64_t sdCardUsed;

// Task handle
extern TaskHandle_t sdCardTaskHandle;

// Function to create and start SD Card task
void initSdCardTask();

// SD Card task function
void sdCardTask(void *parameter);

// Helper functions
bool mountSDCard();

// Format the card (FAT32) from the web page: the request is carried out by the SD card task
enum { SD_FORMAT_IDLE = 0, SD_FORMAT_REQUESTED, SD_FORMAT_RUNNING, SD_FORMAT_DONE, SD_FORMAT_FAILED };
extern volatile uint8_t sdFormatState;
bool sdCardRequestFormat();               // false when a format is already under way
const char *sdCardFormatMessage();
void unmountSDCard();
bool createDatabaseDirectory();
bool checkDatabaseFiles();
void printSDCardInfo();

#endif // SYSTEM_SDCARD_H
