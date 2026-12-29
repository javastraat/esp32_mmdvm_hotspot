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
 * MMDVM POCSAG Protocol Module Implementation
 * POCSAG encoding per ITU-R M.584-2; modem commands per the MMDVM serial protocol
 */

#include "include/config.h"
#include "src/system/system_logger.h"
#include "src/system/system_modem.h"
#include "src/system/system_oled.h"
#include "src/mmdvm/mmdvm_pocsag.h"
#include "src/mmdvm/pocsag_yd1053.h"   // Chinese pager encoding, by fernandofatech (CE PR #61)
#include "src/mmdvm/mmdvm_dmr.h"
#include "src/mmdvm/pocsag_codec.h"
#include "src/mmdvm/mmdvm_mode.h"      // active mode, core TX state (POCSAG waits for every mode)
#include "src/mmdvm/mmdvm_ysf.h"
#include "src/mmdvm/mmdvm_dstar.h"
#include "src/mmdvm/mmdvm_m17.h"
#include "src/mmdvm/mmdvm_p25.h"
#include "src/mmdvm/mmdvm_nxdn.h"
#include "src/system/system_activity.h"   // dmrCallOnAir(): a call (any mode) on the air
#include "src/system/time_mark.h"
#include <WiFi.h>
#include "src/system/system_eth.h"
#include <vector>
#include <cstdio>
#include "src/services/service_mqtt.h"
#include "src/services/service_telegram.h"
#include "src/services/system_espnow.h"

String jsonEscape(const String &s);          // sdcard_handlers.cpp

extern bool espnowSenderEnabled;
extern bool espnowPocsagEnabled;

// External references to runtime settings (defined in main .ino)
extern String mqttPocsagTaskTopic;

// Whitelist/Blacklist
extern String pocsagBlacklist;
extern bool pocsagChinesePager;   // YD/T 1053 text for Chinese pagers (POCSAG page)
extern String pocsagWhitelist;

// External settings for restoring modem after POCSAG
extern uint32_t dmrRxFreq;
extern uint32_t dmrTxFreq;
extern uint8_t dmrRfPower;
extern uint8_t dmrColorCode;
extern bool modeDstarEnabled, modeDmrEnabled, modeYsfEnabled;
extern bool modeP25Enabled, modeNxdnEnabled, modePocsagEnabled, modeM17Enabled;

// Functional codes (defined in mmdvm_pocsag.h, mirrored here for internal use)
#ifndef FUNCTIONAL_NUMERIC
#define FUNCTIONAL_NUMERIC       0U
#define FUNCTIONAL_ALERT1        1U
#define FUNCTIONAL_ALERT2        2U
#define FUNCTIONAL_ALPHANUMERIC  3U
#endif

// --- Helper: write a uint32_t to a byte buffer (big-endian) ---
static void wordToBytes(uint32_t word, uint8_t *buf)
{
  buf[0] = (word >> 24) & 0xFF;
  buf[1] = (word >> 16) & 0xFF;
  buf[2] = (word >>  8) & 0xFF;
  buf[3] = (word >>  0) & 0xFF;
}

