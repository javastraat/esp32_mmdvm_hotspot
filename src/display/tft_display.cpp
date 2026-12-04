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
 * tft_display.cpp - Colour TFT display task (see tft_display.h)
 *
 * Panel initialisation sequence for the T-Display-S3 (ST7789, 170x320) from LilyGO's official
 * T-Display-S3 repository (https://github.com/Xinyuan-LilyGO/T-Display-S3), Copyright (c) LilyGO,
 * MIT license. Library: GFX Library for Arduino (Arduino_GFX), BSD license.
 */

#include "src/display/tft_display.h"

#if BOARD_HAS_TFT

#include <Arduino_GFX_Library.h>
#include <WiFi.h>
#include <Preferences.h>
#include <time.h>
#include "src/system/system_logger.h"
#include "src/system/system_origin.h"

extern String userCallsign;
extern String firmwareVersion;
extern String dmrServer;
extern String hotspotLocation;
extern bool modeDmrEnabled, modeDstarEnabled, modeYsfEnabled;
extern bool modeP25Enabled, modeNxdnEnabled, modePocsagEnabled;
extern bool dapnetEnabled, mqttEnabled;
extern volatile bool dmrLoggedIn;
extern volatile bool cwidTestRequested;
extern Preferences preferences;

// ---------------------------------------------------------------------------------------------
// Panel init (LilyGO T-Display-S3, TFT_eSPI INIT_SEQUENCE_3), verified on hardware 2026-12-04
// ---------------------------------------------------------------------------------------------
static const uint8_t TDISPLAY_S3_INIT[] = {
    BEGIN_WRITE, WRITE_COMMAND_8, 0x11, END_WRITE,           // SLPOUT
    DELAY, 120,
    BEGIN_WRITE,
    WRITE_COMMAND_8, 0x13,                                     // NORON
    WRITE_C8_D8, 0x36, 0x00,                                   // MADCTL
    WRITE_C8_D8, 0x3A, 0x55,                                   // COLMOD RGB565
    END_WRITE,
    DELAY, 10,
    BEGIN_WRITE,
    WRITE_C8_BYTES, 0xB2, 5, 0x0B, 0x0B, 0x00, 0x33, 0x33,    // PORCTRL
    WRITE_C8_D8, 0xB7, 0x75,                                   // GCTRL
    WRITE_C8_D8, 0xBB, 0x28,                                   // VCOMS
    WRITE_C8_D8, 0xC0, 0x2C,                                   // LCMCTRL
    WRITE_C8_D8, 0xC2, 0x01,                                   // VDVVRHEN
    WRITE_C8_D8, 0xC3, 0x1F,                                   // VRHS
    WRITE_C8_D8, 0xC6, 0x13,                                   // FRCTRL2
    WRITE_C8_D8, 0xD0, 0xA7,                                   // PWCTRL1
    WRITE_C8_D16, 0xD0, 0xA4, 0xA1,                            // PWCTRL1
    WRITE_C8_D8, 0xD6, 0xA1,
    WRITE_C8_BYTES, 0xE0, 14,                                  // PVGAMCTRL
    0xF0, 0x05, 0x0A, 0x06, 0x06, 0x03, 0x2B, 0x32, 0x43, 0x36, 0x11, 0x10, 0x2B, 0x32,
    WRITE_C8_BYTES, 0xE1, 14,                                  // NVGAMCTRL
    0xF0, 0x08, 0x0C, 0x0B, 0x09, 0x24, 0x2B, 0x22, 0x43, 0x38, 0x15, 0x16, 0x2F, 0x37,
    END_WRITE,
    DELAY, 120,
    BEGIN_WRITE, WRITE_COMMAND_8, 0x29, END_WRITE,           // DISPON
    DELAY, 120,
};

static Arduino_DataBus *bus    = nullptr;
static Arduino_GFX     *panel  = nullptr;
static Arduino_Canvas  *canvas = nullptr;   // framebuffer in PSRAM; all drawing goes here
static Arduino_GFX     *g      = nullptr;   // = canvas, or panel if the canvas could not be made

// Colours (RGB565), same palette as the sample call screen
static const uint16_t C_BG     = RGB565(8, 20, 30);
static const uint16_t C_BAR    = RGB565(18, 45, 60);
static const uint16_t C_HEADER = RGB565(170, 30, 35);
static const uint16_t C_GREEN  = RGB565(110, 230, 150);
static const uint16_t C_ORANGE = RGB565(255, 190, 60);
static const uint16_t C_MUTED  = RGB565(170, 185, 195);
static const uint16_t C_DIM    = RGB565(80, 95, 105);

// Backlight brightness steps (same idea as the OLED contrast steps: full, mid, dim, off)
static const uint8_t BRIGHTNESS_STEPS[] = {255, 102, 26, 0};
static int brightnessStep = 0;

static void setBacklight(uint8_t level) {
  if (BOARD.tftBacklightPin >= 0) ledcWrite(BOARD.tftBacklightPin, level);
}

static void flush() {
  if (canvas) canvas->flush();
}

static void centerText(const String &text, int16_t y, uint8_t size, uint16_t colour) {
  g->setTextSize(size);
  g->setTextColor(colour);
  int16_t x = (g->width() - (int16_t)text.length() * 6 * size) / 2;
  g->setCursor(x < 0 ? 0 : x, y);
  g->print(text);
}

static int batteryPercent(float volts) {
  return constrain((int)((volts - 3.3f) / (4.2f - 3.3f) * 100.0f), 0, 100);
}

static float batteryVolts() {
  if (BOARD.batteryPin < 0) return 0;
  return analogReadMilliVolts(BOARD.batteryPin) * 2 / 1000.0f;   // 1:2 divider on the board
}

// Battery or USB indicator, right-aligned at (rightX, y), text size 1
static void drawBattery(int16_t rightX, int16_t y) {
  if (!BOARD.hasBattery) return;
  float v = batteryVolts();
  String txt = (v > 4.3f) ? String("USB") : String(batteryPercent(v)) + "%";
  int pct = batteryPercent(v);
  uint16_t colour = (v > 4.3f || pct > 30) ? C_GREEN : (pct > 10 ? C_ORANGE : RGB565_RED);
  g->setTextSize(1);
  g->setTextColor(colour);
  g->setCursor(rightX - (int16_t)txt.length() * 6, y);
  g->print(txt);
}

// --------------------------------- Buttons (polled every 20 ms) --------------------------------

struct Button {
  int pin;
  bool down = false;
  unsigned long downSince = 0;
  bool longFired = false;
};
static Button button1, button2;
static const unsigned long LONG_PRESS_MS = 1000;

// Returns 0 = nothing, 1 = short press (on release), 2 = long press (once, while held)
static int pollButton(Button &b) {
  if (b.pin < 0) return 0;
  bool pressed = digitalRead(b.pin) == LOW;
  unsigned long now = millis();
  if (pressed && !b.down) {
    b.down = true; b.downSince = now; b.longFired = false;
  } else if (pressed && b.down && !b.longFired && now - b.downSince >= LONG_PRESS_MS) {
    b.longFired = true;
    return 2;
  } else if (!pressed && b.down) {
    b.down = false;
    if (!b.longFired && now - b.downSince >= 30) return 1;   // 30 ms debounce
  }
  return 0;
}

// --------------------------------------- Screens -----------------------------------------------

static void drawBootScreen(const char *line) {
  g->fillScreen(C_BG);
  centerText("ESP32 MMDVM Hotspot", 30, 2, RGB565_WHITE);
  centerText("PD2EMC & PD8JO", 62, 2, C_ORANGE);
  centerText(firmwareVersion, 100, 1, C_MUTED);
  centerText(String(BOARD.name), 116, 1, C_MUTED);
  centerText(line, 146, 1, C_DIM);
  flush();
}

static void drawRecoveryScreen(const char *l1, const char *l2, const char *l3) {
  g->fillScreen(RGB565(60, 0, 0));
  centerText("=== RECOVERY ===", 20, 2, RGB565_WHITE);
  centerText(l1, 70, 2, RGB565_WHITE);
  centerText(l2, 110, 1, C_ORANGE);
  centerText(l3, 130, 1, C_MUTED);
  flush();
}

// Boot screen (4 s). Three presses of button 1 → confirmation → three presses → clear settings.
// Same behaviour as the OLED boot logo.
static void bootScreenWithRecovery() {
  const int PRESSES = 3;
  const unsigned long SHOW_MS = 4000, CONFIRM_MS = 5000;
  drawBootScreen("Press 3x for recovery");
  int presses = 0;
  unsigned long start = millis();
  while (millis() - start < SHOW_MS) {
    if (pollButton(button1) == 1 && ++presses >= PRESSES) {
      addLogMessage("[TFT] Recovery: triple-press detected, asking for confirm");
      drawRecoveryScreen("Reset all settings?", "Press 3x to confirm", "Wait to cancel");
      int confirms = 0;
      unsigned long cstart = millis();
      while (millis() - cstart < CONFIRM_MS) {
        if (pollButton(button1) == 1 && ++confirms >= PRESSES) {
          addLogMessage("[TFT] Recovery: confirmed - clearing NVS and rebooting");
          drawRecoveryScreen("Clearing NVS...", "Rebooting...", "");
          preferences.begin("mmdvm", false);
          preferences.clear();
          preferences.end();
          delay(1500);
          setBacklight(0);
          ESP.restart();
        }
        vTaskDelay(pdMS_TO_TICKS(20));
      }
      addLogMessage("[TFT] Recovery: confirm timed out, continuing normal boot");
      drawBootScreen("");
      presses = 0;
      start = millis();
    }
    vTaskDelay(pdMS_TO_TICKS(20));
  }
}

static void drawHeader(const String &title) {
  g->fillRect(0, 0, g->width(), 20, C_HEADER);
  g->setTextColor(RGB565_WHITE);
  g->setTextSize(2);
  g->setCursor(6, 3);
  g->print(title);
  // Time (from NTP) right
  struct tm t;
  if (getLocalTime(&t, 0)) {
    char buf[6];
    snprintf(buf, sizeof(buf), "%02d:%02d", t.tm_hour, t.tm_min);
    g->setCursor(g->width() - 5 * 12 - 6, 3);
    g->print(buf);
  }
}

static void drawFooter() {
  g->setTextSize(1);
  g->setTextColor(C_DIM);
  g->setCursor(6, g->height() - 11);
  g->print(firmwareVersion);
  drawBattery(g->width() - 6, g->height() - 11);
}

static void drawModeChip(int16_t &x, int16_t y, const char *name, bool on) {
  int16_t w = (int16_t)strlen(name) * 6 + 10;
  g->fillRoundRect(x, y, w, 14, 3, on ? RGB565(20, 70, 45) : C_BAR);
  g->setTextSize(1);
  g->setTextColor(on ? C_GREEN : C_DIM);
  g->setCursor(x + 5, y + 4);
  g->print(name);
  x += w + 4;
}

// Page 1: status
static void drawStatusPage() {
  g->fillScreen(C_BG);
  String title = userCallsign.length() ? userCallsign : String("NOCALL");
  drawHeader(title);

  // DMR network
  g->setTextSize(1);
  g->setTextColor(C_MUTED);
  g->setCursor(6, 28);
  g->print("DMR NETWORK");
  g->setTextSize(2);
  g->setCursor(6, 40);
  if (!modeDmrEnabled) {
    g->setTextColor(C_DIM);
    g->print("DMR off");
  } else if (dmrLoggedIn) {
    g->setTextColor(C_GREEN);
    g->print("CONNECTED");
  } else {
    g->setTextColor(C_ORANGE);
    g->print("connecting...");
  }
  g->setTextSize(1);
  g->setTextColor(C_MUTED);
  g->setCursor(6, 60);
  g->print(dmrServer.substring(0, 50));

  // Modes
  int16_t x = 6;
  drawModeChip(x, 76, "DMR", modeDmrEnabled);
  drawModeChip(x, 76, "POCSAG", modePocsagEnabled);
  drawModeChip(x, 76, "DAPNET", dapnetEnabled);
  drawModeChip(x, 76, "YSF", modeYsfEnabled);
  drawModeChip(x, 76, "D-STAR", modeDstarEnabled);
  drawModeChip(x, 76, "MQTT", mqttEnabled);

  // WiFi
  g->setTextSize(1);
  g->setTextColor(C_MUTED);
  g->setCursor(6, 100);
  if (WiFi.status() == WL_CONNECTED) {
    g->print("WiFi " + WiFi.SSID() + "  " + String(WiFi.RSSI()) + " dBm");
    g->setTextSize(2);
    g->setTextColor(RGB565_WHITE);
    g->setCursor(6, 114);
    g->print(WiFi.localIP().toString());
  } else {
    g->print("WiFi not connected");
    g->setTextSize(2);
    g->setTextColor(C_ORANGE);
    g->setCursor(6, 114);
    g->print("AP: " + WiFi.softAPIP().toString());
  }
  if (hotspotLocation.length()) {
    g->setTextSize(1);
    g->setTextColor(C_DIM);
    g->setCursor(6, 138);
    g->print(hotspotLocation.substring(0, 50));
  }
  drawFooter();
  flush();
}

// Page 2: system
static void drawSystemPage() {
  g->fillScreen(C_BG);
  drawHeader("SYSTEM");
  unsigned long up = millis() / 1000;
  char upBuf[24];
  snprintf(upBuf, sizeof(upBuf), "%lud %02lu:%02lu:%02lu", up / 86400, (up / 3600) % 24, (up / 60) % 60, up % 60);

  struct Row { const char *label; String value; };
  Row rows[] = {
    {"Board",    String(BOARD.name)},
    {"Uptime",   String(upBuf)},
    {"Heap",     String(ESP.getFreeHeap() / 1024) + " KB free (min " + String(ESP.getMinFreeHeap() / 1024) + " KB)"},
    {"PSRAM",    String(ESP.getFreePsram() / 1024) + " KB free"},
    {"CPU temp", String(temperatureRead(), 1) + " C"},
    {"MAC",      WiFi.macAddress()},
    {"Battery",  BOARD.hasBattery ? String(batteryVolts(), 2) + " V" : String("-")},
  };
  int16_t y = 28;
  for (const Row &r : rows) {
    g->setTextSize(1);
    g->setTextColor(C_MUTED);
    g->setCursor(6, y);
    g->print(r.label);
    g->setTextColor(RGB565_WHITE);
    g->setCursor(72, y);
    g->print(r.value);
    y += 16;
  }
  drawFooter();
  flush();
}

// ------------------------------------------ Task -----------------------------------------------

static const int PAGE_COUNT = 2;
static int page = 0;

static void drawPage() {
  if (BRIGHTNESS_STEPS[brightnessStep] == 0) return;   // display off: no need to draw
  switch (page) {
    case 0:  drawStatusPage(); break;
    default: drawSystemPage(); break;
  }
}

static void tftTask(void *) {
  addLogMessage("[TFT Task] Started (" + String(BOARD.name) + ")");

  if (BOARD.tftPowerPin >= 0) {
    pinMode(BOARD.tftPowerPin, OUTPUT);
    digitalWrite(BOARD.tftPowerPin, HIGH);
  }
  button1.pin = BOARD.buttonPin;
  button2.pin = BOARD.button2Pin;
  if (button1.pin >= 0) pinMode(button1.pin, INPUT_PULLUP);
  if (button2.pin >= 0) pinMode(button2.pin, INPUT_PULLUP);

  const int *d = BOARD.tftDataPins;
  bus = new Arduino_ESP32LCD8(BOARD.tftDcPin, BOARD.tftCsPin, BOARD.tftWrPin, BOARD.tftRdPin,
                              d[0], d[1], d[2], d[3], d[4], d[5], d[6], d[7]);
  panel = new Arduino_ST7789(bus, BOARD.tftRstPin, BOARD.tftRotation, true /* IPS */,
                             BOARD.tftWidth, BOARD.tftHeight,
                             BOARD.tftColOffset, 0, BOARD.tftColOffset, 0,
                             TDISPLAY_S3_INIT, sizeof(TDISPLAY_S3_INIT));
  if (!panel->begin()) {
    addLogMessage("[TFT Task] Display init FAILED");
    vTaskDelete(nullptr);
    return;
  }
  canvas = new Arduino_Canvas(panel->width(), panel->height(), panel);
  if (canvas->begin(GFX_SKIP_OUTPUT_BEGIN)) {
    g = canvas;
  } else {
    addLogMessage("[TFT Task] Framebuffer allocation failed, drawing directly (may flicker)");
    delete canvas;
    canvas = nullptr;
    g = panel;
  }

  if (BOARD.tftBacklightPin >= 0) {
    ledcAttach(BOARD.tftBacklightPin, 5000, 8);
    setBacklight(BRIGHTNESS_STEPS[brightnessStep]);
  }
  addLogMessage("[TFT Task] Display ready " + String(panel->width()) + "x" + String(panel->height()));

  bootScreenWithRecovery();

  unsigned long lastDraw = 0;
  drawPage();
  for (;;) {
    int b1 = pollButton(button1);
    if (b1 == 1) {                                    // short: brightness full → mid → dim → off
      brightnessStep = (brightnessStep + 1) % (int)sizeof(BRIGHTNESS_STEPS);
      setBacklight(BRIGHTNESS_STEPS[brightnessStep]);
      addLogMessage("[TFT Task] Backlight " + String(BRIGHTNESS_STEPS[brightnessStep]));
      drawPage();
    } else if (b1 == 2) {                             // long: CW ID (same as the OLED button)
      cwidTestRequested = true;
      addLogMessage("[TFT Task] CW ID triggered by button hold");
    }
    if (pollButton(button2) == 1) {                   // next screen
      page = (page + 1) % PAGE_COUNT;
      drawPage();
      lastDraw = millis();
    }
    if (millis() - lastDraw > 1000) {
      drawPage();
      lastDraw = millis();
    }
    vTaskDelay(pdMS_TO_TICKS(20));
  }
}

void initTftTask() {
  if (xTaskCreatePinnedToCore(tftTask, "TFT Task", 6144, nullptr, 1, nullptr, 1) != pdPASS)
    addLogMessage("[TFT] Task creation FAILED");
}

#endif // BOARD_HAS_TFT
