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
 * system_modem.cpp - MMDVM Modem Management Implementation
 */

#include "src/system/system_modem.h"
#include "src/system/system_firmware.h"
#include "src/system/system_logger.h"
#include "src/services/service_mqtt.h"
#include "include/config.h"
#include "src/mmdvm/mmdvm_pocsag.h"
#include "src/mmdvm/mmdvm_dmr.h"
#include <Preferences.h>

extern int mmdvmTxLevel;
// TX level byte for CMD_SET_CONFIG (MMDVM_HS: deviation = nominal * level / 128)
uint8_t modemTxLevelByte() { return (uint8_t)constrain(mmdvmTxLevel, 0, 255); }

// Global modem state
bool mmdvmReady = false;
bool mmdvmWakeupActive = false;
bool modemPresent = false;          // see system_modem.h
// Modem inits again from the modem task (no answer, or no version); the first three are 10 s apart
static uint8_t modemInitRetries = 0;
bool modemSearching() { return !modemPresent && (!mmdvmReady || modemInitRetries < 3); }
TaskHandle_t modemTaskHandle = NULL;

// Set to true by the /api/test-cwid handler to trigger an immediate CW ID.
volatile bool cwidTestRequested = false;

// Extern - defined in system_firmware.cpp
extern String mqttModemTaskTopic;

// Extern - defined in esp32-rtos-mmdvm.ino
extern Preferences preferences;

// Wakeup serial - MUST stay active to keep modem awake
HardwareSerial MMDVMWakeup(1);

// External settings (from main .ino)
extern uint32_t dmrRxFreq;
extern uint32_t dmrTxFreq;
extern uint8_t dmrColorCode;
extern uint8_t dmrRfPower;
extern bool modeDmrEnabled;
extern bool modeDstarEnabled;
extern bool modeYsfEnabled;
extern bool modeP25Enabled;
extern bool modeNxdnEnabled;
extern bool modeM17Enabled;
extern bool modePocsagEnabled;
extern uint32_t pocsagFrequency;
extern String userCallsign;

void initModemTask()
{
  BaseType_t result = xTaskCreatePinnedToCore(
      modemTask,
      "MODEM Task",
      MODEM_TASK_STACK,
      NULL,
      MODEM_TASK_PRIORITY,
      &modemTaskHandle,
      1 // Core 1
  );
  if (result != pdPASS)
    log_e("[Modem] Task creation FAILED! Free heap: %u", ESP.getFreeHeap());
}

/*
 * Send MMDVM command with data
 */
extern bool mmdvmDebug;
// Modem pins from Modem Settings (NVS); defaults = board profile (src/boards/)
extern int mmdvmRxPin;
extern int mmdvmTxPin;
extern int mmdvmBootPin;
extern int mmdvmResetPin;
extern int mmdvmWakeupPin;

// Modem debug log (setting "Modem debug log", off by default): control commands only. Voice and
// POCSAG data frames are skipped, they come many times per second and would flood the log.
static const char *modemCommandName(uint8_t command) {
  switch (command) {
    case CMD_GET_VERSION: return "GET_VERSION";
    case CMD_SET_CONFIG:  return "SET_CONFIG";
    case CMD_SET_MODE:    return "SET_MODE";
    case CMD_SET_FREQ:    return "SET_FREQ";
    case CMD_CAL_DATA:    return "CAL_DATA";
    case CMD_SET_LIGHTS:  return "SET_LIGHTS";
    case CMD_SEND_CWID:   return "SEND_CWID";
    case CMD_DMR_START:   return "DMR_START";
    case CMD_DMR_ABORT:   return "DMR_ABORT";
    default:              return nullptr;
  }
}

static void logModemBytes(const char *prefix, const uint8_t *bytes, uint8_t length) {
  String line = String("[MODEM-DBG] ") + prefix + " (" + String(length) + "):";
  for (uint8_t i = 0; i < length && i < 24; i++) {
    char hex[4];
    snprintf(hex, sizeof(hex), " %02X", bytes[i]);
    line += hex;
  }
  if (length > 24) line += " ...";
  addLogMessage(line);
}

void sendMMDVMCommand(uint8_t command, uint8_t *data, uint8_t dataLength)
{
  if (mmdvmDebug) {
    const char *name = modemCommandName(command);
    if (name) logModemBytes((String("TX ") + name).c_str(), data, data ? dataLength : 0);
  }
  if (dataLength > 257) {
    log_e("[MODEM] sendMMDVMCommand: payload too large (%u bytes), dropping", dataLength);
    return;
  }
  uint8_t buffer[260];
  buffer[0] = MMDVM_FRAME_START;
  buffer[1] = dataLength + 3; // Length includes: length byte, command byte, data
  buffer[2] = command;

  if (data != NULL && dataLength > 0)
  {
    memcpy(buffer + 3, data, dataLength);
  }

  MMDVM_SERIAL.write(buffer, dataLength + 3);
}

/*
 * Send frequency configuration to modem
 * Format matches MMDVM_HS firmware expectation:
 *   Byte 0: Mode/flags (0x00)
 *   Bytes 1-4: RX frequency (little-endian)
 *   Bytes 5-8: TX frequency (little-endian)
 *   Byte 9: RF power level
 *   Bytes 10-13: POCSAG frequency (little-endian, 0 if unused)
 */
extern int32_t mmdvmRxOffset;
extern int32_t mmdvmTxOffset;