// --- Set modem to POCSAG mode and configure frequency ---
void setModemPocsagMode()
{
  addLogMessage("[POCSAG] Setting modem to IDLE then setting POCSAG frequency");

  // Step 1: Force modem to IDLE so CMD_POCSAG_DATA will trigger
  // the modem's internal setMode(STATE_POCSAG) which configures the ADF7021
  // for POCSAG at the frequency we set below.
  while (MMDVM_SERIAL.available()) MMDVM_SERIAL.read(); // flush stale RX data
  uint8_t idleData[1] = { MODE_IDLE };
  sendMMDVMCommand(CMD_SET_MODE, idleData, 1);
  if (!waitForModemAck(1000)) {
    addLogMessage("[POCSAG] WARNING: No ACK for SET_MODE(IDLE)");
  }
  vTaskDelay(50 / portTICK_PERIOD_MS);

  // Step 2: Set POCSAG frequency BEFORE sending data so the ADF7021 is
  // tuned to the right channel when setMode(POCSAG) runs internally.
  // Send frequency with POCSAG frequency included
  extern uint32_t pocsagFrequency;
  uint32_t pocsagFreq = pocsagFrequency;
  addLogMessage(String("[POCSAG] Setting POCSAG frequency to ") + String(pocsagFreq) + " Hz");

  // Build frequency data: matches sendFrequency() format but with POCSAG freq
  // Byte 0: flags (0x00)
  // Bytes 1-4: RX freq (little-endian) - use POCSAG freq for both
  // Bytes 5-8: TX freq (little-endian) - use POCSAG freq
  // Byte 9: RF power level
  // Bytes 10-13: POCSAG freq (little-endian)
  // Frequency correction (same as sendFrequency()): RX offset for bytes 1-4, TX offset for 5-8 / 10-13
  extern int32_t mmdvmRxOffset;
  extern int32_t mmdvmTxOffset;
  uint32_t pocsagRx = (uint32_t)((int64_t)pocsagFreq + mmdvmRxOffset);
  uint32_t pocsagTx = (uint32_t)((int64_t)pocsagFreq + mmdvmTxOffset);
  uint8_t freqData[14];
  memset(freqData, 0, sizeof(freqData));
  freqData[0]  = 0x00;
  freqData[1]  = (pocsagRx >>  0) & 0xFF;
  freqData[2]  = (pocsagRx >>  8) & 0xFF;
  freqData[3]  = (pocsagRx >> 16) & 0xFF;
  freqData[4]  = (pocsagRx >> 24) & 0xFF;
  freqData[5]  = (pocsagTx >>  0) & 0xFF;
  freqData[6]  = (pocsagTx >>  8) & 0xFF;
  freqData[7]  = (pocsagTx >> 16) & 0xFF;
  freqData[8]  = (pocsagTx >> 24) & 0xFF;
  freqData[9]  = dmrRfPower; // RF power level (from configured value)
  freqData[10] = (pocsagTx >>  0) & 0xFF;
  freqData[11] = (pocsagTx >>  8) & 0xFF;
  freqData[12] = (pocsagTx >> 16) & 0xFF;
  freqData[13] = (pocsagTx >> 24) & 0xFF;

  while (MMDVM_SERIAL.available()) MMDVM_SERIAL.read(); // flush before SET_FREQ
  sendMMDVMCommand(CMD_SET_FREQ, freqData, 14);

  if (!waitForModemAck(1000)) {
    addLogMessage("[POCSAG] WARNING: No ACK for SET_FREQ(POCSAG)");
  } else {
    addLogMessage("[POCSAG] POCSAG frequency accepted by modem");
  }
  vTaskDelay(50 / portTICK_PERIOD_MS);

  // Step 3: Force m_pocsagEnable = true in the modem firmware.
  // CMD_POCSAG_DATA only writes to the TX buffer if m_pocsagEnable is set.
  // m_pocsagEnable is controlled by bit 5 of CMD_SET_CONFIG byte 1.
  // If modePocsagEnabled is false in NVS, setupMMDVM() sent bit5=0 and the modem
  // will silently drop CMD_POCSAG_DATA without NAK-ing.  Force it on here.
  uint8_t cfg[23];
  memset(cfg, 0, sizeof(cfg));
  cfg[0] = 0x80;  // simplex
  uint8_t modeEnables = 0x20;  // always enable POCSAG (bit 5)
  if (modeDstarEnabled) modeEnables |= 0x01;
  if (modeDmrEnabled)   modeEnables |= 0x02;
  if (modeYsfEnabled)   modeEnables |= 0x04;
  if (modeP25Enabled)   modeEnables |= 0x08;
  if (modeNxdnEnabled)  modeEnables |= 0x10;
  if (modeM17Enabled)   modeEnables |= 0x40;
  cfg[1]  = modeEnables;
  cfg[2]  = MMDVM_TX_DELAY;
  cfg[3]  = MODE_IDLE;       // modemState = IDLE (won't call io.ifConf, won't reset ADF7021)
  cfg[4]  = 0xFF;  cfg[5]  = 0xFF;
  cfg[6]  = dmrColorCode;
  cfg[9]  = modemTxLevelByte();  cfg[10] = modemTxLevelByte(); cfg[11] = modemTxLevelByte();
  cfg[12] = modemTxLevelByte();  cfg[15] = modemTxLevelByte();
  cfg[17] = 128;   // POCSAG TX level (max)
  cfg[21] = modemTxLevelByte();
  while (MMDVM_SERIAL.available()) MMDVM_SERIAL.read(); // flush before SET_CONFIG
  sendMMDVMCommand(CMD_SET_CONFIG, cfg, 23);
  if (!waitForModemAck(1000)) {
    addLogMessage("[POCSAG] WARNING: No ACK for SET_CONFIG (POCSAG enable)");
  } else {
    addLogMessage("[POCSAG] POCSAG enabled in modem config");
  }
  vTaskDelay(50 / portTICK_PERIOD_MS);
}

