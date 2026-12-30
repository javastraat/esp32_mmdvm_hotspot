/*
 * ESP32 MMDVM Hotspot
 * Copyright (c) 2025-2026 PD2EMC and PD8JO
 *
 * Amateur Radio Non-Commercial License: free for licensed radio amateurs,
 * no commercial use without the written consent of the authors.
 * See LICENSE in the project root:
 * https://github.com/javastraat/esp32_mmdvm_hotspot
 */

// buzzer.ino — Non-blocking LEDC buzzer engine and boot chime.
// State globals (buzzerQFreq/Duration/Duty/Pending, buzzerEndMs, buzzerBoot*,
// buzzerPocsag*, buzzerClick*) declared in ulanzi-espnow.ino.

static uint8_t buzzerVolToDuty(uint8_t vol) {
  uint8_t d = (uint8_t)map(vol, 0, 255, 0, 100);
  return (d < 1) ? 1 : d;
}

// Queue a tone — safe to call from any context (incl. ESP-NOW callback)
static void buzzerPlay(uint16_t freq, uint16_t durationMs, uint8_t duty) {
  if (duty == 0) return;
  buzzerQFreq     = freq;
  buzzerQDuration = durationMs;
  buzzerQDuty     = duty;
  buzzerQPending  = true;
}

static void buzzerBeep() {
  if (!buzzerPocsagEnabled) return;
  buzzerPlay(BUZZER_FREQ_BEEP, BUZZER_DUR_BEEP_MS, buzzerVolToDuty(buzzerPocsagVolume));
}

static void buzzerClick() {
  if (!buzzerClickEnabled) return;
  buzzerPlay(BUZZER_FREQ_CLICK, BUZZER_DUR_CLICK_MS, buzzerVolToDuty(buzzerClickVolume));
}

static void loopBuzzer() {
  if (buzzerQPending) {
    buzzerQPending = false;
    ledcChangeFrequency(BUZZER_PIN, buzzerQFreq, BUZZER_LEDC_RES);
    ledcWrite(BUZZER_PIN, buzzerQDuty);
    buzzerEndMs = millis() + buzzerQDuration;
  }
  if (buzzerEndMs > 0 && millis() >= buzzerEndMs) {
    ledcWrite(BUZZER_PIN, 0);
    buzzerEndMs = 0;
  }
}

static void setupBuzzer() {
  loadSettings();
  // Apply loaded brightness immediately (before first loopBrightness() tick)
  FastLED.setBrightness(currentBrightness);
  // ledcAttach reconfigures GPIO15 as LEDC output (overrides INPUT_PULLDOWN)
  ledcAttach(BUZZER_PIN, BUZZER_FREQ_BEEP, BUZZER_LEDC_RES);
  ledcWrite(BUZZER_PIN, 0);
  if (buzzerBootEnabled) {
    uint8_t duty = buzzerVolToDuty(buzzerBootVolume);
    ledcWrite(BUZZER_PIN, duty);
    delay(BUZZER_DUR_BEEP_MS);
    ledcWrite(BUZZER_PIN, 0);
  }
}