void sendFrequency(uint32_t rxFreq, uint32_t txFreq, uint8_t rfPower)
{
  // Frequency correction (Modem Settings → RF Settings): only what is sent to the modem changes,
  // the configured frequencies stay as they are
  if (mmdvmRxOffset != 0 || mmdvmTxOffset != 0) {
    rxFreq = (uint32_t)((int64_t)rxFreq + mmdvmRxOffset);
    txFreq = (uint32_t)((int64_t)txFreq + mmdvmTxOffset);
    addLogMessage("[MODEM] Frequency correction: RX " + String(mmdvmRxOffset) + " Hz, TX " + String(mmdvmTxOffset) + " Hz");
  }
  uint8_t freqData[14];
  memset(freqData, 0, sizeof(freqData));

  // Byte 0: Mode/flags
  freqData[0] = 0x00;

  // RX Frequency (4 bytes, little-endian)
  freqData[1] = (rxFreq >> 0) & 0xFF;
  freqData[2] = (rxFreq >> 8) & 0xFF;
  freqData[3] = (rxFreq >> 16) & 0xFF;
  freqData[4] = (rxFreq >> 24) & 0xFF;

  // TX Frequency (4 bytes, little-endian)
  freqData[5] = (txFreq >> 0) & 0xFF;
  freqData[6] = (txFreq >> 8) & 0xFF;
  freqData[7] = (txFreq >> 16) & 0xFF;
  freqData[8] = (txFreq >> 24) & 0xFF;

  // RF Power level
  freqData[9] = rfPower;

  // Bytes 10-13: POCSAG TX frequency.
  // MUST be a valid frequency - the modem firmware rejects the entire CMD_SET_FREQ
  // (including the RX/TX frequencies) if this field fails the range check.
  extern uint32_t pocsagFrequency;
  uint32_t pocsagFreq = pocsagFrequency;
  freqData[10] = (pocsagFreq >>  0) & 0xFF;
  freqData[11] = (pocsagFreq >>  8) & 0xFF;
  freqData[12] = (pocsagFreq >> 16) & 0xFF;
  freqData[13] = (pocsagFreq >> 24) & 0xFF;

  sendMMDVMCommand(CMD_SET_FREQ, freqData, 14);
}

/*
 * Wait for ACK response from modem.
 *
 * Properly parses the MMDVM framing protocol so that unsolicited frames
 * (e.g. status updates) arriving before the ACK are skipped rather than
 * preventing the ACK from ever being detected.
 *
 * Frame layout: [0xE0 | len | cmd | data...]
 *   - len = total frame bytes (includes 0xE0, len, cmd, data)
 *   - ACK frame: [0xE0, 0x03, 0x70]
 *   - NAK frame: [0xE0, 0x04, 0x7F, reason]
 *
 * Bug in old code: rxBuffer[2] was set once by the first frame received and
 * never re-evaluated for subsequent frames, so an intervening status frame
 * would permanently shadow the real ACK.
 */
bool waitForModemAck(unsigned long timeout, bool *nak)
{
  if (nak) *nak = false;
  unsigned long startTime = millis();
  uint8_t rxBuffer[32];
  uint8_t rxPtr = 0;

  while (millis() - startTime < timeout)
  {
    if (MMDVM_SERIAL.available())
    {
      uint8_t byte = MMDVM_SERIAL.read();

      // Wait for frame-start byte before collecting
      if (rxPtr == 0 && byte != MMDVM_FRAME_START)
        continue;

      if (rxPtr < sizeof(rxBuffer))
        rxBuffer[rxPtr++] = byte;

      // Need at least 3 bytes to know the command
      if (rxPtr < 3)
        continue;

      // Once we have the length byte we know when the frame is complete
      uint8_t frameLen = rxBuffer[1];
      if (frameLen < 3 || frameLen > sizeof(rxBuffer))
      {
        // Malformed frame — reset and re-sync
        rxPtr = 0;
        continue;
      }

      if (rxPtr >= frameLen)
      {
        // Complete frame received — inspect command byte
        uint8_t cmd = rxBuffer[2];
        if (cmd == CMD_ACK)
          return true;

        if (cmd == CMD_NAK)
        {
          addLogMessage("[MODEM Task] NAK received");
          if (mmdvmDebug) logModemBytes("RX NAK frame", rxBuffer, frameLen);
          publishMqtt(mqttModemTaskTopic.c_str(), "{\"event\":\"nak_received\"}");
          if (nak) *nak = true;
          return false;
        }

        // Any other frame (status, heartbeat, etc.) — skip it and look
        // for the next frame start.
        rxPtr = 0;
      }
    }
    else
    {
      vTaskDelay(10 / portTICK_PERIOD_MS);
    }
  }

  return false;
}

// Service LED of the modem, see system_modem.h
uint8_t modemLed = MLED_FIRMWARE;
volatile bool modemLedAck = false;
static volatile bool modemLedRequested = false, modemLedRunning = false;
bool modemLedPending() { return modemLedRequested || modemLedRunning; }

void modemSetLed(uint8_t led) {
  if (led >= MLED_COUNT) return;
  if (led != modemLed) {
    extern void saveSettings();
    modemLed = led;
    saveSettings();
  }
  modemLedAck = false;
  modemLedRequested = true;
}

// Our modem firmware "LED always off" is built with the LED the other way round: on would be off there
static bool modemLedReversed() { return modemFirmwareVersion.indexOf(" LED off ") > 0; }

String modemLedText() {
  if (modemFwLights) switch (modemLed) {
    case MLED_BLINK: return "blinking";
    case MLED_SHORT: return "short blink every 20 s";
    case MLED_ON:    return "always on";
    case MLED_OFF:   return "always off";
  }
  // Our modem firmware with a quiet LED says so in its version text
  if (modemFirmwareVersion.indexOf(" LED on ") > 0) return "always on";
  if (modemLedReversed()) return "always off";
  return "";
}

// Send the LED setting; only for a modem that knows the command, and with nobody else reading the serial port
static bool sendModemLed() {
  const uint8_t AS_BUILT = 0xFF;
  static const uint8_t style[MLED_COUNT] = {AS_BUILT, 0, 1, 2, 3};
  uint8_t d[9] = {0,                                   // 1 = every LED dark
                  style[modemLed < MLED_COUNT ? modemLed : MLED_FIRMWARE],
                  modemLed == MLED_FIRMWARE ? AS_BUILT : (uint8_t)(modemLed != MLED_BLINK),   // mode LEDs while idle: 1 = dark
                  1, 1,                                // mode LEDs during a call, RX and TX LEDs: on
                  AS_BUILT, AS_BUILT, AS_BUILT,        // which LEDs show NXDN, M17 and POCSAG
                  (uint8_t)(modemLed != MLED_FIRMWARE && modemLedReversed())};
  while (MMDVM_SERIAL.available()) MMDVM_SERIAL.read();
  sendMMDVMCommand(CMD_SET_LIGHTS, d, sizeof(d));
  return waitForModemAck(500);
}

/*
 * Initialize and configure MMDVM modem
 * Based on esp32_mmdvm_hotspot setupMMDVM()
 */
