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
 * service_telegram.cpp - Telegram Bot Integration
 *
 * Provides async POCSAG-to-Telegram forwarding and a test-send endpoint.
 * Messages are queued to a background RTOS task that performs the HTTPS POST,
 * keeping web handlers and the POCSAG task fully non-blocking.
 *
 * TLS note: setInsecure() is used to skip CA certificate verification.
 * This is intentional for embedded use; the bot token itself authenticates
 * the connection to the correct Telegram server.
 */

#include "src/services/service_telegram.h"
#include "src/system/system_logger.h"
#include "include/config.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <esp_heap_caps.h>
#include "freertos/idf_additions.h"     // xTaskCreatePinnedToCoreWithCaps()
#include "src/system/system_eth.h"
#include "src/mmdvm/mmdvm_pocsag.h"  // FUNCTIONAL_NUMERIC

// Runtime settings (defined in esp32_mmdvm_hotspot.ino, loaded from NVS)
extern bool telegramEnabled;
extern String telegramBotToken;
extern String telegramChatId;
extern bool telegramRicForwardEnabled;
extern String telegramRicList;
extern uint16_t telegramRicCooldown;

// Task and queue. Internal RAM is scarce: the stack (8 KB) and the waiting messages (0.5 KB each) are in PSRAM
QueueHandle_t telegramQueue = NULL;   // of TelegramQueueItem *
TaskHandle_t telegramTaskHandle = NULL;

#define TELEGRAM_QUEUE_SIZE 8
#define TELEGRAM_MSG_MAX    512

struct TelegramQueueItem {
  char message[TELEGRAM_MSG_MAX];
  bool test;                       // from the TFT menu, which shows the result
};

volatile uint8_t telegramTestState = TG_TEST_NONE;
char telegramTestError[40] = "";
volatile bool telegramLastFailed = false;

// Per-RIC cooldown tracking
#define TELEGRAM_RIC_TRACK_MAX 20
static struct {
  uint32_t ric;
  unsigned long lastSentMs;
} ricCooldownTrack[TELEGRAM_RIC_TRACK_MAX];
static portMUX_TYPE ricCooldownMux = portMUX_INITIALIZER_UNLOCKED;

// ─── Helpers ─────────────────────────────────────────────────────────────────

static bool ricInForwardList(uint32_t ric)
{
  if (telegramRicList.length() == 0) return false;
  String target = String(ric);
  int idx = 0;
  while (idx < (int)telegramRicList.length()) {
    int comma = telegramRicList.indexOf(',', idx);
    if (comma < 0) comma = (int)telegramRicList.length();
    String token = telegramRicList.substring(idx, comma);
    token.trim();
    if (token == target) return true;
    idx = comma + 1;
  }
  return false;
}

static bool checkRicCooldown(uint32_t ric)
{
  unsigned long now = millis();
  unsigned long cooldownMs = (unsigned long)telegramRicCooldown * 1000UL;
  bool allowed = false;

  taskENTER_CRITICAL(&ricCooldownMux);
  int freeSlot = -1;
  for (int i = 0; i < TELEGRAM_RIC_TRACK_MAX; i++) {
    if (ricCooldownTrack[i].ric == ric) {
      if ((now - ricCooldownTrack[i].lastSentMs) >= cooldownMs) {
        ricCooldownTrack[i].lastSentMs = now;
        allowed = true;
      }
      taskEXIT_CRITICAL(&ricCooldownMux);
      return allowed;
    }
    if (ricCooldownTrack[i].ric == 0 && freeSlot < 0) freeSlot = i;
  }
  // First time seeing this RIC
  if (freeSlot >= 0) {
    ricCooldownTrack[freeSlot].ric = ric;
    ricCooldownTrack[freeSlot].lastSentMs = now;
    allowed = true;
  }
  taskEXIT_CRITICAL(&ricCooldownMux);
  return allowed;
}

// ─── Core HTTP POST ───────────────────────────────────────────────────────────

static bool doTelegramPost(const String &message, String &errOut)
{
  if (telegramBotToken.length() == 0) { errOut = "Bot token not set"; return false; }
  if (telegramChatId.length() == 0)   { errOut = "Chat ID not set";   return false; }
  if (WiFi.status() != WL_CONNECTED && !ethConnected) {
    errOut = "No network connection";
    return false;
  }

  WiFiClientSecure client;
  client.setInsecure();

  HTTPClient http;
  String url = "https://api.telegram.org/bot" + telegramBotToken + "/sendMessage";
  if (!http.begin(client, url)) {
    errOut = "HTTP begin failed";
    return false;
  }

  http.setTimeout(10000);
  http.addHeader("Content-Type", "application/json");

  JsonDocument body;
  body["chat_id"] = telegramChatId;
  body["text"]    = message;
  String bodyStr;
  serializeJson(body, bodyStr);

  int code = http.POST(bodyStr);
  String resp = http.getString();
  http.end();

  if (code != 200) {
    errOut = "HTTP " + String(code) + ": " + resp;
    return false;
  }

  JsonDocument respDoc;
  if (deserializeJson(respDoc, resp)) {
    errOut = "JSON parse error";
    return false;
  }

  if (!respDoc["ok"].as<bool>()) {
    errOut = respDoc["description"] | "Unknown Telegram error";
    return false;
  }

  return true;
}

