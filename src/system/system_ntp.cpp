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
 * system_ntp.cpp - NTP Time Synchronization Implementation
 */

// ...existing code...
#include "src/system/system_ntp.h"
#include "src/system/psram_task.h"
#include "src/system/system_logger.h"
#include "src/system/system_eth.h"
#include "include/config.h"
#include "src/services/service_mqtt.h"
#include <WiFi.h>
#include "esp_sntp.h"

extern String   ntpServer;
extern String   ntpTimezone;
extern int32_t  ntpGmtOffsetSec;
extern int32_t  ntpDaylightOffsetSec;
extern uint32_t ntpSyncIntervalMs;

// configTzTime()/configTime() keep the server name pointer, so it must outlive ntpServer changes
static char ntpServerBuf[64];

// Task handle for stack monitoring
TaskHandle_t ntpTaskHandle = NULL;

// SNTP runs only while the NTP task has started it and the network is up. WiFi.hostByName() in core 3.x
// (also used inside NetworkClient / NetworkClientSecure::connect(host)) clears the lwIP DNS cache from
// the caller's task, without the lwIP lock, on its first call after "any interface has an IP" flips
// (boot, full outage, back online). An SNTP lookup pending at that moment gets its callback in the
// wrong task and lwIP asserts in sys_untimeout (found by Fernando, PU2TQF, CE commit f78a48a). So SNTP
// is stopped while offline, and the task makes that first hostByName call itself, with SNTP stopped,
// before (re)starting it.
static volatile bool ntpSntpActive = false;

void applyTimeConfig()
{
  strlcpy(ntpServerBuf, ntpServer.c_str(), sizeof(ntpServerBuf));
  if (!ntpSntpActive) return;          // the NTP task applies it when it (re)starts SNTP
  esp_sntp_set_sync_interval(ntpSyncIntervalMs);
  if (ntpTimezone.length() > 0)
    configTzTime(ntpTimezone.c_str(), ntpServerBuf);          // POSIX rule: summer time by itself
  else
    configTime(ntpGmtOffsetSec, ntpDaylightOffsetSec, ntpServerBuf);
}

static bool ntpNetworkUp()
{
  return WiFi.status() == WL_CONNECTED || ethConnected;
}

// Make the first hostByName call after an IP change here, while SNTP has no lookup pending, then start SNTP
static void ntpStartSntp()
{
  IPAddress ip, dummy;
  const char *name = ntpServer.c_str();
  if (ip.fromString(name)) name = "pool.ntp.org";   // an IP literal would skip the cache check
  Network.hostByName(name, dummy);
  ntpSntpActive = true;
  applyTimeConfig();
}

static void ntpStopSntp()
{
  ntpSntpActive = false;
  if (esp_sntp_enabled()) esp_sntp_stop();
}

// Wake the NTP task on network changes (runs in the Arduino event task: only a notify here)
static void ntpNetEvent(arduino_event_id_t event, arduino_event_info_t info)
{
  switch (event) {
    case ARDUINO_EVENT_WIFI_STA_DISCONNECTED:
    case ARDUINO_EVENT_WIFI_STA_LOST_IP:
    case ARDUINO_EVENT_WIFI_STA_GOT_IP:
    case ARDUINO_EVENT_ETH_DISCONNECTED:
    case ARDUINO_EVENT_ETH_LOST_IP:
    case ARDUINO_EVENT_ETH_GOT_IP:
      if (ntpTaskHandle) xTaskNotifyGive(ntpTaskHandle);
      break;
    default:
      break;
  }
}

// Wait up to ms, or until a network change; keeps SNTP stopped while offline and restarts it when back
static void ntpWaitAndTrack(uint32_t ms)
{
  ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(ms));
  vTaskDelay(pdMS_TO_TICKS(200));      // let ethConnected / WiFi status settle after the event
  bool up = ntpNetworkUp();
  if (!up && ntpSntpActive) {
    ntpStopSntp();
    addLogMessage("[NTP Task] Network down, time sync paused");
  } else if (up && !ntpSntpActive) {
    ntpStartSntp();
    addLogMessage("[NTP Task] Network back, time sync restarted");
  }
}

extern String mqttNtpTaskTopic;

// NTP status variables
volatile bool ntpSynced = false;
time_t lastSyncTime = 0;

// Forward declaration
void ntpTask(void *parameter);

/*
 * Initialize NTP time synchronization task
 */