void setupMMDVM()
{
  // Always reset so the post-init GET_VERSION retry runs fresh.
  // The NVS-cached value is only for display before the modem responds on boot;
  // once setupMMDVM() is called we always re-read directly from the hardware.
  modemFirmwareVersion = "Unknown";

  addLogMessage("[MODEM Task] Initializing MMDVM...");

  // CRITICAL: Initialize main MMDVM serial FIRST (per working hotspot code)
  MMDVM_SERIAL.begin(MMDVM_SERIAL_BAUD, SERIAL_8N1, mmdvmRxPin, mmdvmTxPin);
  vTaskDelay(100 / portTICK_PERIOD_MS);
  addLogMessage("[MODEM Task] Serial2 initialized on GPIO " + String(mmdvmTxPin) + "/" + String(mmdvmRxPin));
  publishMqtt(mqttModemTaskTopic.c_str(),
              "{\"event\":\"serial_ready\",\"tx_pin\":" + String(mmdvmTxPin) +
              ",\"rx_pin\":" + String(mmdvmRxPin) + "}");

  // Start the wakeup serial on the wakeup pin (ETH-Elite: GPIO 13) BEFORE the reset, and KEEP IT ACTIVE.
  // On the commercial 1.9" TFT board this pin (GPIO 15) floated until here: a reset that came before
  // it was steady left the modem silent for ~20 s after a power-on. Now the line idles high first.
  // The modem needs continuous UART activity to stay awake. Boards without a wakeup line skip this.
  if (mmdvmWakeupPin >= 0) {
    addLogMessage("[MODEM Task] Starting MMDVM wakeup serial on GPIO " + String(mmdvmWakeupPin) + "...");
    publishMqtt(mqttModemTaskTopic.c_str(),
                "{\"event\":\"wakeup_serial_starting\",\"pin\":" + String(mmdvmWakeupPin) + "}");
    // Send only (RX = -1): the receive pin was GPIO 1, which never received anything on our hardware
    // and is encoder B on the commercial TFT board.
    MMDVMWakeup.begin(115200, SERIAL_8N1, -1, mmdvmWakeupPin);
    mmdvmWakeupActive = true;
    vTaskDelay(200 / portTICK_PERIOD_MS);          // let the line settle before the reset
  } else {
    addLogMessage("[MODEM Task] No wakeup pin set - using the modem serial only");
  }

  // Reset the modem by its pins on every start. A restart of the ESP32 alone (OTA, reboot from the
  // knob or the web) does not reset the STM32, which could stay stuck mid-frame and not answer until
  // a power cycle. BOOT0 low first, so it starts its firmware and not the bootloader.
  if (mmdvmResetPin >= 0) {
    if (mmdvmBootPin >= 0) { pinMode(mmdvmBootPin, OUTPUT); digitalWrite(mmdvmBootPin, LOW); }
    pinMode(mmdvmResetPin, OUTPUT);
    digitalWrite(mmdvmResetPin, LOW);
    vTaskDelay(100 / portTICK_PERIOD_MS);
    digitalWrite(mmdvmResetPin, HIGH);
    vTaskDelay(500 / portTICK_PERIOD_MS);
    addLogMessage("[MODEM Task] Modem reset by its RESET pin (GPIO " + String(mmdvmResetPin) + ")");
  }
  publishMqtt(mqttModemTaskTopic.c_str(), "{\"event\":\"initializing\"}");

  unsigned long modemResetMs = millis();   // the modem starts its firmware from here

  // Send wakeup commands and try to get version
  uint8_t wakeCmd[] = {MMDVM_FRAME_START, 0x03, CMD_GET_VERSION};
  bool versionFromWakeup = false;
  uint8_t wakeRxBuffer[256];
  int wakeRxPtr = 0;

  addLogMessage("[MODEM Task] Sending wakeup commands...");
  publishMqtt(mqttModemTaskTopic.c_str(), "{\"event\":\"sending_wakeup\"}");
  for (int attempt = 0; attempt < 20 && !versionFromWakeup; attempt++)
  {
    // Send on wakeup serial to keep modem active
    if (mmdvmWakeupActive) {
      MMDVMWakeup.write(wakeCmd, 3);
      MMDVMWakeup.flush();
    }
    vTaskDelay(100 / portTICK_PERIOD_MS);

    // Also try on main serial occasionally (every attempt when there is no wakeup line)
    if (!mmdvmWakeupActive || attempt % 5 == 0)
    {
      MMDVM_SERIAL.write(wakeCmd, 3);
      MMDVM_SERIAL.flush();
    }

    // Check for response on wakeup serial
    unsigned long timeout = millis() + 50;
    while (mmdvmWakeupActive && millis() < timeout && MMDVMWakeup.available())
    {
      uint8_t byte = MMDVMWakeup.read();

      if (wakeRxPtr == 0 && byte != MMDVM_FRAME_START)
      {
        continue;
      }

      wakeRxBuffer[wakeRxPtr++] = byte;

      if (wakeRxPtr >= 2)
      {
        uint8_t frameLength = wakeRxBuffer[1];

        if (wakeRxPtr >= frameLength)
        {
          if (frameLength >= 3 && wakeRxBuffer[2] == CMD_GET_VERSION && wakeRxPtr > 4)
          {
            modemFirmwareVersion = "Unknown";
            for (int j = 4; j < wakeRxPtr && wakeRxBuffer[j] != 0x00; j++)
            {
              if (wakeRxBuffer[j] >= 32 && wakeRxBuffer[j] < 127)
              {
                modemFirmwareVersion += (char)wakeRxBuffer[j];
              }
            }
            addLogMessage("[MODEM Task] Modem Firmware (from wakeup): " + modemFirmwareVersion);
            publishMqtt(mqttModemTaskTopic.c_str(),
                        "{\"event\":\"firmware_version\",\"source\":\"wakeup\",\"version\":\"" + modemFirmwareVersion + "\"}");
            versionFromWakeup = true;
          }
          wakeRxPtr = 0;
        }
      }

      if (wakeRxPtr >= sizeof(wakeRxBuffer))
      {
        wakeRxPtr = 0;
      }
    }
  }

  addLogMessage("[MODEM Task] Wakeup commands sent");
  publishMqtt(mqttModemTaskTopic.c_str(), "{\"event\":\"wakeup_active\"}");

  // Clear any stale data from wakeup phase
  while (MMDVM_SERIAL.available())
  {
    MMDVM_SERIAL.read();
  }

  // Wait until the modem answers at all. Some modems (the commercial 1.9" TFT board) stay silent for
  // several seconds after their reset: everything sent before that, the configuration included, was
  // lost, the screen said NO MODEM and the first call stalled until the modem was set up again.
  // GET_VERSION every 250 ms until any byte comes back, at most MODEM_ANSWER_WAIT_MS after the reset.
  if (!versionFromWakeup)
  {
    // Still silent 4 s after the reset: reset it once more. Seen on the commercial 1.9" TFT board after a
    // power-on: the first reset comes before its wakeup line (which there is also the TFT power line, GPIO 15)
    // has settled, and the modem stays silent for ~20 s; a second reset, once that line is steady, gets
    // an answer within about 2 s (the same as the retry from the modem task).
    const unsigned long MODEM_ANSWER_WAIT_MS = 12000, MODEM_SECOND_RESET_MS = 4000;
    unsigned long waitStart = modemResetMs;
    bool heard = false, secondReset = false;
    while (!heard && millis() - waitStart < MODEM_ANSWER_WAIT_MS)
    {
      if (!secondReset && mmdvmResetPin >= 0 && millis() - modemResetMs >= MODEM_SECOND_RESET_MS)
      {
        secondReset = true;
        digitalWrite(mmdvmResetPin, LOW);
        vTaskDelay(100 / portTICK_PERIOD_MS);
        digitalWrite(mmdvmResetPin, HIGH);
        modemResetMs = millis();
        addLogMessage("[MODEM Task] No answer 4 s after the reset - resetting the modem once more");
      }
      while (MMDVM_SERIAL.available()) MMDVM_SERIAL.read();
      MMDVM_SERIAL.write(wakeCmd, 3);
      MMDVM_SERIAL.flush();
      unsigned long until = millis() + 250;
      while (millis() < until)
      {
        if (MMDVM_SERIAL.available()) { heard = true; break; }
        vTaskDelay(10 / portTICK_PERIOD_MS);
      }
    }
    vTaskDelay(100 / portTICK_PERIOD_MS);          // let the rest of that reply arrive, then clear it below
    addLogMessage(heard ? "[MODEM Task] Modem answered " + String((millis() - modemResetMs) / 1000.0, 1) + " s after its " +
                              (secondReset ? "second reset" : "reset")
                        : "[MODEM Task] Modem silent for " + String((millis() - waitStart) / 1000) + " s after its reset");
  }

  // Now modem is awake - send GET_VERSION on main serial and wait for response
  if (!versionFromWakeup)
  {
    uint8_t mainRxBuffer[256];
    int mainRxPtr = 0;

    // setupMMDVM() starts with "Unknown", so isEmpty() alone was never true and these five tries
    // never ran: detection hung on the single post-init try below.
    // Fix by Fernando Francisco Azevedo (fernandofatech), esp32-mmdvm-hotspot-ce issue #63.
    for (int vAttempt = 0; vAttempt < 5 && (modemFirmwareVersion.isEmpty() || modemFirmwareVersion == "Unknown"); vAttempt++)
    {
      // Clear buffer
      while (MMDVM_SERIAL.available()) MMDVM_SERIAL.read();
      mainRxPtr = 0;

      // Send GET_VERSION on main serial
      MMDVM_SERIAL.write(wakeCmd, 3);
      MMDVM_SERIAL.flush();

      // Wait for response with longer timeout
      unsigned long mainTimeout = millis() + 500;
      while (millis() < mainTimeout)
      {
        if (MMDVM_SERIAL.available())
        {
          uint8_t byte = MMDVM_SERIAL.read();
          if (mainRxPtr == 0 && byte != MMDVM_FRAME_START)
          {
            continue;
          }
          mainRxBuffer[mainRxPtr++] = byte;
          if (mainRxPtr >= 2)
          {
            uint8_t frameLength = mainRxBuffer[1];
            if (mainRxPtr >= frameLength)
            {
              if (frameLength >= 3 && mainRxBuffer[2] == CMD_GET_VERSION && mainRxPtr > 4)
              {
                modemFirmwareVersion = "";
                for (int j = 4; j < mainRxPtr && mainRxBuffer[j] != 0x00; j++)
                {
                  if (mainRxBuffer[j] >= 32 && mainRxBuffer[j] < 127)
                  {
                    modemFirmwareVersion += (char)mainRxBuffer[j];
                  }
                }
                addLogMessage("[MODEM Task] Modem Firmware: " + modemFirmwareVersion);
                publishMqtt(mqttModemTaskTopic.c_str(),
                            "{\"event\":\"firmware_version\",\"source\":\"main\",\"version\":\"" + modemFirmwareVersion + "\"}");
                break;
              }
              mainRxPtr = 0;
            }
          }
          if (mainRxPtr >= sizeof(mainRxBuffer))
          {
            mainRxPtr = 0;
          }
        }
        else
        {
          vTaskDelay(10 / portTICK_PERIOD_MS);
        }
      }
    }
  }

  vTaskDelay(500 / portTICK_PERIOD_MS);

  // Only request firmware version ONCE, before config. Do not repeat after config.
  // (No code here: removed duplicate version request)

  // Set frequency BEFORE config (per MMDVMHost sequence)
  addLogMessage("[MODEM Task] Setting frequency: RX=" + String(dmrRxFreq) + " TX=" + String(dmrTxFreq) + ", Power=" + String(dmrRfPower) + ", CC=" + String(dmrColorCode));
  publishMqtt(mqttModemTaskTopic.c_str(),
              "{\"event\":\"set_frequency\",\"rx_hz\":" + String(dmrRxFreq) +
              ",\"tx_hz\":" + String(dmrTxFreq) +
              ",\"power\":" + String(dmrRfPower) +
              ",\"color_code\":" + String(dmrColorCode) + "}");
  sendFrequency(dmrRxFreq, dmrTxFreq, dmrRfPower);
  vTaskDelay(100 / portTICK_PERIOD_MS);

  // Build configuration packet (23 bytes)
  uint8_t config[23];
  memset(config, 0, sizeof(config));

  // Byte 0: Flags (bit 7=simplex)
  config[0] = 0x80; // Simplex mode

  // Byte 1: Mode enables (bitfield)
  uint8_t modeEnables = 0x00;
  if (modeDstarEnabled)
    modeEnables |= 0x01;
  if (modeDmrEnabled)
    modeEnables |= 0x02;
  if (modeYsfEnabled)
    modeEnables |= 0x04;
  if (modeP25Enabled)
    modeEnables |= 0x08;
  if (modeNxdnEnabled)
    modeEnables |= 0x10;
  if (modeM17Enabled)
    modeEnables |= 0x40;
  if (modePocsagEnabled)
    modeEnables |= 0x20;
  config[1] = modeEnables;

  // Byte 2: TX delay (0-50)
  config[2] = MMDVM_TX_DELAY;

  // Byte 3: Modem state (set to first enabled mode, or IDLE)
  uint8_t modemState = 0x00; // IDLE
  String modeStr = "IDLE";
  if (modeDmrEnabled)
  {
    modemState = 0x02; // DMR
    modeStr = "DMR";
  }
  else if (modeDstarEnabled)
  {
    modemState = 0x01; // D-Star
    modeStr = "D-Star";
  }
  else if (modeYsfEnabled)
  {
    modemState = 0x03; // YSF
    modeStr = "YSF";
  }
  else if (modeP25Enabled)
  {
    modemState = 0x04; // P25
    modeStr = "P25";
  }
  else if (modeNxdnEnabled)
  {
    modemState = 0x05; // NXDN
    modeStr = "NXDN";
  }
  else if (modeM17Enabled)
  {
    modemState = 0x07; // M17 (STATE_M17 = 7)
    modeStr = "M17";
  }
  else if (modePocsagEnabled)
  {
    modemState = 0x06; // POCSAG (STATE_POCSAG = 6)
    modeStr = "POCSAG";
  }
  config[3] = modemState;

  // Byte 4: RX level (set to 0xFF for max)
  config[4] = 0xFF;

  // Byte 5: CW ID TX level (set to 0xFF for max)
  config[5] = 0xFF;

  // Byte 6: DMR Color Code (0-15) - CRITICAL for DMR
  config[6] = dmrColorCode;

  // Byte 7: DMR delay (duplex only, 0 for simplex)
  config[7] = 0x00;

  // Set all unused bytes to 0x00 for compatibility
  config[8] = 0x00;
  config[13] = 0x00;
  config[14] = 0x00;
  config[16] = 0x00;
  config[18] = 0x00;
  config[19] = 0x00;
  config[20] = 0x00;
  config[22] = 0x00;

  // Bytes 9-21: TX level of each mode. MMDVM_HS scales the deviation by level/128, so 128 is the
  // nominal deviation; 0xFF (as before) nearly doubled it and radios decoded the hotspot badly
  // (choppy audio, no caller shown). The level saved in Modem Settings (default 128) is used.
  const uint8_t txl = modemTxLevelByte();
  config[9] = txl;   // D-Star
  config[10] = txl;  // DMR
  config[11] = txl;  // YSF
  config[12] = txl;  // P25
  config[15] = txl;  // NXDN
  config[17] = txl;  // POCSAG
  config[21] = txl;  // M17

  addLogMessage("[MODEM Task] Setting configuration - Mode: " + modeStr + ", Color Code: " + String(dmrColorCode));
  publishMqtt(mqttModemTaskTopic.c_str(),
              "{\"event\":\"set_config\",\"mode\":\"" + modeStr +
              "\",\"color_code\":" + String(dmrColorCode) + "}");
  sendMMDVMCommand(CMD_SET_CONFIG, config, 23);
  vTaskDelay(400 / portTICK_PERIOD_MS); // Increased delay for modem to apply config

  bool modemAnswered = false;   // any byte back from the modem in the post-init retry below

  // Post-init firmware version retry.
  // SET_FREQ / SET_CONFIG were sent without waiting for an ACK, so nothing is confirmed yet.
  // Try GET_VERSION one more time with a clean buffer; any reply means a modem is there.
  if (modemFirmwareVersion.isEmpty() || modemFirmwareVersion == "Unknown")
  {
    uint8_t piRxBuf[256];
    int     piPtr = 0;
    uint8_t getVerCmd[] = {MMDVM_FRAME_START, 0x03, CMD_GET_VERSION};

    while (MMDVM_SERIAL.available()) MMDVM_SERIAL.read(); // flush stale bytes
    MMDVM_SERIAL.write(getVerCmd, 3);
    MMDVM_SERIAL.flush();

    unsigned long piEnd = millis() + 1000;
    while (millis() < piEnd)
    {
      if (MMDVM_SERIAL.available())
      {
        uint8_t b = MMDVM_SERIAL.read();
        modemAnswered = true;
        if (piPtr == 0 && b != MMDVM_FRAME_START) continue;
        piRxBuf[piPtr++] = b;
        if (piPtr >= 2)
        {
          uint8_t flen = piRxBuf[1];
          if (piPtr >= flen)
          {
            if (flen >= 3 && piRxBuf[2] == CMD_GET_VERSION && piPtr > 4)
            {
              modemFirmwareVersion = "";
              for (int j = 4; j < piPtr && piRxBuf[j] != 0x00; j++)
              {
                if (piRxBuf[j] >= 32 && piRxBuf[j] < 127)
                  modemFirmwareVersion += (char)piRxBuf[j];
              }
              addLogMessage("[MODEM Task] Modem Firmware (post-init): " + modemFirmwareVersion);
              publishMqtt(mqttModemTaskTopic.c_str(),
                          "{\"event\":\"firmware_version\",\"source\":\"post_init\",\"version\":\"" +
                          modemFirmwareVersion + "\"}");
              break;
            }
            piPtr = 0; // not a version frame, skip and re-sync
          }
        }
        if (piPtr >= (int)sizeof(piRxBuf)) piPtr = 0;
      }
      else
      {
        vTaskDelay(10 / portTICK_PERIOD_MS);
      }
    }
  }

  // Persist detected firmware version to NVS so the firmware page can show it
  // immediately on the next boot before the modem has responded.
  if (modemFirmwareVersion.length() > 0 && modemFirmwareVersion != "Unknown")
  {
    if (preferences.getString("modem_fw", "") != modemFirmwareVersion)
      preferences.putString("modem_fw", modemFirmwareVersion.c_str());

    // Parse the version string into individual fields for MQTT / UI use.
    parseModemFirmwareVersion();

    // The modem was just reset, so its LED works as its firmware was built
    if (modemFwLights && modemLed != MLED_FIRMWARE)
    {
      modemLedAck = sendModemLed();
      addLogMessage("[MODEM Task] Modem LED: " + modemLedText() + (modemLedAck ? "" : " (no ACK from the modem)"));
    }
  }

  // Mark modem as ready (even without version, commands are working)
  // The modem responds to frequency and config commands even if version read fails
  modemPresent = modemAnswered || (modemFirmwareVersion.length() > 0 && modemFirmwareVersion != "Unknown");
  if (modemFirmwareVersion.length() > 0 && modemFirmwareVersion != "Unknown")
  {
    mmdvmReady = true;
    addLogMessage("[MODEM Task] MMDVM initialized successfully - Mode: " + modeStr + ", FW: " + modemFirmwareVersion);
    publishMqtt(mqttModemTaskTopic.c_str(),
                "{\"event\":\"initialized\",\"firmware\":\"" + modemFirmwareVersion +
                "\",\"mode\":\"" + modeStr +
                "\",\"color_code\":" + String(dmrColorCode) + "}");
  }
  else
  {
    // No version. Behaviour unchanged (the hotspot keeps running, network side works), but say
    // honestly whether the modem answered at all.
    mmdvmReady = true;
    if (modemAnswered)
      addLogMessage("[MODEM Task] MMDVM initialized (no firmware version detected, but modem is responding) - Mode: " + modeStr);
    else
      addLogMessage("[MODEM Task] WARNING: no response from the modem (not connected, no power, or wrong pins in "
                    "Modem Settings?) - continuing without RF - Mode: " + modeStr);
    publishMqtt(mqttModemTaskTopic.c_str(),
                "{\"event\":\"initialized\",\"firmware\":\"unknown\",\"responding\":" +
                String(modemAnswered ? "true" : "false") + ",\"mode\":\"" + modeStr +
                "\",\"color_code\":" + String(dmrColorCode) + "}");
  }
  // CW ID at startup (setting under CW ID, off by default): once per boot, only with a real
  // callsign. Uses the same path as "Test Now" / the long button press.
  static bool startupCwidDone = false;
  if (!startupCwidDone)
  {
    startupCwidDone = true;
    if (cwidAtBoot)
    {
      String cs = userCallsign;
      cs.trim();
      cs.toUpperCase();
      if (cs.length() >= 3 && cs != "N0CALL" && cs != "NOCALL")
      {
        cwidTestRequested = true;
        addLogMessage("[MODEM Task] CW ID at startup: " + cs);
      }
      else
      {
        addLogMessage("[MODEM Task] CW ID at startup skipped: no callsign set");
      }
    }
  }

}