// --- Build and send a single POCSAG frame (no modem setup/teardown) ---
static void sendPocsagFrame(uint32_t ric, const String &message, uint8_t functional)
{
  const char *encName = (functional == FUNCTIONAL_NUMERIC) ? "NUMERIC" : "ALPHANUMERIC";
  addLogMessage(String("[POCSAG] TX: RIC=") + String(ric) + " ENC=" + encName + " MSG='" + message + "'");
  String escapedMsg = jsonEscape(message);   // also line breaks and other control characters
  String pocsagJson = String("{\"ric\":") + ric + ",\"functional\":" + functional + ",\"message\":\"" + escapedMsg + "\"}";
  publishMqtt(mqttPocsagTaskTopic.c_str(), pocsagJson);


  // Pack message into data words using the correct encoding
  std::vector<uint32_t> msgWords;
  if (functional == FUNCTIONAL_NUMERIC) {
    msgWords = packNumeric(message.c_str());
  } else if (pocsagChinesePager && message.length() > 0) {
    // Chinese pagers (YD/T 1053): applied here, at the air interface, so every source
    // (DAPNET, ESP-NOW relay, test page, API) gets it once while the queue, MQTT, Telegram
    // and the web history keep the readable UTF-8 text.
    // By Fernando Francisco Azevedo (fernandofatech), esp32-mmdvm-hotspot-ce PR #61.
    char enc[POCSAG_MSG_MAX_LEN + 1];
    size_t n = pocsagYd1053Encode(message.c_str(), enc, sizeof(enc));
    addLogMessage(String("[POCSAG] Chinese pager encoding: ") + String(message.length()) + " -> " + String(n) + " bytes");
    msgWords = packASCII(enc);
  } else {
    msgWords = packASCII(message.c_str());
  }

  // One batch per CMD_POCSAG_DATA; the modem sends them back to back
  std::vector<uint32_t> words = pocsagBuildBatches(ric, functional, msgWords);
  const size_t batches = words.size() / POCSAG_FRAME_WORDS;

  // Reset modem to IDLE before every CMD_POCSAG_DATA.
  // The firmware's IO.process() calls io.ifConf(prev_state) after each POCSAG
  // TX completes, which reconfigures the ADF7021 away from POCSAG mode.
  // CMD_POCSAG_DATA only calls setMode(STATE_POCSAG) — and therefore
  // io.ifConf(STATE_POCSAG) — when the modem is in STATE_IDLE.
  // Without this, frames 2+ transmit with wrong ADF7021 configuration.
  while (MMDVM_SERIAL.available()) MMDVM_SERIAL.read();
  uint8_t idleCmd[1] = { MODE_IDLE };
  sendMMDVMCommand(CMD_SET_MODE, idleCmd, 1);
  waitForModemAck(1000);
  vTaskDelay(50 / portTICK_PERIOD_MS);

  // Update OLED display with this message's RIC and text
  setPocsagTxInfo(String(ric), message);

  // Send via MMDVM serial protocol. A batch is 453 ms on the air (544 bits at 1200 baud), and the next one
  // is in the modem's buffer well before that.
  for (size_t b = 0; b < batches; b++) {
    uint8_t frameBytes[POCSAG_FRAME_BYTES];
    for (unsigned int i = 0U; i < POCSAG_FRAME_WORDS; i++)
      wordToBytes(words[b * POCSAG_FRAME_WORDS + i], &frameBytes[i * 4]);
    if (POCSAG_INVERT_POLARITY)
      for (unsigned int i = 0U; i < POCSAG_FRAME_BYTES; i++) frameBytes[i] ^= 0xFF;
    sendMMDVMCommand(CMD_POCSAG_DATA, frameBytes, POCSAG_FRAME_BYTES);
    waitForModemAck(b + 1 < batches ? 50 : 200);   // no ACK on success, only NAK on failure
  }

  // Wait for RF transmission to complete (~1.1s + guard, more for a long page)
  vTaskDelay((2500 + (batches - 1) * 460) / portTICK_PERIOD_MS);
}

