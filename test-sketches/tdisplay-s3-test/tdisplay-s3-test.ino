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
 * tdisplay-s3-test.ino - Screen test for the LilyGO T-Display-S3
 *
 * Standalone test, not part of the hotspot firmware. Checks the display pins, the
 * ST7789 init sequence, colours, offsets, the two buttons and the battery voltage
 * before TFT support is built into the firmware.
 *
 * Pins and display init sequence are taken from LilyGO's official T-Display-S3
 * repository: https://github.com/Xinyuan-LilyGO/T-Display-S3
 * (examples/factory/pin_config.h, TFT_eSPI ST7789_Init.h INIT_SEQUENCE_3)
 * Copyright (c) LilyGO, MIT License.
 *
 * Library : GFX Library for Arduino (Arduino_GFX) 1.6.x
 * Board   : ESP32S3 Dev Module, Flash 16MB, PSRAM OPI, USB CDC On Boot: Enabled
 *
 * Pages change every 5 seconds, or press button 14 for the next page.
 */

#include <Arduino_GFX_Library.h>

// ---- LilyGO T-Display-S3 pins (pin_config.h) ----
#define PIN_POWER_ON  15   // display power, must be HIGH (on battery)
#define PIN_LCD_BL    38   // backlight
#define PIN_LCD_RES    5
#define PIN_LCD_CS     6
#define PIN_LCD_DC     7
#define PIN_LCD_WR     8
#define PIN_LCD_RD     9
#define PIN_LCD_D0    39
#define PIN_LCD_D1    40
#define PIN_LCD_D2    41
#define PIN_LCD_D3    42
#define PIN_LCD_D4    45
#define PIN_LCD_D5    46
#define PIN_LCD_D6    47
#define PIN_LCD_D7    48
#define PIN_BUTTON_1   0
#define PIN_BUTTON_2  14
#define PIN_BAT_VOLT   4

// ---- ST7789 init sequence for the T-Display-S3 panel (LilyGO, INIT_SEQUENCE_3) ----
static const uint8_t tdisplay_s3_init[] = {
    BEGIN_WRITE,
    WRITE_COMMAND_8, 0x11,            // SLPOUT
    END_WRITE,
    DELAY, 120,

    BEGIN_WRITE,
    WRITE_COMMAND_8, 0x13,            // NORON
    WRITE_C8_D8, 0x36, 0x00,          // MADCTL (rotation is set later)
    WRITE_C8_D8, 0x3A, 0x55,          // COLMOD: 16-bit RGB565
    END_WRITE,
    DELAY, 10,

    BEGIN_WRITE,
    WRITE_C8_BYTES, 0xB2, 5, 0x0B, 0x0B, 0x00, 0x33, 0x33,   // PORCTRL
    WRITE_C8_D8, 0xB7, 0x75,          // GCTRL
    WRITE_C8_D8, 0xBB, 0x28,          // VCOMS
    WRITE_C8_D8, 0xC0, 0x2C,          // LCMCTRL
    WRITE_C8_D8, 0xC2, 0x01,          // VDVVRHEN
    WRITE_C8_D8, 0xC3, 0x1F,          // VRHS
    WRITE_C8_D8, 0xC6, 0x13,          // FRCTRL2
    WRITE_C8_D8, 0xD0, 0xA7,          // PWCTRL1
    WRITE_C8_D16, 0xD0, 0xA4, 0xA1,   // PWCTRL1
    WRITE_C8_D8, 0xD6, 0xA1,
    WRITE_C8_BYTES, 0xE0, 14,         // PVGAMCTRL
    0xF0, 0x05, 0x0A, 0x06, 0x06, 0x03, 0x2B, 0x32, 0x43, 0x36, 0x11, 0x10, 0x2B, 0x32,
    WRITE_C8_BYTES, 0xE1, 14,         // NVGAMCTRL
    0xF0, 0x08, 0x0C, 0x0B, 0x09, 0x24, 0x2B, 0x22, 0x43, 0x38, 0x15, 0x16, 0x2F, 0x37,
    END_WRITE,
    DELAY, 120,

    BEGIN_WRITE,
    WRITE_COMMAND_8, 0x29,            // DISPON
    END_WRITE,
    DELAY, 120,
};

// 8-bit parallel bus + ST7789, 170x320, IPS (inverted), 35 px column offset, landscape
Arduino_DataBus *bus = new Arduino_ESP32LCD8(
    PIN_LCD_DC, PIN_LCD_CS, PIN_LCD_WR, PIN_LCD_RD,
    PIN_LCD_D0, PIN_LCD_D1, PIN_LCD_D2, PIN_LCD_D3,
    PIN_LCD_D4, PIN_LCD_D5, PIN_LCD_D6, PIN_LCD_D7);

Arduino_GFX *gfx = new Arduino_ST7789(
    bus, PIN_LCD_RES, 1 /* rotation: landscape */, true /* IPS */,
    170 /* width */, 320 /* height */,
    35, 0, 35, 0 /* column/row offsets */,
    tdisplay_s3_init, sizeof(tdisplay_s3_init));

static const int PAGE_COUNT = 3;
static const unsigned long PAGE_MS = 5000;
static int page = -1;
static unsigned long pageStart = 0;
static bool lastButton2 = false;

static float batteryVolts() {
  // Voltage divider 1:2 on the board
  return analogReadMilliVolts(PIN_BAT_VOLT) * 2 / 1000.0f;
}