/*
 * Restore modem to DMR/idle configuration after CW ID transmission.
 * Mirrors restoreModemAfterPocsag() in mmdvm_pocsag.cpp.
 * Returns true when the modem acknowledged the configuration.
 */
static bool modemFreqAck = false, modemFreqNak = false;   // the modem's answer to the last SET_FREQ sent here
static bool restoreModemAfterCwid(const char *logLine = "[MODEM Task] Modem restored after CW ID")
{
  while (MMDVM_SERIAL.available()) MMDVM_SERIAL.read();
  sendFrequency(dmrRxFreq, dmrTxFreq, dmrRfPower);
  modemFreqAck = waitForModemAck(1000, &modemFreqNak);
  vTaskDelay(50 / portTICK_PERIOD_MS);

  uint8_t config[23];
  memset(config, 0, sizeof(config));
  config[0]  = 0x80; // simplex
  uint8_t modeEnables = 0x00;
  if (modeDstarEnabled)  modeEnables |= 0x01;
  if (modeDmrEnabled)    modeEnables |= 0x02;
  if (modeYsfEnabled)    modeEnables |= 0x04;
  if (modeP25Enabled)    modeEnables |= 0x08;
  if (modeNxdnEnabled)   modeEnables |= 0x10;
  if (modeM17Enabled)    modeEnables |= 0x40;
  if (modePocsagEnabled) modeEnables |= 0x20;
  config[1]  = modeEnables;
  config[2]  = MMDVM_TX_DELAY;
  config[3]  = MODE_IDLE;
  config[4]  = 0xFF; config[5]  = 0xFF;
  config[6]  = dmrColorCode;
  const uint8_t txl = modemTxLevelByte();
  config[9]  = txl; config[10] = txl; config[11] = txl;
  config[12] = txl; config[15] = txl; config[17] = txl;
  config[21] = txl;
  while (MMDVM_SERIAL.available()) MMDVM_SERIAL.read();
  sendMMDVMCommand(CMD_SET_CONFIG, config, 23);
  bool ack = waitForModemAck(1000);
  vTaskDelay(50 / portTICK_PERIOD_MS);
  if (logLine) addLogMessage(logLine);
  return ack;
}