// --- Restore modem to normal mode after POCSAG ---
static void restoreModemAfterPocsag()
{
  while (MMDVM_SERIAL.available()) MMDVM_SERIAL.read(); // flush before SET_FREQ
  sendFrequency(dmrRxFreq, dmrTxFreq, dmrRfPower);
  waitForModemAck(1000);
  vTaskDelay(50 / portTICK_PERIOD_MS);

  // The active mode's own settings (levels, hang time, YSF low deviation), as a mode switch sends them
  uint8_t config[23];
  mmdvmFillModemConfig(mmdvmActiveMode, MODE_IDLE, config);
  while (MMDVM_SERIAL.available()) MMDVM_SERIAL.read(); // flush before SET_CONFIG
  sendMMDVMCommand(CMD_SET_CONFIG, config, 23);
  waitForModemAck(1000);
  vTaskDelay(50 / portTICK_PERIOD_MS);
  addLogMessage("[POCSAG] Modem restored to idle");
}

// --- Public: send a single POCSAG message (full setup + teardown) ---
void sendPocsagMessageToModem(uint32_t ric, const String &message, uint8_t functional)
{
  pocsagTxInProgress = true;
  setModemPocsagMode();
  sendPocsagFrame(ric, message, functional);
  restoreModemAfterPocsag();
  pocsagTxInProgress = false;
}

TaskHandle_t pocsagTaskHandle = NULL;
QueueHandle_t pocsagQueue = NULL;
volatile bool pocsagTxInProgress = false;

// Shadow display array — mirrors the live queue for web UI inspection
PocsagQueueItem pocsagQueueDisplay[POCSAG_QUEUE_SIZE];
volatile uint8_t pocsagQueueDisplayCount = 0;
static portMUX_TYPE pocsagDisplayMux = portMUX_INITIALIZER_UNLOCKED;

// The page the task took from the queue, until it goes out (it may wait long for a quiet radio)
static PocsagQueueItem pocsagHeld;
static bool pocsagHolds = false;
volatile uint8_t pocsagWaitReason = POCSAG_WAIT_NONE;

static void pocsagRelease() {
  taskENTER_CRITICAL(&pocsagDisplayMux);
  pocsagHolds = false;
  taskEXIT_CRITICAL(&pocsagDisplayMux);
  pocsagWaitReason = POCSAG_WAIT_NONE;
}

int pocsagWaitingCount() {
  taskENTER_CRITICAL(&pocsagDisplayMux);
  int n = pocsagQueueDisplayCount + (pocsagHolds ? 1 : 0);
  taskEXIT_CRITICAL(&pocsagDisplayMux);
  return n;
}

bool pocsagWaitingGet(int i, PocsagQueueItem &out) {
  taskENTER_CRITICAL(&pocsagDisplayMux);
  int n = pocsagQueueDisplayCount;
  bool ok = i >= 0 && (i < n || (i == n && pocsagHolds));
  if (ok) out = i < n ? pocsagQueueDisplay[n - 1 - i] : pocsagHeld;
  taskEXIT_CRITICAL(&pocsagDisplayMux);
  return ok;
}

// Check whether a RIC appears in a comma-separated list string
static bool ricInList(uint32_t ric, const String& list) {
  if (list.length() == 0) return false;
  String target = String(ric);
  int idx = 0;
  while (idx < (int)list.length()) {
    int comma = list.indexOf(',', idx);
    if (comma < 0) comma = (int)list.length();
    String token = list.substring(idx, comma);
    token.trim();
    if (token == target) return true;
    idx = comma + 1;
  }
  return false;
}

