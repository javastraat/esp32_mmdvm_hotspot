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
 * Telegram Bot Integration
 * Async message sending via FreeRTOS queue + WiFiClientSecure
 */

#ifndef SERVICE_TELEGRAM_H
#define SERVICE_TELEGRAM_H

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

// Task and queue handles
extern QueueHandle_t telegramQueue;
extern TaskHandle_t telegramTaskHandle;

// Runtime settings (loaded from NVS in main .ino)
extern bool telegramEnabled;
extern String telegramBotToken;
extern String telegramChatId;
extern bool telegramRicForwardEnabled;
extern bool telegram112Forward;   // UniversalMesh 112 messages to Telegram
extern String telegramRicList;
extern uint16_t telegramRicCooldown;

// Initialize the background Telegram send task
void initTelegramTask();

// Queue a message for async delivery (non-blocking, safe from any RTOS task)
// Not in the quiet hours (system_quiet.h), unless urgent (112). false = not sent
bool sendTelegramMessage(const String &message, bool urgent = false);

// Test message from the TFT menu, sent by the task: the menu goes on. telegramTestError: why it failed, a few words
enum TelegramTestState : uint8_t { TG_TEST_NONE, TG_TEST_RUNS, TG_TEST_OK, TG_TEST_FAILED };
extern volatile uint8_t telegramTestState;
extern char telegramTestError[40];
extern volatile bool telegramLastFailed;   // the last message did not arrive
bool sendTelegramTest();

// Synchronous send - blocks caller until done; use only from web handlers (test button)
bool sendTelegramSync(const String &message, String &errorOut);

// Called from queuePocsagMessage to check RIC and forward if configured
void checkTelegramRicForward(uint32_t ric, uint8_t functional, const char *message);

#endif // SERVICE_TELEGRAM_H
