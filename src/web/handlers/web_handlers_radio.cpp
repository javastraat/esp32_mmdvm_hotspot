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
 * web_handlers_radio.cpp - RF / Radio Layer Settings Routes
 *
 * All routes registered here use the global `server` object (extern WebServer server).
 *
 * Routes:
 *   /api/save-rf-settings + reset  - RX/TX frequency, color code, RF power, TX level
 *   /api/tx-level (GET, POST)      - TX level, sent to the running modem without a reboot
 *   /api/modem-led (GET, POST)     - service LED of the modem, the same way
 */

#include "src/web/handlers/web_handlers_radio.h"
#include "src/system/system_webserver.h"   // extern WebServer server
#include "src/system/system_logger.h"      // addLogMessage()
#include "src/system/system_modem.h"       // modemRetuneRequested, modemPresent
#include "src/system/system_firmware.h"    // modemFwLights
#include "src/mmdvm/mmdvm_mode.h"          // mmdvmActiveTxLevel()
#include "include/config.h"            // DMR_RX_FREQ, DMR_TX_FREQ, DMR_COLOR_CODE, DMR_RF_POWER

// Runtime settings (defined in esp32-rtos-mmdvm.ino)
extern uint32_t dmrRxFreq;
extern uint32_t dmrTxFreq;
extern uint8_t dmrColorCode;
extern uint8_t dmrRfPower;
extern bool cwidEnabled;
extern uint8_t cwidIntervalMin;
extern bool cwidAtBoot;
extern int32_t mmdvmRxOffset;
extern int32_t mmdvmTxOffset;
extern int mmdvmTxLevel;
extern uint16_t rfTotSeconds;
extern String userCallsign;
extern volatile bool cwidTestRequested;
extern void saveSettings();

// TX level from a form field: a whole number 1-255 (0 would be a carrier without modulation), -1 = not valid
static int parseTxLevel(const String &s)
{
  if (s.length() < 1 || s.length() > 3) return -1;
  for (unsigned int i = 0; i < s.length(); i++) if (!isDigit(s[i])) return -1;
  int v = s.toInt();
  return v >= 1 && v <= 255 ? v : -1;
}

static void sendTxLevelState()
{
  bool own = false;
  uint8_t active = mmdvmActiveTxLevel(own);
  server.send(200, "application/json",
              "{\"level\":" + String(mmdvmTxLevel) + ",\"pending\":" + (modemRetunePending() ? "true" : "false") +
              ",\"ack\":" + (modemRetuneAck ? "true" : "false") + ",\"modem\":" + (modemPresent ? "true" : "false") +
              ",\"mode\":\"" + mmdvmModeName(mmdvmActiveMode) + "\",\"mode_level\":" + String(active) +
              ",\"mode_own\":" + (own ? "true" : "false") + "}");
}

static void sendModemLedState()
{
  server.send(200, "application/json",
              "{\"led\":" + String(modemLed) + ",\"pending\":" + (modemLedPending() ? "true" : "false") +
              ",\"ack\":" + (modemLedAck ? "true" : "false") + ",\"modem\":" + (modemPresent ? "true" : "false") +
              ",\"supported\":" + (modemFwLights ? "true" : "false") + "}");
}