// Queue a POCSAG message for transmission (non-blocking)
bool queuePocsagMessage(uint32_t ric, const String& message, uint8_t functional)
{
  if (pocsagQueue == NULL) {
    addLogMessage("[POCSAG] Queue not initialized");
    return false;
  }
  if (!modePocsagEnabled) {                        // switched off on the web page (the task keeps running)
    addLogMessage("[POCSAG] POCSAG is off - RIC " + String(ric) + " dropped");
    return false;
  }

  if (ric < 1 || ric > POCSAG_RIC_MAX) {           // e.g. a 7-digit DMR ID: no pager can have this number
    addLogMessage("[POCSAG] RIC " + String(ric) + " is not possible (1 to 2097151) - dropped");
    return false;
  }

  // Whitelist / blacklist gate — checked before anything hits the queue
  // extern String pocsagBlacklist;
  // extern String pocsagWhitelist;
  if (ricInList(ric, pocsagBlacklist)) {
    addLogMessage("[POCSAG] RIC " + String(ric) + " blocked by blacklist - dropped");
    String pocsagJson = String("{\"event\":\"blacklist_drop\",\"ric\":") + ric + ",\"functional\":" + functional + ",\"message\":\"" + jsonEscape(message) + "\"}";
    publishMqtt(mqttPocsagTaskTopic.c_str(), pocsagJson);
    return false;
  }
  if (pocsagWhitelist.length() > 0 && !ricInList(ric, pocsagWhitelist)) {
    addLogMessage("[POCSAG] RIC " + String(ric) + " not in whitelist - dropped");
    String pocsagJson = String("{\"event\":\"whitelist_drop\",\"ric\":") + ric + ",\"functional\":" + functional + ",\"message\":\"" + jsonEscape(message) + "\"}";
    publishMqtt(mqttPocsagTaskTopic.c_str(), pocsagJson);
    return false;
  }

  // Forward to Telegram if this RIC is in the watch list
  checkTelegramRicForward(ric, functional, message.c_str());

  PocsagQueueItem item;
  item.ric = ric;
  item.functional = functional;
  strlcpy(item.message, message.c_str(), sizeof(item.message));

  // Enqueue to FreeRTOS queue first. Only update the shadow display array
  // after a successful enqueue — this prevents ghost entries appearing in
  // the web UI for messages that never actually made it into the queue.
  // The rare race where pocsagTask dequeues before the shadow add is handled
  // by a periodic resync in the task's idle path (see pocsagTask below).
  if (xQueueSend(pocsagQueue, &item, 0) != pdTRUE) {
    addLogMessage("[POCSAG] Queue full - message dropped");
    return false;
  }

  taskENTER_CRITICAL(&pocsagDisplayMux);
  if (pocsagQueueDisplayCount < POCSAG_QUEUE_SIZE) {
    uint8_t n = pocsagQueueDisplayCount;           // volatile: one read, one write (++ on volatile is deprecated)
    pocsagQueueDisplay[n] = item;
    pocsagQueueDisplayCount = n + 1;
  }
  taskEXIT_CRITICAL(&pocsagDisplayMux);

  UBaseType_t waiting = uxQueueMessagesWaiting(pocsagQueue);
  addLogMessage(String("[POCSAG] Message queued (") + String(waiting) + "/" + String(POCSAG_QUEUE_SIZE) + " in queue)");

#if ESPNOW_SENDER
  if (espnowSenderEnabled && espnowPocsagEnabled)
    espnowSendPocsagPacket(ric, functional, message);
#endif

  return true;
}

void initPocsagQueue()
{
  if (pocsagQueue != NULL) return; // already created
  pocsagQueue = xQueueCreate(POCSAG_QUEUE_SIZE, sizeof(PocsagQueueItem));
  if (pocsagQueue == NULL) {
    addLogMessage("[POCSAG] ERROR: Failed to create message queue");
  } else {
    addLogMessage("[POCSAG] Message queue created (capacity: " + String(POCSAG_QUEUE_SIZE) + ")");
  }
}

void initPocsagTask()
{
  if (pocsagTaskHandle != NULL) return; // already running (POCSAG switched on again on the web page)
  initPocsagQueue(); // ensure queue exists even if called independently

  BaseType_t result = xTaskCreatePinnedToCore(
      pocsagTask,
      "POCSAG Task",
      MMDVM_POCSAG_STACK,
      NULL,
      MMDVM_POCSAG_PRIORITY,
      &pocsagTaskHandle,
      1 // Run on core 1
  );
  if (result != pdPASS)
    log_e("[POCSAG] Task creation FAILED! Free heap: %u", ESP.getFreeHeap());
}

