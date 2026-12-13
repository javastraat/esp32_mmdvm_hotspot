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
 * SD Card System Module Implementation
 */

#include "src/system/system_sdcard.h"
#include "src/system/system_logger.h"
#include "src/services/service_mqtt.h"
#include <esp_heap_caps.h>
#include "sd_diskio.h"   // sdcard_init/uninit: the card as a FatFs drive without mounting it (format)
#include "ff.h"          // f_mkfs


extern String mqttSdCardTaskTopic; // MQTT topic for SD card task status updates

// Custom SPI instance for SD Card (HSPI)
SPIClass sdSPI(HSPI);

// SD Card mutex for thread-safe access
SemaphoreHandle_t sdCardMutex = NULL;

// SD Card status variables
bool sdCardMounted = false;
uint64_t sdCardSize = 0;
uint64_t sdCardUsed = 0;

TaskHandle_t sdCardTaskHandle = NULL;

// ===== Format (web page "Format SD card") =====
// Runs in this task, which owns the card: the web handler only asks for it. Works on a card the hotspot
// cannot mount (Raspberry Pi card, exFAT, damaged), which is when a format is needed most.
volatile uint8_t sdFormatState = SD_FORMAT_IDLE;
static char sdFormatMsg[128] = "";

const char *sdCardFormatMessage() { return sdFormatMsg; }

bool sdCardRequestFormat()
{
  if (!sdCardTaskHandle || sdFormatState == SD_FORMAT_REQUESTED || sdFormatState == SD_FORMAT_RUNNING) return false;
  strlcpy(sdFormatMsg, "Waiting for the SD card task...", sizeof(sdFormatMsg));
  sdFormatState = SD_FORMAT_REQUESTED;
  xTaskNotifyGive(sdCardTaskHandle);   // wakes the task from its 60 s wait
  return true;
}

static void sdFormatFail(const char *why)
{
  strlcpy(sdFormatMsg, why, sizeof(sdFormatMsg));
  sdFormatState = SD_FORMAT_FAILED;
  addLogMessage(String("[SD Card Task] Format failed: ") + why);
}