// The reason in a few words, for the small screen (the log has all of it)
static const char *telegramShortError(const String &err)
{
  if (err.startsWith("HTTP 401") || err.startsWith("HTTP 404")) return "wrong bot token";
  if (err.startsWith("HTTP 400") || err.startsWith("HTTP 403")) return "wrong chat ID";
  if (err.startsWith("HTTP -"))      return "no connection to Telegram";
  if (err.startsWith("No network"))  return "no network";
  if (err.startsWith("Bot token"))   return "no bot token";
  if (err.startsWith("Chat ID"))     return "no chat ID";
  return "see the log";
}

// ─── Queue ───────────────────────────────────────────────────────────────────

static bool queueTelegram(const char *message, bool test)
{
  if (telegramQueue == NULL) return false;
  TelegramQueueItem *item = (TelegramQueueItem *)heap_caps_malloc(sizeof(TelegramQueueItem), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!item) item = (TelegramQueueItem *)malloc(sizeof(TelegramQueueItem));     // no PSRAM on this board
  if (!item) return false;
  strlcpy(item->message, message, sizeof(item->message));
  item->test = test;
  if (xQueueSend(telegramQueue, &item, 0) == pdTRUE) return true;
  free(item);
  return false;
}

// ─── Background task ─────────────────────────────────────────────────────────

// Its stack is in PSRAM, which can't be reached while the flash is written or read directly. So nothing in this task may
// use the flash: no settings (NVS), no LittleFS, no OTA, no ESP.getSketchSize(). Network, TLS and the log are fine
static void telegramTask(void *parameter)
{
  addLogMessage("[Telegram] Task started");
  TelegramQueueItem *item;

  while (true) {
    if (xQueueReceive(telegramQueue, &item, portMAX_DELAY) == pdTRUE) {
      String message = item->message;
      bool test = item->test;
      free(item);
      if (!telegramEnabled) {
        if (test) telegramTestState = TG_TEST_NONE;
        continue;
      }
      String err;
      bool ok = doTelegramPost(message, err);
      telegramLastFailed = !ok;
      if (test) {
        strlcpy(telegramTestError, ok ? "" : telegramShortError(err), sizeof(telegramTestError));
        telegramTestState = ok ? TG_TEST_OK : TG_TEST_FAILED;
      }
      if (ok) {
        addLogMessage("[Telegram] Message sent OK");
      } else {
        addLogMessage("[Telegram] Send failed: " + err);
      }
    }
  }
}

// ─── Public API ──────────────────────────────────────────────────────────────

void initTelegramTask()
{
  if (telegramTaskHandle != NULL) return;
  if (telegramQueue == NULL) {
    telegramQueue = xQueueCreate(TELEGRAM_QUEUE_SIZE, sizeof(TelegramQueueItem *));
  }
  if (telegramQueue == NULL) {
    addLogMessage("[Telegram] ERROR: Failed to create queue");
    return;
  }

  // Core 0 — leaves core 1 for MMDVM/POCSAG tasks
  BaseType_t result = pdFAIL;
  if (psramFound()) {
    result = xTaskCreatePinnedToCoreWithCaps(telegramTask, "Telegram Task", TELEGRAM_TASK_STACK, NULL,
                                             TELEGRAM_TASK_PRIORITY, &telegramTaskHandle, 0, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  }
  if (result != pdPASS) {
    result = xTaskCreatePinnedToCore(telegramTask, "Telegram Task", TELEGRAM_TASK_STACK, NULL,
                                     TELEGRAM_TASK_PRIORITY, &telegramTaskHandle, 0);
  }

  if (result != pdPASS) {
    addLogMessage("[Telegram] ERROR: Task creation failed");
  } else {
    addLogMessage("[Telegram] Task initialized");
  }
}

bool sendTelegramMessage(const String &message)
{
  return telegramEnabled && queueTelegram(message.c_str(), false);
}

bool sendTelegramTest()
{
  if (telegramQueue == NULL || !telegramEnabled || telegramTestState == TG_TEST_RUNS) return false;
  telegramTestState = TG_TEST_RUNS;
  if (queueTelegram("Test message from ESP32 MMDVM Hotspot", true)) return true;
  telegramTestState = TG_TEST_NONE;
  return false;
}

bool sendTelegramSync(const String &message, String &errorOut)
{
  return doTelegramPost(message, errorOut);
}

void checkTelegramRicForward(uint32_t ric, uint8_t functional, const char *message)
{
  if (!telegramEnabled || !telegramRicForwardEnabled) return;
  if (!ricInForwardList(ric)) return;
  if (!checkRicCooldown(ric)) {
    addLogMessage("[Telegram] RIC " + String(ric) + " in cooldown - skipped");
    return;
  }

  const char *encName = (functional == FUNCTIONAL_NUMERIC) ? "Numeric" : "Alphanumeric";
  String fwdMsg = String("[POCSAG Forward]\nRIC: ") + String(ric) +
                  "\nType: " + encName +
                  "\nMessage: " + String(message);

  sendTelegramMessage(fwdMsg);
  addLogMessage("[Telegram] Forwarding RIC " + String(ric) + " to Telegram");
}