// ---------------------------------------------------------------------------
// Wait for every mode, like MMDVMHost: a page only goes out when the hotspot is idle.
// MMDVMHost is idle again 3 s after a network call (net mode hang) and 10 s after the
// user's radio stopped transmitting (RF mode hang); POCSAG uses the same times.
// ---------------------------------------------------------------------------
static const uint32_t POCSAG_NET_HANG_MS = 3000;
static const uint32_t POCSAG_RF_HANG_MS  = 10000;
static unsigned long lastNetBusyMs = 0;            // 0 = never busy since boot
static unsigned long lastRfBusyMs  = 0;

// The hotspot transmits a call (DMR or a mode of the multi-mode core), or a mode switch runs.
// The core's TX state is only up to date while one of its modes is active (as in system_dirgate).
static bool pocsagNetBusy() {
  bool coreTx = mmdvmModeOps(mmdvmActiveMode) != nullptr && mmdvmModemTransmitting();
  return dmrTxActive || dmrCallOnAir() || coreTx || mmdvmModeSwitching();
}

// The user's radio transmits into the hotspot (only the active mode can be true)
static bool pocsagRfBusy() {
  return dmrRfRxActive || ysfRfActive() || dstarRfActive() || m17RfActive() || p25RfActive() || nxdnRfActive();
}

// Note when the radio was last busy; called every 100 ms, also while the queue is empty
static void pocsagTrackRadio() {
  unsigned long now = millis();
  if (pocsagNetBusy()) lastNetBusyMs = timeMark(now);
  if (pocsagRfBusy())  lastRfBusyMs  = timeMark(now);
}

static bool pocsagRadioQuiet() {
  pocsagTrackRadio();
  unsigned long now = millis();
  return !timeMarkWithin(lastNetBusyMs, now, POCSAG_NET_HANG_MS) &&
         !timeMarkWithin(lastRfBusyMs, now, POCSAG_RF_HANG_MS);
}

/*
 * TASK: POCSAG Protocol Handler
 * Priority: Medium - Paging protocol, less time-critical than voice
 */
