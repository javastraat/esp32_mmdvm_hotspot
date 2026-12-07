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
 * system_power.cpp - CPU clock and Wi-Fi power save by activity (see system_power.h)
 */

#include "src/system/system_power.h"
#include "src/system/system_logger.h"
#include "src/mmdvm/mmdvm_dmr.h"
#include <WiFi.h>
#include <esp_wifi.h>

uint8_t powerMode = 1;

static const uint32_t IDLE_AFTER_MS = 20000;
static volatile unsigned long lastActivityMs = 0;
static bool idle = false;
static wifi_ps_type_t currentPs = WIFI_PS_MIN_MODEM;

const char *powerModeName(uint8_t mode)
{
  switch (mode) {
    case 0: return "performance";
    case 2: return "saver";
    default: return "balanced";
  }
}

void powerActivity() { lastActivityMs = millis(); }

bool powerIsIdle() { return idle; }

static void setWifiPs(wifi_ps_type_t ps)
{
  if (ps == currentPs || WiFi.getMode() == WIFI_MODE_NULL) return;
  if (esp_wifi_set_ps(ps) == ESP_OK) currentPs = ps;
}

static void apply(bool nowIdle)
{
  idle = nowIdle;
  // 80 MHz is the lowest clock that keeps Wi-Fi running; the APB bus stays at 80 MHz, so the
  // modem UART and the display bus timings do not change.
  uint32_t mhz = (powerMode == 0 || !idle) ? 240 : 80;
  if (getCpuFrequencyMhz() != mhz) setCpuFrequencyMhz(mhz);
  // Access point mode (setup) never sleeps: phones drop a sleepy AP
  if (WiFi.getMode() & WIFI_MODE_AP) { setWifiPs(WIFI_PS_NONE); return; }
  if (powerMode == 0) setWifiPs(WIFI_PS_NONE);
  else if (powerMode == 2 && idle) setWifiPs(WIFI_PS_MAX_MODEM);
  else setWifiPs(WIFI_PS_MIN_MODEM);
}

void initPower()
{
  lastActivityMs = millis();
  apply(false);
  addLogMessage(String("[Power] Profile: ") + powerModeName(powerMode));
}

void powerTick()
{
  static unsigned long lastCheck = 0;
  unsigned long now = millis();
  if (now - lastCheck < 250) return;
  lastCheck = now;
  // Radio or network traffic counts as activity
  if (dmrTxActive || dmrRfRxActive || (dmrLastNetRxMs && now - dmrLastNetRxMs < 3000) ||
      (dmrLastNetTxMs && now - dmrLastNetTxMs < 3000))
    lastActivityMs = now;
  bool nowIdle = now - lastActivityMs > IDLE_AFTER_MS;
  static uint8_t appliedMode = 255;
  if (nowIdle != idle || appliedMode != powerMode) {
    appliedMode = powerMode;
    apply(nowIdle);
  }
}