void registerRadioRoutes()
{
  // Service LED of the modem, live: saved, and sent to the modem by the modem task between transmissions
  server.on("/api/modem-led", HTTP_GET, []() { sendModemLedState(); });
  server.on("/api/modem-led", HTTP_POST, []()
            {
    String v = server.arg("led");
    if (v.length() != 1 || v[0] < '0' || v[0] >= '0' + MLED_COUNT) {
      server.send(400, "text/plain", "ERROR: led must be 0-" + String(MLED_COUNT - 1));
      return;
    }
    if (!modemFwLights) {
      server.send(409, "text/plain", "ERROR: this needs modem firmware 1.6.2 or newer");
      return;
    }
    modemSetLed(v[0] - '0');
    sendModemLedState(); });

  // TX level (deviation), live: saved, and sent to the modem by the modem task between transmissions
  server.on("/api/tx-level", HTTP_GET, []() { sendTxLevelState(); });
  server.on("/api/tx-level", HTTP_POST, []()
            {
    int level = parseTxLevel(server.arg("level"));
    if (level < 0) {
      server.send(400, "text/plain", "ERROR: TX level must be 1-255");
      return;
    }
    modemSetTxLevel(level);
    sendTxLevelState(); });

  server.on("/api/save-rf-settings", HTTP_POST, []()
            {
    if (!server.hasArg("rxfreq") || !server.hasArg("txfreq") || !server.hasArg("colorcode") || !server.hasArg("rfpower")) {
      server.send(400, "text/plain", "ERROR: Missing parameters");
      return;
    }

    uint32_t rxFreq = server.arg("rxfreq").toInt();
    uint32_t txFreq = server.arg("txfreq").toInt();
    uint8_t colorCode = server.arg("colorcode").toInt();
    uint8_t rfPower = server.arg("rfpower").toInt();

    if (rxFreq < 10000000 || rxFreq > 2000000000) {
      server.send(400, "text/plain", "ERROR: RX Frequency out of range");
      return;
    }

    if (txFreq < 10000000 || txFreq > 2000000000) {
      server.send(400, "text/plain", "ERROR: TX Frequency out of range");
      return;
    }

    if (colorCode > 15) {
      server.send(400, "text/plain", "ERROR: Color Code must be 0-15");
      return;
    }

    // Frequency correction (optional, Hz)
    long rxOffset = server.hasArg("rxoffset") ? server.arg("rxoffset").toInt() : mmdvmRxOffset;
    long txOffset = server.hasArg("txoffset") ? server.arg("txoffset").toInt() : mmdvmTxOffset;
    if (rxOffset < -100000 || rxOffset > 100000 || txOffset < -100000 || txOffset > 100000) {
      server.send(400, "text/plain", "ERROR: Frequency correction must be -100000..100000 Hz");
      return;
    }

    // TX time limit for calls from the radio (optional, s, 0 = off) - from fernandofatech's CE fork
    long tot = server.hasArg("tot") ? server.arg("tot").toInt() : rfTotSeconds;
    if (tot < 0 || tot > 3600) {
      server.send(400, "text/plain", "ERROR: TX time limit must be 0-3600 s");
      return;
    }

    // TX level (optional, 1-255, 128 = normal deviation)
    int txLevel = server.hasArg("txlevel") ? parseTxLevel(server.arg("txlevel")) : mmdvmTxLevel;
    if (txLevel < 0) {
      server.send(400, "text/plain", "ERROR: TX level must be 1-255");
      return;
    }
    rfTotSeconds = tot;
    mmdvmTxLevel = txLevel;

    dmrRxFreq = rxFreq;
    dmrTxFreq = txFreq;
    dmrColorCode = colorCode;
    dmrRfPower = rfPower;
    mmdvmRxOffset = rxOffset;
    mmdvmTxOffset = txOffset;
    saveSettings();

    addLogMessage("[Settings] RF settings updated: RX=" + String(dmrRxFreq) + " TX=" + String(dmrTxFreq) + " CC=" + String(dmrColorCode) + " Power=" + String(dmrRfPower) +
                  " RXcorr=" + String(mmdvmRxOffset) + " TXcorr=" + String(mmdvmTxOffset) + " TOT=" + String(rfTotSeconds) +
                  " TXlevel=" + String(mmdvmTxLevel));
    server.send(200, "text/plain", "RF settings saved: RX=" + String(rxFreq) + " Hz, TX=" + String(txFreq) + " Hz, CC=" + String(colorCode) + ", Power=" + String(rfPower)); });

  server.on("/api/reset-rf-settings", HTTP_POST, []()
            {
    dmrRxFreq = DMR_RX_FREQ;
    dmrTxFreq = DMR_TX_FREQ;
    dmrColorCode = DMR_COLOR_CODE;
    dmrRfPower = DMR_RF_POWER;
    mmdvmRxOffset = MMDVM_RX_FREQ_OFFSET;
    mmdvmTxOffset = MMDVM_TX_FREQ_OFFSET;
    rfTotSeconds = 180;
    mmdvmTxLevel = MMDVM_TX_LEVEL;
    saveSettings();

    addLogMessage("[Settings] RF settings reset to defaults");
    server.send(200, "text/plain", "RF settings reset to defaults"); });

  server.on("/api/save-cwid-settings", HTTP_POST, []()
            {
    if (!server.hasArg("enabled") || !server.hasArg("interval")) {
      server.send(400, "text/plain", "ERROR: Missing parameters");
      return;
    }

    int interval = server.arg("interval").toInt();

    if (interval < 1 || interval > 60) {
      server.send(400, "text/plain", "ERROR: Interval must be 1-60 minutes");
      return;
    }

    cwidEnabled     = server.arg("enabled") == "1";
    cwidIntervalMin = (uint8_t)interval;
    if (server.hasArg("boot")) cwidAtBoot = server.arg("boot") == "1";
    saveSettings();

    addLogMessage("[Settings] CW ID settings updated: enabled=" + String(cwidEnabled) +
                  " callsign=" + userCallsign + " interval=" + String(cwidIntervalMin) + "min" +
                  " at_startup=" + String(cwidAtBoot));
    server.send(200, "text/plain", "CW ID settings saved"); });

  server.on("/api/reset-cwid-settings", HTTP_POST, []()
            {
    cwidEnabled     = false;
    cwidIntervalMin = CWID_INTERVAL_MIN;
    cwidAtBoot      = CWID_AT_BOOT;
    saveSettings();

    addLogMessage("[Settings] CW ID settings reset to defaults");
    server.send(200, "text/plain", "CW ID settings reset to defaults"); });

  server.on("/api/test-cwid", HTTP_POST, []()
            {
    cwidTestRequested = true;
    addLogMessage("[Settings] CW ID test requested: " + userCallsign);
    server.send(200, "text/plain", "CW ID test queued: " + userCallsign); });
}