volatile bool modemRetuneRequested = false;
static volatile bool modemRetuneRunning = false;
volatile bool modemRetuneAck = false;
bool modemRetunePending() { return modemRetuneRequested || modemRetuneRunning; }

void modemSetTxLevel(int level) {
  if (level < 1 || level > 255) return;            // 0 would be a carrier without modulation
  if (level != mmdvmTxLevel) {
    extern void saveSettings();
    addLogMessage("[Settings] TX level " + String(mmdvmTxLevel) + " -> " + String(level));
    mmdvmTxLevel = level;
    saveSettings();
  }
  modemRetuneRequested = true;
}

// New frequencies / colour code / power, see system_modem.h. Only the modem task changes the settings in use.
struct ModemRadio { uint32_t rx, tx; uint8_t cc, power; };
static ModemRadio radioWanted;
static volatile ModemRadioState radioState = MRS_IDLE;
static ModemRadio radioInUse() { return {dmrRxFreq, dmrTxFreq, dmrColorCode, dmrRfPower}; }
static void radioUse(const ModemRadio &r) { dmrRxFreq = r.rx; dmrTxFreq = r.tx; dmrColorCode = r.cc; dmrRfPower = r.power; }
ModemRadioState modemRadioState() { return radioState; }

void modemSetRadio(uint32_t rxFreq, uint32_t txFreq, uint8_t colorCode, uint8_t rfPower) {
  if (radioState == MRS_WAITING) return;           // one at a time
  radioWanted = {rxFreq, txFreq, colorCode, rfPower};
  radioState = MRS_WAITING;
  modemRetuneRequested = true;
}