void initNtpTask()
{
  // Create NTP task on core 0 with normal priority
  BaseType_t result = startPsramTask(                // stack in PSRAM: this task may not use the flash (psram_task.h)
      ntpTask,           // Task function
      "NTP Task",        // Task name
      NTP_TASK_STACK,    // Stack size
      NULL,              // Parameters
      NTP_TASK_PRIORITY, // Priority
      &ntpTaskHandle,    // Task handle
      0                  // Core 0
  );
  if (result != pdPASS)
    log_e("[NTP] Task creation FAILED! Free heap: %u", ESP.getFreeHeap());
  else
    Network.onEvent(ntpNetEvent);

  addLogMessage("[NTP Task] Started");
  publishMqtt(mqttNtpTaskTopic.c_str(), "{\"event\":\"started\"}");
}

/*
 * NTP synchronization task
 * Syncs time when network is available and periodically updates
 */
void ntpTask(void *parameter)
{
  // Wait for any network connection (WiFi OR Ethernet)
  while (WiFi.status() != WL_CONNECTED && !ethConnected)
  {
    vTaskDelay(1000 / portTICK_PERIOD_MS);
  }

  addLogMessage("[NTP Task] Network connected, initializing time sync");
  publishMqtt(mqttNtpTaskTopic.c_str(), "{\"event\":\"network_ready\"}");

  // Configure NTP with the saved server and time zone (was: compile-time defaults only, so changes on
  // the Network page never took effect)
  ntpStartSntp();
  addLogMessage("[NTP Task] Server " + ntpServer + ", time zone " +
                (ntpTimezone.length() ? ntpTimezone : "GMT" + String(ntpGmtOffsetSec) + "s + DST " + String(ntpDaylightOffsetSec) + "s"));

  // Wait for first time sync — keep retrying every 5s until success (no hard limit)
  struct tm timeinfo;
  while (!getLocalTime(&timeinfo))
  {
    addLogMessage("[NTP Task] Waiting for time sync...");
    bool wasActive = ntpSntpActive;
    ntpWaitAndTrack(5000);
    // Re-call configTime if it kept running (handles late DHCP); after an outage it was just restarted
    if (wasActive && ntpSntpActive) applyTimeConfig();
  }

  ntpSynced = true;
  lastSyncTime = time(NULL);
  addLogMessage("[NTP Task] Time synced: " + getCurrentDateTime());
  publishMqtt(mqttNtpTaskTopic.c_str(), "{\"event\":\"synced\",\"datetime\":\"" + getCurrentDateTime() + "\"}");

  // Periodic re-sync loop (hourly)
  while (true)
  {
    // Sleeps the interval, but wakes on network changes to pause / restart SNTP
    TickType_t until = xTaskGetTickCount() + pdMS_TO_TICKS(NTP_SYNC_INTERVAL_MS);
    while ((int32_t)(until - xTaskGetTickCount()) > 0)
      ntpWaitAndTrack((until - xTaskGetTickCount()) * portTICK_PERIOD_MS);

    if (ntpSntpActive)
    {
      struct tm timeinfo;
      if (getLocalTime(&timeinfo))
      {
        ntpSynced = true;
        lastSyncTime = time(NULL);
        addLogMessage("[NTP Task] Time re-synced: " + getCurrentDateTime());
        publishMqtt(mqttNtpTaskTopic.c_str(), "{\"event\":\"resynced\",\"datetime\":\"" + getCurrentDateTime() + "\"}");
      }
      else
      {
        addLogMessage("[NTP Task] Failed to re-sync time");
        publishMqtt(mqttNtpTaskTopic.c_str(), "{\"event\":\"resync_failed\"}");
      }
    }
  }
}

/*
 * Get current time as HH:MM:SS string
 */
String getCurrentTime()
{
  if (!ntpSynced)
    return "--:--:--";

  struct tm timeinfo;
  if (!getLocalTime(&timeinfo))
  {
    return "--:--:--";
  }

  char buffer[9];
  strftime(buffer, sizeof(buffer), "%H:%M:%S", &timeinfo);
  return String(buffer);
}

/*
 * Get current date as YYYY-MM-DD string
 */
String getCurrentDate()
{
  if (!ntpSynced)
    return "-------;--";

  struct tm timeinfo;
  if (!getLocalTime(&timeinfo))
  {
    return "------;--";
  }

  char buffer[11];
  strftime(buffer, sizeof(buffer), "%Y-%m-%d", &timeinfo);
  return String(buffer);
}

/*
 * Get current date and time as YYYY-MM-DD HH:MM:SS string
 */
String getCurrentDateTime()
{
  if (!ntpSynced)
    return "---------- --:--:--";

  struct tm timeinfo;
  if (!getLocalTime(&timeinfo))
  {
    return "---------- --:--:--";
  }

  char buffer[20];
  strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", &timeinfo);
  return String(buffer);
}

/*
 * Get Unix timestamp (seconds since epoch)
 */
time_t getUnixTime()
{
  if (!ntpSynced)
    return 0;
  return time(NULL);
}

/*
 * Check if time has been synced
 */
bool isTimeSynced()
{
  return ntpSynced;
}
