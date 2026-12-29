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
 * MMDVM POCSAG Protocol Module
 * Handles POCSAG paging protocol processing
 */

#ifndef MMDVM_POCSAG_H
#define MMDVM_POCSAG_H

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include "include/config.h"
#include "src/mmdvm/pocsag_queue.h"

// Task handle
extern TaskHandle_t pocsagTaskHandle;

// Pages that did not go out yet, i = 0 goes out first
int  pocsagWaitingCount();
bool pocsagWaitingGet(int i, PocsagQueueItem &out);
enum PocsagPageState : uint8_t { POCSAG_PAGE_WAITS, POCSAG_PAGE_SENDING, POCSAG_PAGE_GONE };   // gone = sent, or POCSAG was switched off
PocsagPageState pocsagPageState(uint32_t id);
enum : uint8_t { POCSAG_WAIT_NONE, POCSAG_WAIT_CALL, POCSAG_WAIT_RF };
extern volatile uint8_t pocsagWaitReason;   // what the first page waits for: a call, or the user's own radio

// Function to create and start POCSAG task
void initPocsagTask();

// POCSAG task function
void pocsagTask(void *parameter);

// Functional codes (also used by web API)
#define FUNCTIONAL_NUMERIC       0U
#define FUNCTIONAL_ALERT1        1U
#define FUNCTIONAL_ALERT2        2U
#define FUNCTIONAL_ALPHANUMERIC  3U

// Queue a page (non-blocking). own = sent by the user: goes before the pages from DAPNET and the mesh, and
// takes the place of one when the queue is full. Returns its id, 0 = refused
uint32_t queuePocsagMessage(uint32_t ric, const String& message, uint8_t functional = FUNCTIONAL_ALPHANUMERIC, bool own = true);

// Send a POCSAG message to the modem (blocking ~3s, used internally by task)
void sendPocsagMessageToModem(uint32_t ric, const String& message, uint8_t functional = FUNCTIONAL_ALPHANUMERIC);

// Set modem to POCSAG mode and frequency
void setModemPocsagMode();

// True while POCSAG is actively using the modem (blocks DMR TX)
extern volatile bool pocsagTxInProgress;

#endif // MMDVM_POCSAG_H