static void sdCardDoFormat()
{
  sdFormatState = SD_FORMAT_RUNNING;
  strlcpy(sdFormatMsg, "Formatting...", sizeof(sdFormatMsg));
  addLogMessage("[SD Card Task] Format requested from the web page");

  // Nobody else on the card meanwhile: caller lookups and downloads take this mutex too
  if (xSemaphoreTake(sdCardMutex, pdMS_TO_TICKS(10000)) != pdTRUE) {
    sdFormatFail("SD card busy (a download is running), try again later");
    return;
  }
  if (sdCardMounted) SD.end();
  sdCardMounted = false;

  // Register the card with FatFs without mounting it (as SD.begin does before its mount)
  uint8_t pdrv = sdcard_init(SD_CS_PIN, &sdSPI, 4000000);
  if (pdrv == 0xFF) {
    xSemaphoreGive(sdCardMutex);
    sdFormatFail("Could not set up the SD card driver");
    return;
  }
  char drv[3] = {(char)('0' + pdrv), ':', 0};

  // A larger work buffer lets f_mkfs write many sectors at once (much faster on a big card)
  const size_t workLen = 32768;
  void *work = heap_caps_malloc(workLen, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  size_t len = workLen;
  if (!work) { len = FF_MAX_SS; work = malloc(len); }
  if (!work) {
    sdcard_uninit(pdrv);
    xSemaphoreGive(sdCardMutex);
    sdFormatFail("Out of memory");
    return;
  }

  // FAT32 (FAT16 on a card under 64 MB), in an MBR partition: also for cards over 32 GB, which a
  // computer would make exFAT. Writing the empty FAT of a big card keeps core 0 busy for tens of
  // seconds without a pause, so the idle-task watchdog on core 0 is off meanwhile.
  unsigned long t0 = millis();
  const MKFS_PARM opt = {(BYTE)(FM_FAT | FM_FAT32), 0, 0, 0, 0};
  disableCore0WDT();
  FRESULT res = f_mkfs(drv, &opt, work, len);
  enableCore0WDT();
  free(work);
  sdcard_unmount(pdrv);
  sdcard_uninit(pdrv);

  if (res != FR_OK) {
    xSemaphoreGive(sdCardMutex);
    char m[96];
    snprintf(m, sizeof(m), res == FR_NOT_READY ? "No SD card found (FatFs error %d)" : "Format did not complete (FatFs error %d)", (int)res);
    sdFormatFail(m);
    return;
  }

  bool mounted = mountSDCard();
  if (mounted) createDatabaseDirectory();
  xSemaphoreGive(sdCardMutex);
  if (!mounted) {
    sdFormatFail("Formatted, but the card does not mount again: take it out and put it back");
    return;
  }
  sdCardSize = SD.cardSize() / (1024 * 1024);
  snprintf(sdFormatMsg, sizeof(sdFormatMsg), "SD card formatted (FAT32, %lu MB) in %lu s",
           (unsigned long)(SD.totalBytes() / (1024 * 1024)), (millis() - t0) / 1000);
  sdFormatState = SD_FORMAT_DONE;
  addLogMessage(String("[SD Card Task] ") + sdFormatMsg);
  publishMqtt(mqttSdCardTaskTopic.c_str(), "{\"event\":\"formatted\"}");
}

void initSdCardTask()
{
  // Create mutex for SD card access
  sdCardMutex = xSemaphoreCreateMutex();
  if (sdCardMutex == NULL)
  {
    addLogMessage("[SD Card] ERROR: Failed to create mutex!");
    publishMqtt(mqttSdCardTaskTopic.c_str(), "{\"event\":\"mutex_failed\"}");
    return;
  }

  BaseType_t result = xTaskCreatePinnedToCore(
      sdCardTask,
      "SD Card Task",
      SDCARD_TASK_STACK,
      NULL,
      SDCARD_TASK_PRIORITY,
      &sdCardTaskHandle,
      0 // Run on core 0
  );
  if (result != pdPASS)
    log_e("[SD Card] Task creation FAILED! Free heap: %u", ESP.getFreeHeap());
}

/*
 * TASK: SD Card Monitoring
 * Priority: Medium - Storage management
 *
 * This task handles:
 * - SD card initialization and mounting
 * - Creating database directory structure
 * - Monitoring SD card health
 * - Managing database files
 */
void sdCardTask(void *parameter)
{
  addLogMessage("[SD Card Task] Started");
  publishMqtt(mqttSdCardTaskTopic.c_str(), "{\"event\":\"started\"}");

  // Initialize SPI for SD Card with custom SPI instance
  sdSPI.begin(SD_SCLK_PIN, SD_MISO_PIN, SD_MOSI_PIN, SD_CS_PIN);

  // Small delay to ensure SPI is ready
  vTaskDelay(100 / portTICK_PERIOD_MS);

  // Try to mount SD Card
  if (mountSDCard())
  {
    addLogMessage("[SD Card Task] SD Card mounted successfully");
    printSDCardInfo();

    // Create database directory if it doesn't exist
    if (createDatabaseDirectory())
    {
      addLogMessage("[SD Card Task] Database directory ready");
      publishMqtt(mqttSdCardTaskTopic.c_str(),
                  "{\"event\":\"db_dir_ready\",\"path\":\"" + String(SDCARD_DATABASE_DIR) + "\"}");
    }

    // Check for database files
    if (checkDatabaseFiles())
    {
      addLogMessage("[SD Card Task] Database files found");
      publishMqtt(mqttSdCardTaskTopic.c_str(), "{\"event\":\"db_files_found\"}");
    }
    else
    {
      addLogMessage("[SD Card Task] SQLite database not found - download required");
      publishMqtt(mqttSdCardTaskTopic.c_str(), "{\"event\":\"db_files_missing\"}");
    }
  }
  else
  {
    addLogMessage("[SD Card Task] Failed to mount SD Card");
    publishMqtt(mqttSdCardTaskTopic.c_str(), "{\"event\":\"mount_failed\"}");
  }

  // Monitor SD Card status
  static bool lastFilesExist = true; // Track previous state to avoid spam

  while (true)
  {
    if (sdFormatState == SD_FORMAT_REQUESTED) sdCardDoFormat();

    if (sdCardMounted)
    {
      // Try to acquire mutex before touching the SD/SPI bus.
      // Use a short timeout so we skip this cycle rather than block
      // if a download is currently holding the mutex.
      if (xSemaphoreTake(sdCardMutex, pdMS_TO_TICKS(200)) == pdTRUE)
      {
        // Update SD card statistics
        uint8_t cardType = SD.cardType();
        if (cardType != CARD_NONE)
        {
          sdCardSize = SD.cardSize() / (1024 * 1024);  // Convert to MB
          sdCardUsed = SD.usedBytes() / (1024 * 1024); // Convert to MB

          // Check if SQLite database exists (CSV not needed for operations)
          bool filesExist = SD.exists(SDCARD_SQLITE_FILE);

          // Only print warning if state changed from present to missing
          if (!filesExist && lastFilesExist)
          {
            addLogMessage("[SD Card Task] Warning: SQLite database missing!");
            publishMqtt(mqttSdCardTaskTopic.c_str(), "{\"event\":\"db_missing_warning\"}");
          }
          lastFilesExist = filesExist;
        }
        else
        {
          addLogMessage("[SD Card Task] SD Card removed or disconnected");
          publishMqtt(mqttSdCardTaskTopic.c_str(), "{\"event\":\"card_removed\"}");
          sdCardMounted = false;
          lastFilesExist = false; // Reset state when card removed
        }

        xSemaphoreGive(sdCardMutex);
      }
      // else: mutex busy (download in progress) - skip this monitoring cycle
    }
    else
    {
      // Try to remount if card was removed
      addLogMessage("[SD Card Task] Attempting to remount SD Card...");
      publishMqtt(mqttSdCardTaskTopic.c_str(), "{\"event\":\"remounting\"}");
      if (mountSDCard())
      {
        addLogMessage("[SD Card Task] SD Card remounted successfully");
        printSDCardInfo();

        // Check for database files after remount
        if (checkDatabaseFiles())
        {
          addLogMessage("[SD Card Task] SQLite database found after remount");
          publishMqtt(mqttSdCardTaskTopic.c_str(), "{\"event\":\"db_files_found\"}");
          lastFilesExist = true;
        }
        else
        {
          publishMqtt(mqttSdCardTaskTopic.c_str(), "{\"event\":\"db_files_missing\"}");
          lastFilesExist = false;
        }
      }
    }

    ulTaskNotifyTake(pdTRUE, SDCARD_CHECK_INTERVAL / portTICK_PERIOD_MS);   // a format request wakes it early
  }
}

/*
 * Mount SD Card
 */
bool mountSDCard()
{
  // Use the custom SPI instance
  if (!SD.begin(SD_CS_PIN, sdSPI))
  {
    addLogMessage("[SD Card Task] Card Mount Failed");
    publishMqtt(mqttSdCardTaskTopic.c_str(), "{\"event\":\"mount_failed\"}");
    sdCardMounted = false;
    return false;
  }

  uint8_t cardType = SD.cardType();
  if (cardType == CARD_NONE)
  {
    addLogMessage("[SD Card Task] No SD card attached");
    publishMqtt(mqttSdCardTaskTopic.c_str(), "{\"event\":\"no_card\"}");
    sdCardMounted = false;
    return false;
  }

  sdCardMounted = true;
  return true;
}

/*
 * Unmount SD Card
 */
void unmountSDCard()
{
  SD.end();
  sdCardMounted = false;
  addLogMessage("[SD Card Task] SD Card unmounted");
  publishMqtt(mqttSdCardTaskTopic.c_str(), "{\"event\":\"unmounted\"}");
}

/*
 * Create database directory structure
 */
bool createDatabaseDirectory()
{
  if (!sdCardMounted)
  {
    return false;
  }

  // Check if directory exists
  if (SD.exists(SDCARD_DATABASE_DIR))
  {
    addLogMessage("[SD Card Task] Database directory exists");
    publishMqtt(mqttSdCardTaskTopic.c_str(),
                "{\"event\":\"db_dir_exists\",\"path\":\"" + String(SDCARD_DATABASE_DIR) + "\"}");
    return true;
  }

  // Create directory
  if (SD.mkdir(SDCARD_DATABASE_DIR))
  {
    addLogMessage("[SD Card Task] Database directory created");
    publishMqtt(mqttSdCardTaskTopic.c_str(),
                "{\"event\":\"db_dir_created\",\"path\":\"" + String(SDCARD_DATABASE_DIR) + "\"}");
    return true;
  }
  else
  {
    addLogMessage("[SD Card Task] Failed to create database directory");
    publishMqtt(mqttSdCardTaskTopic.c_str(),
                "{\"event\":\"db_dir_create_failed\",\"path\":\"" + String(SDCARD_DATABASE_DIR) + "\"}");
    return false;
  }
}

/*
 * Check if database files exist (with detailed output)
 */
bool checkDatabaseFiles()
{
  if (!sdCardMounted)
  {
    return false;
  }

  // Only check SQLite database (CSV not needed for operations)
  bool sqliteExists = SD.exists(SDCARD_SQLITE_FILE);

  if (sqliteExists)
  {
    File sqliteFile = SD.open(SDCARD_SQLITE_FILE);
    if (sqliteFile)
    {
      addLogMessage("[SD Card Task] SQLite database: " + String(SDCARD_SQLITE_FILE) +
                    " (" + String(sqliteFile.size()) + " bytes)");
      publishMqtt(mqttSdCardTaskTopic.c_str(),
                  "{\"event\":\"db_file_info\",\"path\":\"" + String(SDCARD_SQLITE_FILE) +
                  "\",\"bytes\":" + String(sqliteFile.size()) + "}");
      sqliteFile.close();
    }
  }
  else
  {
    addLogMessage("[SD Card Task] SQLite database not found: " + String(SDCARD_SQLITE_FILE));
    publishMqtt(mqttSdCardTaskTopic.c_str(),
                "{\"event\":\"db_file_missing\",\"path\":\"" + String(SDCARD_SQLITE_FILE) + "\"}");
  }

  return sqliteExists;
}

/*
 * Print SD Card information
 */
void printSDCardInfo()
{
  if (!sdCardMounted)
  {
    addLogMessage("[SD Card Task] SD Card not mounted");
    publishMqtt(mqttSdCardTaskTopic.c_str(), "{\"event\":\"not_mounted\"}");
    return;
  }

  uint8_t cardType = SD.cardType();

  const char* cardTypeStr;
  switch (cardType)
  {
  case CARD_MMC:  cardTypeStr = "MMC";     break;
  case CARD_SD:   cardTypeStr = "SDSC";    break;
  case CARD_SDHC: cardTypeStr = "SDHC";   break;
  default:        cardTypeStr = "UNKNOWN"; break;
  }

  uint64_t cardSizeMB = SD.cardSize() / (1024 * 1024);
  uint64_t usedMB     = SD.usedBytes() / (1024 * 1024);
  uint64_t freeMB     = cardSizeMB - usedMB;

  addLogMessage("[SD Card Task] Card Type: " + String(cardTypeStr));
  addLogMessage("[SD Card Task] Total: " + String((uint32_t)cardSizeMB) + " MB"
                + "  Used: " + String((uint32_t)usedMB) + " MB"
                + "  Free: " + String((uint32_t)freeMB) + " MB");

  publishMqtt(mqttSdCardTaskTopic.c_str(),
              "{\"event\":\"card_info\""
              ",\"card_type\":\"" + String(cardTypeStr) + "\""
              ",\"size_mb\":" + String((uint32_t)cardSizeMB) +
              ",\"used_mb\":" + String((uint32_t)usedMB) +
              ",\"free_mb\":" + String((uint32_t)freeMB) + "}");
}