// The modem has answered (or not) to the settings of modemSetRadio(), which are in use now; old = those before
static void radioFinish(const ModemRadio &old, bool configAck) {
  extern void saveSettings();
  extern void dmrRequestReconnect();
  extern bool dmrServerEspNow;
  const ModemRadio now = radioInUse();
  String what = "RX " + String(now.rx) + " Hz, TX " + String(now.tx) + " Hz, colour code " + String(now.cc) + ", power " + String(now.power);
  if (modemFreqNak) {
    radioUse(old);
    restoreModemAfterCwid(nullptr);
    addLogMessage("[Settings] The modem refused " + what + " - the old settings stay");
    radioState = MRS_REFUSED;
    return;
  }
  saveSettings();
  addLogMessage("[Settings] Radio settings from the menu: " + what);
  // the DMR master shows the frequency and colour code of the login: log in again, as the DMR page does
  if ((old.rx != now.rx || old.tx != now.tx || old.cc != now.cc) && !dmrServerEspNow) dmrRequestReconnect();
  radioState = modemFreqAck && configAck ? MRS_OK : MRS_NO_ANSWER;
}

/*
 * TASK: MMDVM Modem Management
 *
 * Manages modem initialization, keeps wakeup serial active,
 * and handles periodic CW ID transmission for regulatory compliance.
 */