void pocsagTask(void *parameter)
{
  addLogMessage("[POCSAG Task] Started - waiting for network connection...");

  // Wait for any network connection (WiFi STA, Ethernet, or SoftAP)
  while (WiFi.status() != WL_CONNECTED && !ethConnected &&
         WiFi.softAPIP() == IPAddress(0, 0, 0, 0))
  {
    vTaskDelay(1000 / portTICK_PERIOD_MS);
  }

  addLogMessage("[POCSAG Task] Network ready - initializing POCSAG protocol");

  // Wait 5 seconds before blinking to separate from LED task
  vTaskDelay(5000 / portTICK_PERIOD_MS);

  // Blink LED 3 times to show task is running
  pinMode(LED_PIN, OUTPUT);
  for (int i = 0; i < 3; i++)
  {
    digitalWrite(LED_PIN, HIGH);
    vTaskDelay(100 / portTICK_PERIOD_MS);
    digitalWrite(LED_PIN, LOW);
    vTaskDelay(100 / portTICK_PERIOD_MS);
  }

  addLogMessage("[POCSAG Task] Initialized - Ready for POCSAG traffic");

  // Main loop - process queued messages
  PocsagQueueItem item;
  bool modemInPocsagMode = false;

  while (true)
  {
    // Block up to 100ms waiting for a message
    if (xQueueReceive(pocsagQueue, &item, 100 / portTICK_PERIOD_MS) == pdTRUE) {
      // Remove first entry from shadow display array (shift left)
      taskENTER_CRITICAL(&pocsagDisplayMux);
      if (pocsagQueueDisplayCount > 0) {
        for (uint8_t i = 0; i < pocsagQueueDisplayCount - 1; i++)
          pocsagQueueDisplay[i] = pocsagQueueDisplay[i + 1];
        pocsagQueueDisplayCount = pocsagQueueDisplayCount - 1;
      }
      pocsagHeld = item;
      pocsagHolds = true;
      taskEXIT_CRITICAL(&pocsagDisplayMux);
    } else {
      // Idle timeout — resync shadow count against actual queue depth.
      // Catches the rare case where an item was dequeued before its shadow
      // entry was written, leaving displayCount stuck one too high.
      UBaseType_t actualDepth = uxQueueMessagesWaiting(pocsagQueue);
      if (pocsagQueueDisplayCount != (uint8_t)actualDepth) {
        taskENTER_CRITICAL(&pocsagDisplayMux);
        if (pocsagQueueDisplayCount > (uint8_t)actualDepth)
          pocsagQueueDisplayCount = (uint8_t)actualDepth;
        taskEXIT_CRITICAL(&pocsagDisplayMux);
      }
      pocsagTrackRadio();
      continue; // nothing to transmit this iteration
    }
    if (!modePocsagEnabled) {                      // switched off while this one was waiting
      addLogMessage("[POCSAG Task] POCSAG is off - RIC " + String(item.ric) + " dropped");
      pocsagRelease();
      if (modemInPocsagMode) {
        restoreModemAfterPocsag();
        modemInPocsagMode = false;
        pocsagTxInProgress = false;
      }
      continue;
    }
    // Wait until the hotspot is idle in every mode: nothing transmitting, the user's radio
    // not transmitting, then 3 s quiet after network traffic / 10 s after RF (MMDVMHost mode hang)
      if (!pocsagRadioQuiet()) {
        bool rf = lastRfBusyMs && millis() - lastRfBusyMs < POCSAG_RF_HANG_MS;
        addLogMessage(String("[POCSAG Task] Waiting: ") + (rf ? "radio transmitting into the hotspot" : "call on the air") + "...");
        // Restore modem first if a call came in between two pages of a batch
        if (modemInPocsagMode) {
          restoreModemAfterPocsag();
          modemInPocsagMode = false;
          pocsagTxInProgress = false;
        }
        while (modePocsagEnabled && !pocsagRadioQuiet()) {
          pocsagWaitReason = lastRfBusyMs && millis() - lastRfBusyMs < POCSAG_RF_HANG_MS ? POCSAG_WAIT_RF : POCSAG_WAIT_CALL;
          vTaskDelay(100 / portTICK_PERIOD_MS);
        }
        if (!modePocsagEnabled) {                  // switched off during the wait
          addLogMessage("[POCSAG Task] POCSAG is off - RIC " + String(item.ric) + " dropped");
          pocsagRelease();
          continue;
        }
        pocsagWaitReason = POCSAG_WAIT_NONE;
        addLogMessage("[POCSAG Task] Radio quiet (3 s after network / 10 s after RF) - proceeding");
      }

      UBaseType_t remaining = uxQueueMessagesWaiting(pocsagQueue);
      addLogMessage(String("[POCSAG Task] Processing message (") + String(remaining) + " remaining in queue)");

      // Set up POCSAG mode once for a batch of messages.
      // Set pocsagTxInProgress BEFORE setup so the DMR task stops reading
      // MMDVM_SERIAL — otherwise it consumes the ACK bytes we're waiting for.
      if (!modemInPocsagMode) {
        // If modemTask is using the modem for CW ID (or similar), wait for it
        // to finish before we start sending POCSAG commands. Without this guard
        // a POCSAG message arriving during CW ID would immediately cut the CW off.
        if (pocsagTxInProgress) {
          addLogMessage("[POCSAG Task] Waiting for modem to become free (CW ID in progress)...");
          while (pocsagTxInProgress) {
            vTaskDelay(100 / portTICK_PERIOD_MS);
          }
        }
        pocsagTxInProgress = true;
        modemInPocsagMode = true;
        setModemPocsagMode();
      }

      pocsagRelease();                             // from here it is in the list of sent pages
      sendPocsagFrame(item.ric, String(item.message), item.functional);

      // Restore only when the queue is now empty so we don't pay the
      // re-setup cost for every consecutive message.
      if (uxQueueMessagesWaiting(pocsagQueue) == 0) {
        restoreModemAfterPocsag();
        modemInPocsagMode = false;
        pocsagTxInProgress = false;
      }

    // TODO: Handle DAPNET network messages
  }
}