static void drawFooter() {
  const int16_t y = gfx->height() - 14;
  bool b1 = digitalRead(PIN_BUTTON_1) == LOW;
  bool b2 = digitalRead(PIN_BUTTON_2) == LOW;
  gfx->fillRect(0, y, gfx->width(), 14, RGB565_BLACK);
  gfx->setTextSize(1);
  gfx->setCursor(4, y + 3);
  gfx->setTextColor(b1 ? RGB565_GREEN : RGB565_DARKGREY);
  gfx->print(b1 ? "BTN0:ON " : "BTN0:off");
  gfx->setCursor(70, y + 3);
  gfx->setTextColor(b2 ? RGB565_GREEN : RGB565_DARKGREY);
  gfx->print(b2 ? "BTN14:ON " : "BTN14:off");
  gfx->setCursor(150, y + 3);
  gfx->setTextColor(RGB565_WHITE);
  gfx->printf("Bat: %.2f V", batteryVolts());
  gfx->setCursor(250, y + 3);
  gfx->printf("page %d/%d", page + 1, PAGE_COUNT);
}

// Page 1: colour bars. Expect left to right: red, green, blue, white, black, yellow, cyan, magenta.
static void drawColourBars() {
  const uint16_t colours[] = {RGB565_RED, RGB565_GREEN, RGB565_BLUE, RGB565_WHITE,
                              RGB565_BLACK, RGB565_YELLOW, RGB565_CYAN, RGB565_MAGENTA};
  const int n = sizeof(colours) / sizeof(colours[0]);
  const int16_t w = gfx->width() / n;
  const int16_t h = gfx->height() - 14;
  for (int i = 0; i < n; i++)
    gfx->fillRect(i * w, 0, w, h, colours[i]);
  gfx->setTextSize(1);
  gfx->setTextColor(RGB565_WHITE, RGB565_BLACK);
  gfx->setCursor(4, 4);
  gfx->print("R G B W K Y C M");
}

// Page 2: frame on the outer pixels (all four edges must be visible) + credits.
static void drawFrameAndText() {
  gfx->fillScreen(RGB565_BLACK);
  gfx->drawRect(0, 0, gfx->width(), gfx->height(), RGB565_RED);
  gfx->drawRect(2, 2, gfx->width() - 4, gfx->height() - 4, RGB565_GREEN);
  gfx->setTextColor(RGB565_WHITE);
  gfx->setTextSize(2);
  gfx->setCursor(20, 20);
  gfx->print("ESP32 MMDVM Hotspot");
  gfx->setTextColor(RGB565_YELLOW);
  gfx->setCursor(20, 50);
  gfx->print("PD2EMC & PD8JO");
  gfx->setTextColor(RGB565_CYAN);
  gfx->setTextSize(1);
  gfx->setCursor(20, 85);
  gfx->print("T-Display-S3 screen test");
  gfx->setCursor(20, 100);
  gfx->printf("%d x %d, red/green frame = outer edge", gfx->width(), gfx->height());
}

// Page 3: preview of a colour call screen (example data).
static void drawCallScreen() {
  gfx->fillScreen(RGB565_NAVY);
  gfx->fillRect(0, 0, gfx->width(), 22, RGB565_BLACK);
  gfx->setTextSize(1);
  gfx->setTextColor(RGB565_CYAN);
  gfx->setCursor(6, 7);
  gfx->print("DMR  TS2  TG 204  RX");
  gfx->setTextColor(RGB565_YELLOW);
  gfx->setTextSize(5);
  gfx->setCursor(10, 32);
  gfx->print("PD2EMC");
  gfx->setTextSize(2);
  gfx->setTextColor(RGB565_WHITE);
  gfx->setCursor(12, 88);
  gfx->print("Albert");
  gfx->setTextColor(RGB565_MAGENTA);
  gfx->setCursor(12, 112);
  gfx->print("Netherlands");
  gfx->setTextColor(RGB565_GREEN);
  gfx->setCursor(12, 136);
  gfx->print("00:12  BER 0.0%");
}

static void showPage(int p) {
  page = p;
  pageStart = millis();
  switch (page) {
    case 0: drawColourBars(); break;
    case 1: drawFrameAndText(); break;
    default: drawCallScreen(); break;
  }
  Serial.printf("[TFT test] page %d\n", page + 1);
}

void setup() {
  // Display power and backlight first
  pinMode(PIN_POWER_ON, OUTPUT);
  digitalWrite(PIN_POWER_ON, HIGH);
  pinMode(PIN_LCD_BL, OUTPUT);
  digitalWrite(PIN_LCD_BL, HIGH);

  pinMode(PIN_BUTTON_1, INPUT_PULLUP);
  pinMode(PIN_BUTTON_2, INPUT_PULLUP);

  Serial.begin(115200);
  delay(300);
  Serial.println("[TFT test] T-Display-S3 screen test - PD2EMC & PD8JO");

  if (!gfx->begin()) {
    Serial.println("[TFT test] gfx->begin() FAILED");
  } else {
    Serial.printf("[TFT test] display OK, %d x %d\n", gfx->width(), gfx->height());
  }
  showPage(0);
}

void loop() {
  bool button2 = digitalRead(PIN_BUTTON_2) == LOW;
  if (button2 && !lastButton2) {
    showPage((page + 1) % PAGE_COUNT);
  } else if (millis() - pageStart > PAGE_MS) {
    showPage((page + 1) % PAGE_COUNT);
  }
  lastButton2 = button2;

  // No footer on page 2: the frame test needs the bottom edge visible
  static unsigned long lastFooter = 0;
  if (page != 1 && millis() - lastFooter > 200) {
    lastFooter = millis();
    drawFooter();
  }

  static unsigned long lastLog = 0;
  if (millis() - lastLog > 2000) {
    lastLog = millis();
    Serial.printf("[TFT test] BTN0=%d BTN14=%d battery=%.2f V\n",
                  digitalRead(PIN_BUTTON_1) == LOW, digitalRead(PIN_BUTTON_2) == LOW, batteryVolts());
  }
  delay(10);
}
