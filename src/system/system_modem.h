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
 * system_modem.h - MMDVM Modem Management
 *
 * Manages the MMDVM modem hardware communication:
 * - Wakeup serial (GPIO 13) - keeps modem active
 * - Communication serial (GPIO 43/44) - MMDVM protocol
 * - Initialization sequence
 * - Configuration management
 */

#ifndef SYSTEM_MODEM_H
#define SYSTEM_MODEM_H

#include <Arduino.h>
#include "include/config.h"

// MMDVM Serial definitions
#define MMDVM_SERIAL Serial2
extern HardwareSerial MMDVMWakeup;

//CWID command (not part of original MMDVM protocol, but supported by modem firmware for sending CWID on demand)
#define CMD_SEND_CWID 0x0A

// MMDVM Protocol Constants
#define MMDVM_FRAME_START 0xE0

// MMDVM Commands
#define CMD_GET_VERSION 0x00
#define CMD_GET_STATUS 0x01
#define CMD_SET_CONFIG 0x02
uint8_t modemTxLevelByte();   // TX level for SET_CONFIG, from Modem Settings (128 = nominal deviation)
#define CMD_SET_MODE 0x03
#define CMD_SET_FREQ 0x04
#define CMD_CAL_DATA 0x08
#define CMD_SET_LIGHTS 0x0F   // modem firmware 1.6.2 and newer ("Lights" in its version text)
#define CMD_DMR_DATA1 0x18
#define CMD_DMR_LOST1 0x19
#define CMD_DMR_DATA2 0x1A
#define CMD_DMR_LOST2 0x1B
#define CMD_DMR_SHORTLC 0x1C
#define CMD_DMR_START 0x1D
#define CMD_DMR_ABORT 0x1E
#define CMD_POCSAG_DATA 0x50
#define CMD_ACK 0x70
#define CMD_NAK 0x7F

// Mode constants
#define MODE_IDLE 0U
#define MODE_DSTAR 1U
#define MODE_DMR 2U
#define MODE_YSF 3U
#define MODE_P25 4U
#define MODE_NXDN 5U
#define MODE_POCSAG 6U

// CW ID Settings (loaded from NVS)
extern bool cwidEnabled;
extern uint8_t cwidIntervalMin;
extern bool cwidAtBoot;

// Set to true to trigger an immediate CW ID (used by /api/test-cwid)
extern volatile bool cwidTestRequested;

// Modem state
extern bool mmdvmReady;
// false = the modem gave no answer at all during init (not connected / no power / wrong pins):
// the hotspot keeps running without RF; web, TFT and OLED show "NO MODEM"
extern bool modemPresent;
// true while the modem has not answered yet but the start-up is still trying: the init is running or the
// quick retries (10 s apart) are not over. Displays show "STARTING" / "Modem starting..." then, NO MODEM only after.
bool modemSearching();

// Set to send the frequencies (with the RX/TX offsets) and the TX level to the running modem again: the
// modem task does it between transmissions. Used by the Calibrate screen (from fernandofatech's CE fork)
// and by modemSetTxLevel().
extern volatile bool modemRetuneRequested;
bool modemRetunePending();             // requested or being sent right now
extern volatile bool modemRetuneAck;   // the last one was acknowledged by the modem
// New TX level (1-255): saved, and sent to the running modem as above, also when it is unchanged ("send it
// again"). Used by the Modem Settings page and the TFT menu; then follow modemRetunePending() / modemRetuneAck.
void modemSetTxLevel(int level);

// Frequencies (Hz), colour code and RF power from the TFT menu, without a restart. The modem task sends them
// between two transmissions and saves them when the modem took them; when it refuses the frequency the old
// settings stay (and go back to the modem). Follow it with modemRadioState().
enum ModemRadioState : uint8_t { MRS_IDLE, MRS_WAITING, MRS_OK, MRS_REFUSED, MRS_NO_ANSWER };
void modemSetRadio(uint32_t rxFreq, uint32_t txFreq, uint8_t colorCode, uint8_t rfPower);
ModemRadioState modemRadioState();

// Service LED of the modem ("Modem LED" in Modem Settings, NVS modem_led), for modem firmware that takes SET_LIGHTS.
// MLED_FIRMWARE = as the modem firmware was built. modemSetLed() saves it and has the modem task send it between two
// transmissions, without a restart; then follow modemLedPending() / modemLedAck.
enum ModemLed : uint8_t { MLED_FIRMWARE, MLED_BLINK, MLED_SHORT, MLED_ON, MLED_OFF, MLED_COUNT };
extern uint8_t modemLed;
extern volatile bool modemLedAck;      // the last one was acknowledged by the modem
bool modemLedPending();                // requested or being sent right now
void modemSetLed(uint8_t led);
String modemLedText();                 // what the LED does, for the web pages; empty = nothing special to say
extern bool mmdvmWakeupActive;
extern String modemFirmwareVersion;

// Task handle
extern TaskHandle_t modemTaskHandle;

// Modem initialization and management
void initModemTask();
void modemTask(void *parameter);
void setupMMDVM();
void sendMMDVMCommand(uint8_t command, uint8_t *data, uint8_t dataLength);
void sendFrequency(uint32_t rxFreq, uint32_t txFreq, uint8_t rfPower);
bool waitForModemAck(unsigned long timeout, bool *nak = nullptr);   // nak: set to true when the modem refused it

#endif // SYSTEM_MODEM_H