void modemTask(void *parameter)
{
  addLogMessage("[MODEM Task] Started");
  publishMqtt(mqttModemTaskTopic.c_str(), "{\"event\":\"started\"}");

  setupMMDVM();

  // Start timer after setup so first CW ID fires after one full interval,
  // not immediately on boot.
  unsigned long lastCwidMs = millis();

  // Modem retry: if the init handshake never got an answer (plugged in late, slow
  // UART settle), try the config sequence again periodically. Only while modemPresent
  // is still false - once any frame comes in (see dmrTask), that flag flips directly
  // without going through here.
  unsigned long lastModemRetryMs = millis();
  const unsigned long MODEM_RETRY_INTERVAL_MS = 45000;
  const unsigned long MODEM_QUICK_RETRY_MS = 10000;   // first three retries
  const uint8_t MODEM_VERSION_RETRY_MAX = 6;          // modem answers, version never comes: give up after this

  // MQTT is typically not connected yet when setupMMDVM() runs during boot.
  // Track whether we have successfully published the firmware version so we
  // can retry once MQTT comes online.
  bool firmwareVersionPublished = false;

  while (true)
  {
    // Deferred firmware version publish: retry until MQTT is connected.
    if (!firmwareVersionPublished && mqttConnected &&
        modemFirmwareVersion.length() > 0 && modemFirmwareVersion != "Unknown")
    {
      publishMqtt(mqttModemTaskTopic.c_str(),
                  String("{\"event\":\"firmware_version\"") +
                 // ",\"full\":\""     + modemFirmwareVersion + "\"" +
                  ",\"hardware\":\"" + modemFwHardware      + "\"" +
                  ",\"version\":\""  + modemFwVersion       + "\"" +
                  ",\"date\":\""     + modemFwDate          + "\"" +
                  ",\"crystal\":\""  + modemFwCrystal       + "\"" +
                  ",\"chip\":\""     + modemFwChip          + "\"" +
                  ",\"authors\":\""  + modemFwAuthors       + "\"" +
                  ",\"git_id\":\""   + modemFwGitId         + "\"}");
      firmwareVersionPublished = true;
    }

    if ((cwidEnabled || cwidTestRequested) && mmdvmReady && !pocsagTxInProgress)
    {
      // Guard against cwidIntervalMin == 0 which would make interval = 0 ms
      // and fire CW ID on every loop iteration.
      uint8_t safeInterval = (cwidIntervalMin == 0) ? 1 : cwidIntervalMin;
      unsigned long cwidIntervalMs = (unsigned long)safeInterval * 60UL * 1000UL;
      bool isTestTx = cwidTestRequested;
      if (isTestTx || millis() - lastCwidMs >= cwidIntervalMs)
      {
        cwidTestRequested = false;

        // Wait for any ongoing DMR TX or RF RX to finish before keying up
        if (dmrTxActive || dmrRfRxActive)
        {
          addLogMessage("[MODEM Task] CW ID: waiting for DMR to finish...");
          while (dmrTxActive || dmrRfRxActive)
            vTaskDelay(500 / portTICK_PERIOD_MS);
          vTaskDelay(500 / portTICK_PERIOD_MS); // brief guard time after DMR ends
        }

        // Gate DMR serial reads for the duration of CW ID
        pocsagTxInProgress = true;

        // Choose frequency: if any digital mode is active use DMR freq;
        // if POCSAG-only, transmit on the POCSAG frequency so the ID
        // appears on the same channel as the paging transmissions.
        bool anyDigitalMode = modeDmrEnabled || modeDstarEnabled ||
                              modeYsfEnabled || modeP25Enabled || modeNxdnEnabled || modeM17Enabled;
        uint32_t cwidFreq = (modePocsagEnabled && !anyDigitalMode)
                            ? pocsagFrequency
                            : dmrTxFreq;

        // Flush stale bytes, then set modem IDLE so firmware accepts SEND_CWID
        // (firmware rejects SEND_CWID unless m_modemState == STATE_IDLE)
        while (MMDVM_SERIAL.available()) MMDVM_SERIAL.read();
        uint8_t idleMode = MODE_IDLE;
        sendMMDVMCommand(CMD_SET_MODE, &idleMode, 1);
        waitForModemAck(1000);
        vTaskDelay(50 / portTICK_PERIOD_MS);

        // If CW ID frequency differs from current modem frequency, retune first
        if (cwidFreq != dmrTxFreq)
        {
          while (MMDVM_SERIAL.available()) MMDVM_SERIAL.read();
          sendFrequency(cwidFreq, cwidFreq, dmrRfPower);
          waitForModemAck(1000);
          vTaskDelay(50 / portTICK_PERIOD_MS);
        }

        // Send CW ID callsign
        while (MMDVM_SERIAL.available()) MMDVM_SERIAL.read();
        sendMMDVMCommand(CMD_SEND_CWID,
                         (uint8_t *)userCallsign.c_str(),
                         (uint8_t)userCallsign.length());

        // Always wait the full TX time regardless of ACK detection.
        // The firmware processes SEND_CWID and starts transmitting before (or
        // simultaneously with) sending the ACK.  If we abort early on an ACK
        // timeout, restoreModemAfterCwid() fires immediately and cuts the CW
        // off mid-callsign.  Waiting first guarantees the full callsign is sent.
        // At ~20 WPM: ~600 ms per character + 3 s end margin.
        unsigned long txWaitMs = (unsigned long)userCallsign.length() * 600UL + 3000UL;

        waitForModemAck(1000); // consume ACK/NAK if it arrives; result not critical
        String txReason = isTestTx ? " [TEST]" : "";
        addLogMessage("[MODEM Task] CW ID TX" + txReason + ": " + userCallsign +
                      " (on " + String(cwidFreq / 1000) + " kHz)");
        publishMqtt(mqttModemTaskTopic.c_str(),
                    "{\"event\":\"cwid_tx\",\"callsign\":\"" + userCallsign +
                    "\",\"freq_khz\":" + String(cwidFreq / 1000) +
                    ",\"test\":" + String(isTestTx ? "true" : "false") + "}");
        vTaskDelay(txWaitMs / portTICK_PERIOD_MS);

        restoreModemAfterCwid();
        pocsagTxInProgress = false;
        lastCwidMs = millis();
      }
    }

    // Modem that answered something but never gave its version (e.g. a battery-powered board where
    // the Wi-Fi association current peak lands on the modem start-up): its configuration may not
    // have taken either. Init again a few times, quickly at first, with the DMR reads held off.
    // By Fernando Francisco Azevedo (fernandofatech), esp32-mmdvm-hotspot-ce issue #63.
    const bool versionUnknown = modemFirmwareVersion.isEmpty() || modemFirmwareVersion == "Unknown";
    const unsigned long retryEvery = (modemInitRetries < 3) ? MODEM_QUICK_RETRY_MS : MODEM_RETRY_INTERVAL_MS;
    if ((!modemPresent || (versionUnknown && modemInitRetries < MODEM_VERSION_RETRY_MAX)) &&
        millis() - lastModemRetryMs >= retryEvery)
    {
      lastModemRetryMs = millis();
      // Never while DMR is mid-call or POCSAG owns the UART - resetting the serial
      // port and re-sending config would glitch a live transmission.
      if (!dmrTxActive && !dmrRfRxActive && !pocsagTxInProgress)
      {
        if (modemInitRetries < 255) modemInitRetries++;
        addLogMessage(modemPresent ? "[MODEM Task] Modem answered but gave no version - init again (" +
                                         String(modemInitRetries) + "/" + String(MODEM_VERSION_RETRY_MAX) + ")"
                                   : String("[MODEM Task] Still no modem - retrying init"));
        pocsagTxInProgress = true;   // gate the DMR serial reads while the handshake runs
        setupMMDVM();
        pocsagTxInProgress = false;
      }
    }

    // No modem to send them to: keep the new radio settings for when there is one
    if (radioState == MRS_WAITING && !modemPresent && !pocsagTxInProgress)
    {
      ModemRadio old = radioInUse();
      radioUse(radioWanted);
      modemFreqAck = modemFreqNak = false;
      radioFinish(old, false);
    }

    // New frequency offsets (Calibrate screen), TX level (web page, menu) or frequency / colour code / power
    // (menu, modemSetRadio()): sent to the running modem between transmissions, the same way the modem is set back after a CW ID (idle, SET_FREQ with the offsets, SET_CONFIG).
    // From fernandofatech's CE fork.
    if (modemRetuneRequested && mmdvmReady && !pocsagTxInProgress && !dmrTxActive && !dmrRfRxActive)
    {
      modemRetuneRunning = true;                 // before the request is cleared: modemRetunePending() has no gap
      modemRetuneRequested = false;
      pocsagTxInProgress = true;                 // gate the DMR serial reads meanwhile
      while (MMDVM_SERIAL.available()) MMDVM_SERIAL.read();
      uint8_t idleMode = MODE_IDLE;
      sendMMDVMCommand(CMD_SET_MODE, &idleMode, 1);
      waitForModemAck(1000);
      const bool newRadio = radioState == MRS_WAITING;
      const ModemRadio old = radioInUse();
      if (newRadio) radioUse(radioWanted);
      bool ack = restoreModemAfterCwid(nullptr); // SET_FREQ (with the offsets) + SET_CONFIG (with the TX level)
      if (newRadio) radioFinish(old, ack);
      pocsagTxInProgress = false;
      modemRetuneAck = ack;
      modemRetuneRunning = false;
      addLogMessage("[MODEM Task] Radio settings applied: offset RX " + String(mmdvmRxOffset) + " Hz, TX " +
                    String(mmdvmTxOffset) + " Hz, TX level " + String(modemTxLevelByte()) +
                    (ack ? "" : " (no ACK from the modem)"));
    }

    // New setting for the modem's LED (web page), also between transmissions. No modem, or one that does not know
    // the command: nothing to send, the setting is used when there is one.
    if (modemLedRequested && !pocsagTxInProgress && mmdvmReady)
    {
      if (!modemPresent || !modemFwLights)
        modemLedRequested = false;
      else if (!dmrTxActive && !dmrRfRxActive)
      {
        modemLedRunning = true;                  // before the request is cleared: modemLedPending() has no gap
        modemLedRequested = false;
        pocsagTxInProgress = true;               // gate the DMR serial reads meanwhile
        vTaskDelay(50 / portTICK_PERIOD_MS);
        modemLedAck = sendModemLed();
        pocsagTxInProgress = false;
        modemLedRunning = false;
        String now = modemLedText();
        addLogMessage("[MODEM Task] Modem LED: " + (now.length() ? now : String("as the modem firmware")) +
                      (modemLedAck ? "" : " (no ACK from the modem)"));
      }
    }

    // quicker while calibrating, and while new settings wait for the gap between two transmissions
    vTaskDelay((dmrCalibActive || modemRetuneRequested || modemLedRequested ? 200 : 1000) / portTICK_PERIOD_MS);
  }
}
