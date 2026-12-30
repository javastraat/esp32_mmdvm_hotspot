/*
 * ESP32 MMDVM Hotspot
 * Copyright (c) 2025-2026 PD2EMC and PD8JO
 *
 * Amateur Radio Non-Commercial License: free for licensed radio amateurs,
 * no commercial use without the written consent of the authors.
 * See LICENSE in the project root:
 * https://github.com/javastraat/esp32_mmdvm_hotspot
 */

// System message/reboot display state
volatile bool rebootPending = false;
volatile bool firmwareReadyMessageActive = false;
/*
 * OLED Display System Module Implementation
 */

#include "src/system/system_oled.h"
#include "src/system/system_logger.h"
#include "src/system/system_webserver.h"
#include "src/system/system_eth.h"
#include "src/system/system_wifi.h"
#include "src/system/system_ntp.h"
#include "src/services/service_mqtt.h"
#include "src/system/system_arduinoota.h"
#include "src/system/sdcard_handlers.h"
#include "src/mmdvm/mmdvm_dmr.h"
#include "src/mmdvm/mmdvm_dapnet.h"
#include <WiFi.h>
#include <LittleFS.h>
#include <esp_heap_caps.h>
#include "src/system/system_modem.h"   // mmdvmReady, modemPresent
#include <Adafruit_SSD1306.h>
#include <Adafruit_SH110X.h>
#include <qrcode.h>                     // set up with phone: Wi-Fi QR code, bundled with the arduino-esp32 framework
#include "src/system/system_quiet.h"
#include "src/system/text_logic.h"     // screenText(): letters the font does not have
#include "src/system/time_mark.h"

// External runtime settings from .ino
extern bool oledSh1106;   // false = SSD1306 (default), true = SH1106 clone module
extern String userCallsign;
extern bool modeDmrEnabled, modeDstarEnabled, modeYsfEnabled;
extern bool modeP25Enabled, modeNxdnEnabled, modePocsagEnabled;
extern bool mqttEnabled;
extern bool ethEnabled;
extern int requestCount;
extern String mqttOledTaskTopic; // MQTT topic for OLED task status updates
extern bool dapnetEnabled;
extern String dapnetServer;
extern bool telegramEnabled;
extern bool wgEnabled;
extern bool wireguardConnected;
extern String wgLocalIp;
extern String mqttBroker;

TaskHandle_t oledTaskHandle = NULL;

// Only the driver `oledSh1106` actually selects gets constructed - both Adafruit_SSD1306 and
// Adafruit_SH1106G allocate their framebuffer in the CONSTRUCTOR, not in begin(), so declaring
// both unconditionally (as this used to) permanently wastes a second ~1 KB buffer on every board
// that compiles this file, whether or not it's ever used. The rest of this file (and a couple of
// external callers) use `display` - an Adafruit_GFX pointer - for every drawing call, so none of
// that code needs to know or care which concrete object is active. The few driver-specific calls
// (begin/clearDisplay/display/getBuffer/raw commands) that aren't part of the Adafruit_GFX
// interface go through the helpers below.
static Adafruit_SSD1306 *oledSsd1306Display = nullptr;
static Adafruit_SH1106G *oledSh1106Display = nullptr;
Adafruit_GFX *display = nullptr;

static bool oledBeginDisplay() {
  if (oledSh1106) {
    oledSh1106Display = new Adafruit_SH1106G(OLED_WIDTH, OLED_HEIGHT, &Wire, -1);
    display = oledSh1106Display;
    return oledSh1106Display->begin(OLED_I2C_ADDRESS, true);
  } else {
    oledSsd1306Display = new Adafruit_SSD1306(OLED_WIDTH, OLED_HEIGHT, &Wire, -1);
    display = oledSsd1306Display;
    return oledSsd1306Display->begin(SSD1306_SWITCHCAPVCC, OLED_I2C_ADDRESS);
  }
}

static void oledClear() { if (oledSh1106Display) oledSh1106Display->clearDisplay(); else if (oledSsd1306Display) oledSsd1306Display->clearDisplay(); }
static void oledShow()  { if (oledSh1106Display) oledSh1106Display->display();      else if (oledSsd1306Display) oledSsd1306Display->display(); }
static bool oledNotifyShowing(bool alarm);   // oledNotify() notice, see below
static bool oledNotifyOverCalls();
static void oledQuietCheck(bool input);      // quiet hours, see below
static bool oledAlarmDismiss();
static void displayNotify();
static unsigned long oledButtonHeldMs();     // set up with phone (button hold), see below
static void oledPhoneSetupStart();
static void displayHoldHint(unsigned long held);
static void displayPhoneSetup();

uint8_t *getOledBuffer() {
  if (oledSh1106Display) return oledSh1106Display->getBuffer();
  if (oledSsd1306Display) return oledSsd1306Display->getBuffer();
  return nullptr;
}

// Identical I2C wire format on both controllers (0x00 control byte + command byte), sent
// directly instead of relying on either library's own command method
void oledSendCommand(uint8_t cmd) {
  Wire.beginTransmission(OLED_I2C_ADDRESS);
  Wire.write((uint8_t)0x00);
  Wire.write(cmd);
  Wire.endTransmission();
}

// OLED display state
volatile bool oledDisplayOn = true;
volatile uint8_t oledContrast = 255; // Dim=64, Mid=128, Full=255
volatile bool buttonPressed = false;
volatile bool buttonLongPressed = false;
volatile bool buttonSetupHold = false;       // held 5 s or more: set up with phone
volatile unsigned long buttonDownTime = 0;
unsigned long lastButtonPress = 0;
const unsigned long BUTTON_DEBOUNCE = 200;   // 200ms debounce
const unsigned long BUTTON_HOLD_MS  = 1000;  // 1s hold = long press (CW ID)
const unsigned long BUTTON_SETUP_MS = 5000;  // 5s hold = set up with phone (setup access point)

// DMR call and POCSAG data live in src/system/system_activity.* (shared with the web interface)

void drawDmrTxUserInfo(const DmrCallInfo& call) {
  oledClear();
  display->setTextColor(SSD1306_WHITE);

  // Callsign extra big, centered, near top
  // Fall back to DMR ID at size 2 while async lookup is still pending
  int16_t x1, y1; uint16_t w, h;
  if (call.callsign.length() > 0) {
    display->setTextSize(3);
    display->getTextBounds(call.callsign, 0, 0, &x1, &y1, &w, &h);
    display->setCursor((OLED_WIDTH - w) / 2, 2);
    display->print(call.callsign);
  } else {
    display->setTextSize(2);
    display->getTextBounds(call.id, 0, 0, &x1, &y1, &w, &h);
    display->setCursor((OLED_WIDTH - w) / 2, 8);
    display->print(call.id);
  }

  // Name, big, centered, moved down 5 pixels
  display->setTextSize(2);
  String nameOnly = screenText(call.name, true);
  display->getTextBounds(nameOnly, 0, 0, &x1, &y1, &w, &h);
  display->setCursor((OLED_WIDTH - w) / 2, 27);
  display->print(nameOnly);

  // City, small, centered, moved down 5 pixels
  display->setTextSize(1);
  String cityOnly = screenText(call.city, true);
  display->getTextBounds(cityOnly, 0, 0, &x1, &y1, &w, &h);
  int cityY = 45;
  if (cityOnly.length() > 0) {
    display->setCursor((OLED_WIDTH - w) / 2, cityY);
    display->print(cityOnly);
  }

  // Country, small, centered, bottom row
  String countryOnly = screenText(call.country, true);
  display->getTextBounds(countryOnly, 0, 0, &x1, &y1, &w, &h);
  int countryY = 56;
  if (countryOnly.length() > 0) {
    display->setCursor((OLED_WIDTH - w) / 2, countryY);
    display->print(countryOnly);
  }

  oledShow();
}

void drawPocsagTxInfo(const PocsagTxInfo& page) {
  oledClear();
  display->setTextSize(1);
  display->setTextColor(SSD1306_WHITE);
  int16_t x1, y1; uint16_t w, h;

  // Row 1: "POCSAG TX" centered
  String header = "POCSAG TX";
  display->getTextBounds(header, 0, 0, &x1, &y1, &w, &h);
  display->setCursor((OLED_WIDTH - w) / 2, 0);
  display->print(header);

  display->drawLine(0, 10, OLED_WIDTH - 1, 10, SSD1306_WHITE);

  // Middle: Message text, size 2, up to 2 lines of 10 chars each, centered
  display->setTextSize(2);
  String msg = page.message;
  String line1 = msg.substring(0, 10);
  display->getTextBounds(line1, 0, 0, &x1, &y1, &w, &h);
  display->setCursor((OLED_WIDTH - w) / 2, 14);
  display->print(line1);
  if (msg.length() > 10) {
    String line2 = msg.substring(10, 20);
    display->getTextBounds(line2, 0, 0, &x1, &y1, &w, &h);
    display->setCursor((OLED_WIDTH - w) / 2, 34);
    display->print(line2);
  }
  display->setTextSize(1);

  // Divider above RIC
  display->drawLine(0, 54, OLED_WIDTH - 1, 54, SSD1306_WHITE);

  // Bottom row: RIC centered
  String ricLabel = "RIC: " + page.ric;
  display->getTextBounds(ricLabel, 0, 0, &x1, &y1, &w, &h);
  display->setCursor((OLED_WIDTH - w) / 2, 56);
  display->print(ricLabel);

  oledShow();
}

// Bottom bar cycling state
int oledBottomCycle = 0;
unsigned long lastBottomCycle = 0;
const unsigned long BOTTOM_CYCLE_INTERVAL = 5000; // 5 seconds

// ISR for button — fires on CHANGE (press + release)
void IRAM_ATTR buttonISR()
{
  unsigned long now = millis();
  if (digitalRead(BUTTON_PIN) == LOW)
  {
    // Falling edge — button pressed down
    if (now - lastButtonPress > BUTTON_DEBOUNCE)
      buttonDownTime = now;
  }
  else
  {
    // Rising edge — button released
    if (buttonDownTime > 0 && now - lastButtonPress > BUTTON_DEBOUNCE)
    {
      lastButtonPress = now;
      if (now - buttonDownTime >= BUTTON_SETUP_MS)
        buttonSetupHold = true;
      else if (now - buttonDownTime >= BUTTON_HOLD_MS)
        buttonLongPressed = true;
      else
        buttonPressed = true;
      buttonDownTime = 0;
    }
  }
}

// Boot logo definition
#define LOGO_WIDTH 128
#define LOGO_HEIGHT 64
static const unsigned char PROGMEM logo_bmp[] = {
    // 'p', 128x64px
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x1f, 0xfc, 0x1e, 0x9f, 0xf0, 0x3c, 0x3c, 0x03, 0xf3, 0xf0, 0x00, 0x40, 0x00, 0x00, 0x00, 0x20,
    0x07, 0x0c, 0x31, 0x87, 0x38, 0x7e, 0x7e, 0x00, 0xe1, 0xc0, 0x00, 0x40, 0x00, 0x00, 0x00, 0x20,
    0x07, 0x04, 0x70, 0x87, 0x1c, 0x8e, 0x4f, 0x00, 0xe1, 0xc0, 0x00, 0xc0, 0x00, 0x00, 0x00, 0x60,
    0x07, 0x20, 0x70, 0x87, 0x1c, 0x0c, 0x07, 0x00, 0xe1, 0xc0, 0xf3, 0xf3, 0xbe, 0xc0, 0x79, 0xf8,
    0x07, 0x20, 0x78, 0x07, 0x1c, 0x18, 0x07, 0x00, 0xe1, 0xc1, 0x99, 0xc6, 0x6f, 0x60, 0xcc, 0xe0,
    0x07, 0xe0, 0x3e, 0x07, 0x38, 0x3c, 0x06, 0x00, 0xff, 0xc3, 0x9d, 0xc7, 0x2e, 0x71, 0xce, 0xe0,
    0x07, 0x20, 0x0f, 0x87, 0xf0, 0x1e, 0x0c, 0x00, 0xe1, 0xc3, 0x9d, 0xc7, 0x8e, 0x71, 0xce, 0xe0,
    0x07, 0x20, 0x43, 0xc7, 0x00, 0x0f, 0x08, 0x00, 0xe1, 0xc3, 0x9d, 0xc3, 0xce, 0x71, 0xce, 0xe0,
    0x07, 0x02, 0x41, 0xc7, 0x00, 0x07, 0x10, 0x00, 0xe1, 0xc3, 0x9d, 0xc1, 0xee, 0x71, 0xce, 0xe0,
    0x07, 0x02, 0x61, 0xc7, 0x00, 0xc7, 0x20, 0x80, 0xe1, 0xc3, 0x9d, 0xc4, 0xee, 0x71, 0xce, 0xe0,
    0x07, 0x06, 0x71, 0x87, 0x00, 0xe6, 0x7f, 0x00, 0xe1, 0xc1, 0x99, 0xd6, 0x6f, 0x60, 0xcc, 0xe8,
    0x1f, 0xfe, 0x4f, 0x1f, 0xc0, 0x78, 0xff, 0x03, 0xf3, 0xf0, 0xf0, 0xe5, 0xce, 0xc0, 0x78, 0x70,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0e, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0e, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0e, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1f, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x38, 0x00, 0x1f, 0xbf, 0x0e, 0x7f, 0x70, 0xf1, 0xd0, 0x1c, 0x07, 0xef, 0xc3, 0x87, 0x8f, 0x00,
    0x18, 0x00, 0x0c, 0xd9, 0x8f, 0x31, 0x38, 0xe3, 0x30, 0x32, 0x03, 0x36, 0x66, 0xc3, 0x19, 0x80,
    0x18, 0x00, 0x0c, 0xd8, 0xd3, 0x30, 0x38, 0xe6, 0x10, 0x32, 0x03, 0x36, 0x36, 0xc3, 0x30, 0xc0,
    0x1e, 0x3b, 0x0c, 0xd8, 0xc3, 0x34, 0x3d, 0x66, 0x00, 0x34, 0x03, 0x36, 0x36, 0xc3, 0x30, 0xc0,
    0x1b, 0x1a, 0x0f, 0x98, 0xc2, 0x3c, 0x2d, 0x66, 0x00, 0x5b, 0x83, 0xe6, 0x33, 0x83, 0x30, 0xc0,
    0x1b, 0x1a, 0x0c, 0x18, 0xc4, 0x34, 0x2d, 0x66, 0x00, 0xd9, 0x03, 0x06, 0x36, 0xc3, 0x30, 0xc0,
    0x1b, 0x0c, 0x0c, 0x18, 0xc8, 0x30, 0x2e, 0x66, 0x00, 0xce, 0x03, 0x06, 0x36, 0xdb, 0x30, 0xc0,
    0x1b, 0x0c, 0x0c, 0x19, 0x8f, 0x31, 0x26, 0x63, 0x10, 0xe6, 0x83, 0x06, 0x66, 0xdb, 0x19, 0x80,
    0x16, 0x04, 0x1e, 0x3f, 0x1f, 0x7f, 0x76, 0xf1, 0xe0, 0x7b, 0x07, 0x8f, 0xc3, 0x8e, 0x0f, 0x00,
    0x00, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x28, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x30, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

// Icon bitmaps for OLED display (8x8 pixels)
#define ICON_WIDTH 8
#define ICON_HEIGHT 8

// WiFi icon (8x8)
static const unsigned char PROGMEM icon_wifi[] = {
    0b00000000,
    0b00111100,
    0b01000010,
    0b10011001,
    0b00100100,
    0b00011000,
    0b00011000,
    0b00000000};

// Ethernet/Cable icon (8x8)
static const unsigned char PROGMEM icon_ethernet[] = {
    0b00000000,
    0b01111110,
    0b01000010,
    0b01011010,
    0b01011010,
    0b01000010,
    0b01111110,
    0b00000000};

// Antenna/RF icon (8x8) - looks like radio waves
static const unsigned char PROGMEM icon_antenna[] = {
    0b00011000,
    0b00111100,
    0b01011010,
    0b10011001,
    0b00011000,
    0b00100100,
    0b01000010,
    0b10000001};


/*
 * Helper: Draw uptime + heap + requests on the middle section
 * Called from displaySystemInfo() to avoid repeating this in every mode block
 */
void drawUptimeAndHeap()
{
  // Uptime at y=26
  unsigned long uptimeSec = millis() / 1000;
  unsigned long hrs = uptimeSec / 3600;
  unsigned long mins = (uptimeSec % 3600) / 60;
  unsigned long secs = uptimeSec % 60;
  display->setCursor(0, 26);
  display->print("Up: ");
  if (hrs > 0)
  {
    display->print(hrs);
    display->print("h ");
  }
  display->print(mins);
  display->print("m ");
  display->print(secs);
  display->println("s");

  // Free heap + request count at y=38
  display->setCursor(0, 38);
  display->print("Heap:");
  display->print(ESP.getFreeHeap() / 1024);
  display->print("KB Req:");
  display->println(requestCount);
}

void drawDMRmiddle()
{
  // Uptime at y=26
  unsigned long uptimeSec = millis() / 1000;
  unsigned long hrs = uptimeSec / 3600;
  unsigned long mins = (uptimeSec % 3600) / 60;
  unsigned long secs = uptimeSec % 60;
  display->setCursor(0, 26);
  display->print("Up: ");
  if (hrs > 0)
  {
    display->print(hrs);
    display->print("h ");
  }
  display->print(mins);
  display->print("m ");
  display->print(secs);
  display->println("s");

  // Free heap + request count at y=38
  display->setCursor(0, 38);
  display->print("Heap:");
  display->print(ESP.getFreeHeap() / 1024);
  display->print("KB Req:");
  display->println(requestCount);
}

void drawDSTARmiddle()
{
  // Uptime at y=26
  unsigned long uptimeSec = millis() / 1000;
  unsigned long hrs = uptimeSec / 3600;
  unsigned long mins = (uptimeSec % 3600) / 60;
  unsigned long secs = uptimeSec % 60;
  display->setCursor(0, 26);
  display->print("Up: ");
  if (hrs > 0)
  {
    display->print(hrs);
    display->print("h ");
  }
  display->print(mins);
  display->print("m ");
  display->print(secs);
  display->println("s");

  // Free heap + request count at y=38
  display->setCursor(0, 38);
  display->print("Heap:");
  display->print(ESP.getFreeHeap() / 1024);
  display->print("KB Req:");
  display->println(requestCount);
}

void drawYSFmiddle()
{
  // Uptime at y=26
  unsigned long uptimeSec = millis() / 1000;
  unsigned long hrs = uptimeSec / 3600;
  unsigned long mins = (uptimeSec % 3600) / 60;
  unsigned long secs = uptimeSec % 60;
  display->setCursor(0, 26);
  display->print("Up: ");
  if (hrs > 0)
  {
    display->print(hrs);
    display->print("h ");
  }
  display->print(mins);
  display->print("m ");
  display->print(secs);
  display->println("s");

  // Free heap + request count at y=38
  display->setCursor(0, 38);
  display->print("Heap:");
  display->print(ESP.getFreeHeap() / 1024);
  display->print("KB Req:");
  display->println(requestCount);
}

void drawP25middle()
{
  // Uptime at y=26
  unsigned long uptimeSec = millis() / 1000;
  unsigned long hrs = uptimeSec / 3600;
  unsigned long mins = (uptimeSec % 3600) / 60;
  unsigned long secs = uptimeSec % 60;
  display->setCursor(0, 26);
  display->print("Up: ");
  if (hrs > 0)
  {
    display->print(hrs);
    display->print("h ");
  }
  display->print(mins);
  display->print("m ");
  display->print(secs);
  display->println("s");

  // Free heap + request count at y=38
  display->setCursor(0, 38);
  display->print("Heap:");
  display->print(ESP.getFreeHeap() / 1024);
  display->print("KB Req:");
  display->println(requestCount);
}

void drawNXDNmiddle()
{
  // Uptime at y=26
  unsigned long uptimeSec = millis() / 1000;
  unsigned long hrs = uptimeSec / 3600;
  unsigned long mins = (uptimeSec % 3600) / 60;
  unsigned long secs = uptimeSec % 60;
  display->setCursor(0, 26);
  display->print("Up: ");
  if (hrs > 0)
  {
    display->print(hrs);
    display->print("h ");
  }
  display->print(mins);
  display->print("m ");
  display->print(secs);
  display->println("s");

  // Free heap + request count at y=38
  display->setCursor(0, 38);
  display->print("Heap:");
  display->print(ESP.getFreeHeap() / 1024);
  display->print("KB Req:");
  display->println(requestCount);
}

void drawPOCSAGmiddle()
{
  // Uptime at y=26
  unsigned long uptimeSec = millis() / 1000;
  unsigned long hrs = uptimeSec / 3600;
  unsigned long mins = (uptimeSec % 3600) / 60;
  unsigned long secs = uptimeSec % 60;
  display->setCursor(0, 26);
  display->print("Up: ");
  if (hrs > 0)
  {
    display->print(hrs);
    display->print("h ");
  }
  display->print(mins);
  display->print("m ");
  display->print(secs);
  display->println("s");

  // Free heap + request count at y=38
  display->setCursor(0, 38);
  display->print("Heap:");
  display->print(ESP.getFreeHeap() / 1024);
  display->print("KB Req:");
  display->println(requestCount);
}

void drawDAPNETmiddle()
{
  display->setCursor(0, 26);
  display->print("Status: ");
  display->println(dapnetLoggedIn ? "Connected" : "Disconnected");

  display->setCursor(0, 38);
  String srv = dapnetServer;
  if (srv.length() > 13) srv = srv.substring(0, 13);
  display->print("Server: ");
  display->println(srv);
}

void drawMQTTmiddle()
{
  display->setCursor(0, 26);
  display->print("Status: ");
  display->println(mqttConnected ? "Connected" : "Disconnected");

  display->setCursor(0, 38);
  String broker = mqttBroker;
  if (broker.length() > 18) broker = broker.substring(0, 18);
  display->print("Broker: ");
  display->println(broker);
}

void drawTelegramMiddle()
{
  //display->setCursor(0, 24);
  //display->println("Status: Active");

  unsigned long uptimeSec = millis() / 1000;
  unsigned long hrs = uptimeSec / 3600;
  unsigned long mins = (uptimeSec % 3600) / 60;
  unsigned long secs = uptimeSec % 60;
  display->setCursor(0, 26);
  display->print("Up: ");
  if (hrs > 0) { display->print(hrs); display->print("h "); }
  display->print(mins); display->print("m ");
  display->print(secs); display->println("s");

  display->setCursor(0, 38);
  display->print("Heap:");
  display->print(ESP.getFreeHeap() / 1024);
  display->print("KB Req:");
  display->println(requestCount);
}

void drawWireGuardMiddle()
{
  display->setCursor(0, 26);
  display->print("Status: ");
  display->println(wireguardConnected ? "Connected" : "Disconnected");

  display->setCursor(0, 38);
  if (wireguardConnected && wgLocalIp.length() > 0) {
    display->print("IP: ");
    display->println(wgLocalIp);
  } else {
    display->println("Tunnel down");
  }
}

void initOledTask()
{
  BaseType_t result = xTaskCreatePinnedToCore(
      oledTask,
      "OLED Task",
      OLED_TASK_STACK,
      NULL,
      OLED_TASK_PRIORITY,
      &oledTaskHandle,
      0 // Run on core 0 (less critical tasks)
  );
  if (result != pdPASS)
    log_e("[OLED] Task creation FAILED! Free heap: %u", ESP.getFreeHeap());
}

/*
 * TASK: OLED Display Update
 * Priority: Low - Visual feedback, not critical
 *
 * Updates OLED display with system information
 * Shows WiFi status, IP address, stats, etc.
 */
void oledTask(void *parameter)
{
  addLogMessage("[OLED Task] Started");
  publishMqtt(mqttOledTaskTopic.c_str(), "{\"event\":\"started\"}");

  // Initialize button with pullup
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(BUTTON_PIN), buttonISR, CHANGE);
  addLogMessage("[OLED Task] Button interrupt attached to pin " + String(BUTTON_PIN));
  publishMqtt(mqttOledTaskTopic.c_str(), "{\"event\":\"button_init\",\"pin\":" + String(BUTTON_PIN) + "}");

  // Initialize I2C
  Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);

  // Initialize OLED display
  if (!oledBeginDisplay())
  {
    addLogMessage("[OLED Task] SSD1306 allocation failed!");
    publishMqtt(mqttOledTaskTopic.c_str(), "{\"event\":\"init_failed\"}");
    vTaskDelete(NULL); // Delete this task if display fails
    return;
  }

  addLogMessage("[OLED Task] Display initialized");
  publishMqtt(mqttOledTaskTopic.c_str(), "{\"event\":\"init_ok\"}");

  // Display boot logo — use custom /bootlogo.bin from LittleFS if present (1024 bytes, 128×64 1bpp)
  oledClear();
  // 1 KB, only needed during the logo window: PSRAM (heap without PSRAM), freed after the window.
  // It used to be a static array that kept 1 KB of internal RAM for good.
  const size_t LOGO_BYTES = LOGO_WIDTH * LOGO_HEIGHT / 8;
  uint8_t *customLogo = nullptr;
  bool usedCustom = false;
  File lf = LittleFS.open("/bootlogo.bin", "r");
  if (lf && lf.size() == LOGO_BYTES) {
    customLogo = (uint8_t *)heap_caps_malloc(LOGO_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!customLogo) customLogo = (uint8_t *)malloc(LOGO_BYTES);
  }
  if (customLogo && lf.read(customLogo, LOGO_BYTES) == LOGO_BYTES) {
    lf.close();
    display->drawBitmap(0, 0, customLogo, LOGO_WIDTH, LOGO_HEIGHT, SSD1306_WHITE);
    usedCustom = true;
    addLogMessage("[OLED Task] Custom boot logo loaded from LittleFS");
  } else {
    if (lf) lf.close();
    free(customLogo);
    customLogo = nullptr;
    display->drawBitmap(0, 0, logo_bmp, LOGO_WIDTH, LOGO_HEIGHT, SSD1306_WHITE);
  }
  oledShow();
  addLogMessage("[OLED Task] Boot logo displayed");
  publishMqtt(mqttOledTaskTopic.c_str(), usedCustom ? "{\"event\":\"boot_logo\",\"custom\":true}" : "{\"event\":\"boot_logo\",\"custom\":false}");

  // Show logo for 5 seconds — triple-press during this window triggers recovery reset
  {
    const int    PRESS_NEEDED  = 3;
    const TickType_t SLICE     = 50 / portTICK_PERIOD_MS;
    const unsigned long LOGO_MS     = 5000;
    const unsigned long CONFIRM_MS  = 5000;

    int pressCount = 0;
    unsigned long logoStart = millis();

    while (millis() - logoStart < LOGO_MS) {
      if (buttonPressed) {
        buttonPressed = false;
        pressCount++;

        if (pressCount >= PRESS_NEEDED) {
          // --- Phase 2: ask for confirmation ---
          addLogMessage("[OLED] Recovery: triple-press detected, asking for confirm");
          oledClear();
          display->setTextSize(1);
          display->setTextColor(SSD1306_WHITE);
          display->setCursor(0, 10);
          display->println("  === RECOVERY ===");
          display->setCursor(0, 28);
          display->println("Reset all settings?");
          display->setCursor(0, 42);
          display->println("Press 3x to confirm");
          display->setCursor(0, 54);
          display->println("  Wait to cancel");
          oledShow();

          int confirmCount = 0;
          unsigned long confirmStart = millis();

          while (millis() - confirmStart < CONFIRM_MS) {
            if (buttonPressed) {
              buttonPressed = false;
              confirmCount++;
              if (confirmCount >= PRESS_NEEDED) {
                // --- Confirmed: clear NVS and reboot ---
                addLogMessage("[OLED] Recovery: confirmed — clearing NVS and rebooting");
                oledClear();
                display->setCursor(0, 20);
                display->println("  Clearing NVS...");
                display->setCursor(0, 36);
                display->println("   Rebooting...");
                oledShow();
                extern Preferences preferences;
                preferences.begin("mmdvm", false);
                preferences.clear();
                preferences.end();
                delay(1500);
                oledClear();
                oledShow();
                ESP.restart();
              }
            }
            vTaskDelay(SLICE);
          }

          // Confirmation timed out — restore logo and resume normal boot
          addLogMessage("[OLED] Recovery: confirm timed out, continuing normal boot");
          oledClear();
          if (usedCustom) {
            display->drawBitmap(0, 0, customLogo, LOGO_WIDTH, LOGO_HEIGHT, SSD1306_WHITE);
          } else {
            display->drawBitmap(0, 0, logo_bmp, LOGO_WIDTH, LOGO_HEIGHT, SSD1306_WHITE);
          }
          oledShow();
          pressCount = 0;
          logoStart = millis(); // restart the logo timer
        }
      }
      vTaskDelay(SLICE);
    }
  }
  free(customLogo);                                // logo window over: never drawn again
  customLogo = nullptr;

  // Credits screen after the (possibly custom) boot logo
  {
    const char* lines[] = { "ESP32 MMDVM Hotspot", "(c) 2025-2026", "PD2EMC & PD8JO", "Non-commercial use" };
    const int   rows[]  = { 6, 24, 36, 52 };
    oledClear();
    display->setTextSize(1);
    display->setTextColor(SSD1306_WHITE);
    for (int i = 0; i < 4; i++) {
      int x = (display->width() - (int)strlen(lines[i]) * 6) / 2;
      display->setCursor(x < 0 ? 0 : x, rows[i]);
      display->print(lines[i]);
    }
    oledShow();
    vTaskDelay(2000 / portTICK_PERIOD_MS);
  }

  // Clear display
  // oledClear();
  // display->setTextSize(1);
  // display->setTextColor(SSD1306_WHITE);
  // display->setCursor(0, 0);
  // display->println("ESP32 RTOS");
  // display->println("Initializing...");
  // oledShow();

  // Wait for any network connection (WiFi OR Ethernet). The button works here too: on the road none
  // of the saved networks is in reach, and a 5 s hold starts the setup access point at once instead of
  // waiting for every network to fail. After 15 s without a network the screen says so.
  {
    unsigned long waitStart = millis(), lastDraw = 0;
    bool hintShown = false, redraw = false;
    while (WiFi.status() != WL_CONNECTED && !ethConnected && !softAPActive)
    {
      if (buttonSetupHold)
      {
        buttonSetupHold = false;
        oledPhoneSetupStart();
      }
      unsigned long held = oledButtonHeldMs();
      if (held >= BUTTON_HOLD_MS)
      {
        if (millis() - lastDraw >= 250) { displayHoldHint(held); lastDraw = millis(); }
        hintShown = false;
        redraw = true;                         // the waiting screen again after the hold
      }
      else if (wifiSetupApOn())
      {
        if (millis() - lastDraw >= 1000) { displayPhoneSetup(); lastDraw = millis(); }
        hintShown = false;
        redraw = true;
      }
      else if (!hintShown && (redraw || millis() - waitStart > 15000))
      {
        hintShown = true;
        oledClear();
        display->setTextSize(1);
        display->setTextColor(SSD1306_WHITE);
        display->setCursor(0, 6);
        display->print("No network yet");
        display->setCursor(0, 20);
        display->print("Searching the saved");
        display->setCursor(0, 29);
        display->print("Wi-Fi networks...");
        display->setCursor(0, 46);
        display->print("Hold the button 5 s:");
        display->setCursor(0, 55);
        display->print("set up with phone");
        oledShow();
      }
      vTaskDelay(50 / portTICK_PERIOD_MS);
    }
  }
  addLogMessage("[OLED Task] Network available - starting display");
  //publishMqtt(mqttOledTaskTopic.c_str(), "{\"event\":\"start_display\"}");

  while (true)
  {
    // Hold 5 s → set up with phone: the setup access point now, for 10 minutes
    if (buttonSetupHold)
    {
      buttonSetupHold = false;
      oledPhoneSetupStart();
    }

    // Long press (1-5 s) → trigger CW ID (same as web test button)
    if (buttonLongPressed)
    {
      buttonLongPressed = false;
      extern volatile bool cwidTestRequested;
      cwidTestRequested = true;
      addLogMessage("[OLED Task] CW ID triggered by button hold");
      publishMqtt(mqttOledTaskTopic.c_str(), "{\"event\":\"cwid_button\"}");
      // Brief confirmation on display
      if (oledDisplayOn)
      {
        oledClear();
        display->setTextSize(1);
        display->setTextColor(SSD1306_WHITE);
        display->setCursor(20, 20);
        display->println("CW ID Queued");
        display->setCursor(14, 34);
        display->println(userCallsign);
        oledShow();
        vTaskDelay(1500 / portTICK_PERIOD_MS);
      }
    }

    oledQuietCheck(buttonPressed);

    // Short press → cycle brightness (or close a 112 alarm on screen: that press does nothing else)
    if (buttonPressed && oledAlarmDismiss())
    {
      buttonPressed = false;
      addLogMessage("[OLED Task] 112 alarm closed by the button");
    }
    if (buttonPressed && wifiSetupApOn())        // phone setup on screen: the press stops it
    {
      buttonPressed = false;
      wifiSetupApStop();
      addLogMessage("[OLED Task] Set up with phone: stopped by the button");
      publishMqtt(mqttOledTaskTopic.c_str(), "{\"event\":\"phone_setup_stop\"}");
    }
    if (buttonPressed)
    {
      buttonPressed = false;
      // Cycle: Full(255) → Mid(102) → Dim(26) → Off → Full ...
      if (!oledDisplayOn)
      {
        // Off → Full
        oledDisplayOn = true;
        oledContrast = 255;
        oledSendCommand(SSD1306_DISPLAYON);
        oledSendCommand(SSD1306_SETCONTRAST);
        oledSendCommand(255);
        addLogMessage("[OLED Task] Display ON (Full)");
        publishMqtt(mqttOledTaskTopic.c_str(), "{\"event\":\"display_full\"}");
      }
      else if (oledContrast > 102)
      {
        // Full → Mid
        oledContrast = 102;
        oledSendCommand(SSD1306_SETCONTRAST);
        oledSendCommand(102);
        addLogMessage("[OLED Task] Display brightness Mid");
        publishMqtt(mqttOledTaskTopic.c_str(), "{\"event\":\"display_mid\"}");
      }
      else if (oledContrast > 26)
      {
        // Mid → Dim
        oledContrast = 26;
        oledSendCommand(SSD1306_SETCONTRAST);
        oledSendCommand(26);
        addLogMessage("[OLED Task] Display brightness Dim");
        publishMqtt(mqttOledTaskTopic.c_str(), "{\"event\":\"display_dim\"}");
      }
      else
      {
        // Dim → Off
        oledDisplayOn = false;
        oledSendCommand(SSD1306_DISPLAYOFF);
        addLogMessage("[OLED Task] Display OFF");
        publishMqtt(mqttOledTaskTopic.c_str(), "{\"event\":\"display_off\"}");
      }
    }

    // Always update framebuffer (web virtual OLED reads it even when physical display is off)
    {
      // Priority: ArduinoOTA > Firmware updates > File downloads > Reboot/message > DMR TX user info > Firmware ready > System info
      if (arduinoOtaUpdateActive) {
        displayArduinoOtaProgress();
      }
      else if (modemFirmwareUpdateActive || espFirmwareUpdateActive) {
        displayFirmwareUpdateProgress();
      }
      else if (csvDownloadActive || sqliteDownloadActive) {
        displayDownloadProgress();
      }
      else if (rebootPending) {
        displayRebootMessage();
      }
      else if (firmwareReadyMessageActive) {
        displayFirmwareReadyMessage();
      }
      else if (oledButtonHeldMs() >= BUTTON_HOLD_MS) {   // button held: what letting go now does
        displayHoldHint(oledButtonHeldMs());
      }
      else if (oledNotifyShowing(true)) {         // UniversalMesh 112: over calls, until the button
        displayNotify();
      }
      else if (wifiSetupApOn()) {                 // set up with phone (button hold): over calls
        displayPhoneSetup();
      }
      else if (oledNotifyOverCalls()) {           // net reminder: also during a call
        displayNotify();
      }
      else if (getPocsagTxInfo().active) {
        PocsagTxInfo page = getPocsagTxInfo();
        drawPocsagTxInfo(page);
        if (page.displayUntil > 0 && millis() > page.displayUntil) {
          clearPocsagTxDisplay();
        }
      }
      else if (getDmrCallInfo().active) {
        DmrCallInfo call = getDmrCallInfo();
        drawDmrTxUserInfo(call);
        // Auto-clear after timeout
        if (call.displayUntil > 0 && millis() > call.displayUntil) {
          clearDmrTxUserInfo();
        }
      }
      else if (oledNotifyShowing(false)) {        // UniversalMesh Ch 1 message: after the call
        displayNotify();
      }
      else {
        displaySystemInfo();
      }
    }

    // Wait for the next update; a button event, or a hold (its hint counts the seconds), comes sooner
    {
      unsigned long t0 = millis();
      while (millis() - t0 < (unsigned long)OLED_UPDATE_INTERVAL)
      {
        vTaskDelay(50 / portTICK_PERIOD_MS);
        if (buttonPressed || buttonLongPressed || buttonSetupHold) break;
        if (oledButtonHeldMs() >= BUTTON_HOLD_MS && millis() - t0 >= 250) break;
      }
    }
  }
}

// Notices from other tasks (oledNotify): UniversalMesh 112 alarms and Ch 1 messages
static char oledNotifyTitle[24], oledNotifyText[128], oledNotifyBottom[32];
static volatile unsigned long oledNotifyUntil = 0;    // 0 = none / not shown yet
static volatile unsigned long oledNotifySetMs = 0;    // when it was set (0 = no notice)
static volatile uint32_t oledNotifyMs = 0;
static volatile bool oledNotifyAlarm = false;
static volatile bool oledNotifyWake = false;
static volatile bool oledNotifyOver = false;          // a plain notice that does not wait for the end of a call

void oledNotify(const char *title, const char *text, const char *bottom, uint32_t ms, bool alarm, bool overCalls) {
  if (!alarm && oledNotifyAlarm && oledNotifySetMs) return;   // an alarm on screen is not replaced by chat
  oledNotifySetMs = 0;                         // not drawn while the texts change
  strlcpy(oledNotifyTitle, title ? title : "", sizeof(oledNotifyTitle));
  strlcpy(oledNotifyText, text ? text : "", sizeof(oledNotifyText));
  strlcpy(oledNotifyBottom, bottom ? bottom : "", sizeof(oledNotifyBottom));
  oledNotifyMs = ms;
  oledNotifyAlarm = alarm;
  oledNotifyWake = alarm;
  oledNotifyOver = overCalls;
  oledNotifyUntil = alarm ? millis() + ms : 0;   // a plain notice starts its time when it shows
  oledNotifySetMs = timeMark(millis());
}

// alarm = which kind is asked for (the OLED loop checks alarms before calls, plain notices after them)
static bool oledNotifyShowing(bool alarm) {
  if (!oledNotifySetMs || oledNotifyAlarm != alarm) return false;
  unsigned long until = oledNotifyUntil;
  if (!until) {                                // plain notice, first time it can show
    if (millis() - oledNotifySetMs > 60000UL) { oledNotifySetMs = 0; return false; }   // too old now
    oledNotifyUntil = until = millis() + oledNotifyMs;
  }
  if ((long)(until - millis()) <= 0) { oledNotifySetMs = 0; return false; }
  return true;
}

static bool oledNotifyOverCalls() { return oledNotifyOver && oledNotifyShowing(false); }

static bool oledAlarmDismiss() {               // button pressed while an alarm shows: close it
  if (!oledNotifySetMs || !oledNotifyAlarm) return false;
  oledNotifySetMs = 0;
  return true;
}

static void displayNotify() {
  if (oledNotifyWake) {                        // the display may be off (button): an alarm turns it on
    oledNotifyWake = false;
    if (!oledDisplayOn) {
      oledDisplayOn = true;
      oledContrast = 255;
      oledSendCommand(SSD1306_DISPLAYON);
      oledSendCommand(SSD1306_SETCONTRAST);
      oledSendCommand(255);
    }
  }
  bool inv = oledNotifyAlarm;                  // alarm: black on white, title bar black
  uint16_t fg = inv ? SSD1306_BLACK : SSD1306_WHITE, bg = inv ? SSD1306_WHITE : SSD1306_BLACK;
  oledClear();
  if (inv) display->fillRect(0, 0, 128, 64, SSD1306_WHITE);
  display->fillRect(0, 0, 128, 11, fg);        // title bar
  display->setTextSize(1);
  display->setTextColor(bg);
  int16_t x1, y1;
  uint16_t w, h;
  display->getTextBounds(oledNotifyTitle, 0, 0, &x1, &y1, &w, &h);
  display->setCursor(w < 128 ? (128 - w) / 2 : 0, 2);
  display->print(oledNotifyTitle);
  display->setTextColor(fg);
  // text: 21 characters a line, 5 lines (y 14..53), broken at spaces where possible
  const char *t = oledNotifyText;
  for (int line = 0; line < 5 && *t; line++) {
    int n = strlen(t);
    if (n > 21) {
      n = 21;
      for (int i = 21; i > 10; i--) if (t[i] == ' ') { n = i; break; }
    }
    char buf[22];
    memcpy(buf, t, n);
    buf[n] = 0;
    display->setCursor(0, 14 + line * 8);
    display->print(buf);
    t += n;
    while (*t == ' ') t++;
  }
  display->setCursor(0, 56);
  display->print(oledNotifyBottom);
  oledShow();
}

// ---- Set up with phone (button held 5 s) --------------------------------------------------------
// Same as the TFT menu item "Set up with phone": the setup access point now, for 10 minutes (longer
// while a phone is on it), the home network stays connected. For a first setup without Wi-Fi, or on
// the road when none of the saved networks is in reach: no waiting until every one has failed. The
// screen shows a Wi-Fi QR code to join it (the captive portal then opens the Wi-Fi page) and the
// same as text. A short press stops it. The WiFi task starts and ends the AP (wifiSetupApStart).
static const uint32_t OLED_PHONE_SETUP_MS = 10UL * 60UL * 1000UL;
static unsigned long phoneShownAt = 0;         // start of the QR / text cycle

// How long the button has been held down now (0 = not pressed)
static unsigned long oledButtonHeldMs() {
  unsigned long down = buttonDownTime;
  if (!down || digitalRead(BUTTON_PIN) != LOW) return 0;
  return millis() - down;
}

static void oledWake() {                       // the display may be off (button): on, full brightness
  if (oledDisplayOn) return;
  oledDisplayOn = true;
  oledContrast = 255;
  oledSendCommand(SSD1306_DISPLAYON);
  oledSendCommand(SSD1306_SETCONTRAST);
  oledSendCommand(255);
}

// Quiet hours (system_quiet.h): the display off. The button, the web page or a 112 switch it on, for a minute;
// it stays on during an update and the phone setup. On again when they are over, if they switched it off.
static void oledQuietCheck(bool input) {
  static bool dark = false;                    // switched off by the quiet hours
  static uint8_t contrast = 255;               // from before
  static unsigned long wokeMs = 0;             // last input in the quiet hours, 0 = none
  bool quiet = quietHoursNow();
  if (!quiet) {
    if (dark && !oledDisplayOn) {
      oledDisplayOn = true;
      oledContrast = contrast;
      oledSendCommand(SSD1306_DISPLAYON);
      oledSendCommand(SSD1306_SETCONTRAST);
      oledSendCommand(contrast);
    }
    dark = false;
    wokeMs = 0;
    return;
  }
  if (input || (dark && oledDisplayOn)) {      // somebody switched it on
    dark = false;
    wokeMs = timeMark(millis());
  }
  if (!oledDisplayOn || oledNotifyShowing(true) || wifiSetupApOn() || arduinoOtaUpdateActive || modemFirmwareUpdateActive ||
      espFirmwareUpdateActive || timeMarkWithin(wokeMs, millis(), QUIET_SCREEN_MS)) return;
  contrast = oledContrast;
  dark = true;
  oledDisplayOn = false;
  oledSendCommand(SSD1306_DISPLAYOFF);
}

static void oledPhoneSetupStart() {
  bool again = wifiSetupApOn();
  wifiSetupApStart(OLED_PHONE_SETUP_MS);
  phoneShownAt = millis();
  addLogMessage(again ? "[OLED Task] Set up with phone (button hold): 10 more minutes"
                      : "[OLED Task] Set up with phone (button hold): setup access point for 10 min");
  publishMqtt(mqttOledTaskTopic.c_str(), "{\"event\":\"phone_setup_start\"}");
  oledWake();
}

// Button held for 1 s or more: what letting go does now, and a bar up to the 5 s mark
static void displayHoldHint(unsigned long held) {
  oledWake();
  oledClear();
  display->setTextSize(1);
  display->setTextColor(SSD1306_WHITE);
  if (held < BUTTON_SETUP_MS) {
    display->setCursor(0, 4);
    display->print("Let go now: CW ID");
    display->setCursor(0, 20);
    display->print("Keep holding: set up");
    display->setCursor(0, 29);
    display->print("with phone in ");
    display->print((unsigned)((BUTTON_SETUP_MS - held + 999) / 1000));
    display->print(" s");
    display->drawRect(0, 48, 128, 10, SSD1306_WHITE);
    display->fillRect(2, 50, (int)(124UL * held / BUTTON_SETUP_MS), 6, SSD1306_WHITE);
  } else {
    display->fillRect(0, 0, 128, 64, SSD1306_WHITE);
    display->setTextColor(SSD1306_BLACK);
    display->setCursor(31, 12);
    display->print("Let go now:");
    display->setCursor(13, 30);
    display->print("SET UP WITH PHONE");
    display->setCursor(13, 46);
    display->print("(setup Wi-Fi on)");
  }
  oledShow();
}

// Wi-Fi QR code, made once per text (version 3 at most: 29 modules, 2 pixels each fits 64 rows)
static uint8_t oledQrBits[29 * 29 / 8 + 1];
static int oledQrSize = 0;
static String oledQrText;

static void oledQrCapture(esp_qrcode_handle_t q) {
  int n = esp_qrcode_get_size(q);
  if (n <= 0 || n > 29) return;
  memset(oledQrBits, 0, sizeof(oledQrBits));
  for (int y = 0; y < n; y++)
    for (int x = 0; x < n; x++)
      if (esp_qrcode_get_module(q, x, y)) { int k = y * n + x; oledQrBits[k >> 3] |= 1 << (k & 7); }
  oledQrSize = n;
}

static bool oledQrMake(const String &text) {
  if (text == oledQrText) return oledQrSize > 0;
  oledQrText = text;
  oledQrSize = 0;
  esp_qrcode_config_t cfg = ESP_QRCODE_CONFIG_DEFAULT();
  cfg.display_func = oledQrCapture;
  cfg.max_qrcode_version = 3;
  esp_qrcode_generate(&cfg, text.c_str());
  return oledQrSize > 0;
}

// Wi-Fi QR code text (WIFI:T:WPA;S:...;P:...;;): \ ; , : " are escaped with a backslash
static String oledQrWifiEscape(const String &v) {
  String o;
  for (unsigned i = 0; i < v.length(); i++) {
    char c = v[i];
    if (c == '\\' || c == ';' || c == ',' || c == ':' || c == '"') o += '\\';
    o += c;
  }
  return o;
}

static String oledFit(const String &v, unsigned n) { return v.length() > n ? v.substring(0, n) : v; }

static void displayPhoneSetup() {
  extern String wifiApSsid, wifiApPassword;
  oledClear();
  display->setTextSize(1);
  display->setTextColor(SSD1306_WHITE);
  if (!softAPActive) {                         // asked for, the WiFi task starts it in a moment
    display->fillRect(0, 0, 128, 11, SSD1306_WHITE);
    display->setTextColor(SSD1306_BLACK);
    display->setCursor(13, 2);
    display->print("SET UP WITH PHONE");
    display->setTextColor(SSD1306_WHITE);
    display->setCursor(0, 26);
    display->print("Starting the setup");
    display->setCursor(0, 35);
    display->print("access point...");
    oledShow();
    return;
  }
  int phones = WiFi.softAPgetStationNum();
  // No phone on it yet: the QR code 6 s, then the text 4 s. A phone on it: the text only
  if (!phones && (millis() - phoneShownAt) % 10000UL < 6000UL) {
    String code = wifiApPassword.length()
        ? "WIFI:T:WPA;S:" + oledQrWifiEscape(wifiApSsid) + ";P:" + oledQrWifiEscape(wifiApPassword) + ";;"
        : "WIFI:T:nopass;S:" + oledQrWifiEscape(wifiApSsid) + ";;";
    if (oledQrMake(code)) {
      int n = oledQrSize, scale = 2, quiet = (n + 4) * 2 <= 64 ? 2 : 1;
      int side = (n + 2 * quiet) * scale, y0 = (64 - side) / 2;
      display->fillRect(0, y0, side, side, SSD1306_WHITE);     // light background + quiet zone
      for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
          int k = y * n + x;
          if (oledQrBits[k >> 3] & (1 << (k & 7)))
            display->fillRect((x + quiet) * scale, y0 + (y + quiet) * scale, scale, scale, SSD1306_BLACK);
        }
      int tx = side + 4;
      display->setCursor(tx, 0);  display->print("Set up");
      display->setCursor(tx, 9);  display->print("with phone");
      display->setCursor(tx, 24); display->print("Scan to");
      display->setCursor(tx, 33); display->print("join its");
      display->setCursor(tx, 42); display->print("Wi-Fi");
      display->setCursor(tx, 56); display->print("Press=stop");
      oledShow();
      return;
    }
  }
  display->fillRect(0, 0, 128, 11, SSD1306_WHITE);
  display->setTextColor(SSD1306_BLACK);
  display->setCursor(13, 2);
  display->print("SET UP WITH PHONE");
  display->setTextColor(SSD1306_WHITE);
  display->setCursor(0, 14);
  display->print(oledFit("Wi-Fi " + wifiApSsid, 21));
  display->setCursor(0, 23);
  display->print(oledFit(wifiApPassword.length() ? "Pass  " + wifiApPassword : String("Pass  (open)"), 21));
  display->setCursor(0, 32);
  display->print("Open  " + WiFi.softAPIP().toString());
  String status = phones ? String(phones) + (phones == 1 ? " phone on it" : " phones on it") : String("No phone yet");
  String mins = String((unsigned)((wifiSetupApLeftMs() + 59999UL) / 60000UL)) + " min";
  display->setCursor(0, 44);
  display->print(status);
  display->setCursor(128 - (int)mins.length() * 6, 44);
  display->print(mins);
  display->setCursor(0, 56);
  display->print("Press = stop");
  oledShow();
}

void displaySystemInfo()
{
  oledClear();
  display->setTextSize(1);
  display->setTextColor(SSD1306_WHITE);

  // ===== TOP BAR: Date (left), Time (center), Icons (right) =====
  String dateStr = "--/--";
  String timeStr = "--:--";

  struct tm timeinfo;
  if (isTimeSynced() && getLocalTime(&timeinfo))
  {
    char dateBuf[8];
    char timeBuf[8];
    strftime(dateBuf, sizeof(dateBuf), "%d/%m", &timeinfo);
    strftime(timeBuf, sizeof(timeBuf), "%H:%M", &timeinfo);
    dateStr = String(dateBuf);
    timeStr = String(timeBuf);
  }

  // Date on the left
  display->setCursor(0, 0);
  display->print(dateStr);

  // Time centered
  int16_t x1, y1;
  uint16_t w, h;
  display->getTextBounds(timeStr, 0, 0, &x1, &y1, &w, &h);
  display->setCursor((OLED_WIDTH - w) / 2, 0);
  display->print(timeStr);

  // Icons on the right (right to left): WiFi, ETH, Antenna, DMR, Pager
  int iconX = OLED_WIDTH - ICON_WIDTH;

  // WiFi icon (rightmost)
  if (WiFi.status() == WL_CONNECTED)
  {
    display->drawBitmap(iconX, 0, icon_wifi, ICON_WIDTH, ICON_HEIGHT, SSD1306_WHITE);
    iconX -= (ICON_WIDTH + 2);
  }

  // Ethernet icon
  if (ethConnected)
  {
    display->drawBitmap(iconX, 0, icon_ethernet, ICON_WIDTH, ICON_HEIGHT, SSD1306_WHITE);
    iconX -= (ICON_WIDTH + 2);
  }

  // // Antenna icon (if any MMDVM mode is enabled)
  // bool anyModeOn = modeDmrEnabled || modeDstarEnabled || modeYsfEnabled || modeP25Enabled || modeNxdnEnabled || modePocsagEnabled;
  // if (anyModeOn)
  // {
  //   display->drawBitmap(iconX, 0, icon_antenna, ICON_WIDTH, ICON_HEIGHT, SSD1306_WHITE);
  //   iconX -= (ICON_WIDTH + 2);
  // }

  // 'T' = Telegram (drawn twice for bold effect)
  if (telegramEnabled)
  {
    display->setCursor(iconX, 0);     display->print('T');
    display->setCursor(iconX + 1, 0); display->print('T');
    iconX -= (ICON_WIDTH + 2);
  }

  // 'M' = MQTT connected (drawn twice for bold effect)
  if (mqttConnected)
  {
    display->setCursor(iconX, 0);     display->print('M');
    display->setCursor(iconX + 1, 0); display->print('M');
    iconX -= (ICON_WIDTH + 2);
  }

  // 'D' = DAPNET/POCSAG pager logged in (drawn twice for bold effect)
  if (dapnetLoggedIn)
  {
    display->setCursor(iconX, 0);     display->print('D');
    display->setCursor(iconX + 1, 0); display->print('D');
    iconX -= (ICON_WIDTH + 2);
  }

    // 'P' = POCSAG (drawn twice for bold effect)
  if (modePocsagEnabled)
  {
    display->setCursor(iconX, 0);     display->print('P');
    display->setCursor(iconX + 1, 0); display->print('P');
    iconX -= (ICON_WIDTH + 2);
  }

  // 'B' = BrandMeister/DMR logged in (drawn twice for bold effect)
  if (dmrLoggedIn)
  {
    display->setCursor(iconX, 0);     display->print('B');
    display->setCursor(iconX + 1, 0); display->print('B');
    iconX -= (ICON_WIDTH + 2);
  }

  // ===== DIVIDER LINE 1 =====
  display->drawLine(0, 10, OLED_WIDTH - 1, 10, SSD1306_WHITE);

  // ===== MIDDLE SECTION (y=12 to y=48) =====
  // --- Smarter mode cycling: show all enabled modes, cycling if more than one ---
  int enabledModes[10];
  int enabledCount = 0;
  if (modeDmrEnabled)      enabledModes[enabledCount++] = 0;
  if (modeDstarEnabled)    enabledModes[enabledCount++] = 1;
  if (modeYsfEnabled)      enabledModes[enabledCount++] = 2;
  if (modeP25Enabled)      enabledModes[enabledCount++] = 3;
  if (modeNxdnEnabled)     enabledModes[enabledCount++] = 4;
  if (modePocsagEnabled)   enabledModes[enabledCount++] = 5;
  if (dapnetEnabled)       enabledModes[enabledCount++] = 6;
  if (mqttEnabled)         enabledModes[enabledCount++] = 7;
  if (telegramEnabled)     enabledModes[enabledCount++] = 8;
  if (wgEnabled)           enabledModes[enabledCount++] = 9;

  static unsigned long lastModeCycle = 0;
  static int modeCycleIdx = 0;
  const unsigned long MODE_CYCLE_INTERVAL = 2500; // ms
  unsigned long now2 = millis();
  if (enabledCount > 1) {
    if (now2 - lastModeCycle > MODE_CYCLE_INTERVAL) {
      modeCycleIdx = (modeCycleIdx + 1) % enabledCount;
      lastModeCycle = now2;
    }
  } else {
    modeCycleIdx = 0;
  }

  if (enabledCount == 0) {
    // No modes enabled - centered messages
    String line1 = "No mode activated";
    String line2 = "Enable mode in web";
    display->getTextBounds(line1, 0, 0, &x1, &y1, &w, &h);
    display->setCursor((OLED_WIDTH - w) / 2, 20);
    display->print(line1);
    display->getTextBounds(line2, 0, 0, &x1, &y1, &w, &h);
    display->setCursor((OLED_WIDTH - w) / 2, 30);
    display->print(line2);
    display->setCursor(0, 40);
    display->print("Heap:");
    display->print(ESP.getFreeHeap() / 1024);
    display->print("KB Req:");
    display->print(requestCount);
  } else {
    int mode = enabledModes[modeCycleIdx];
    switch (mode) {
      case 0:
        display->setCursor(0, 14);
        display->println(modemSearching() ? "DMR: modem starting" : !modemPresent ? "DMR: NO MODEM!" : dmrAuthRefused() ? "DMR: WRONG PASSWORD" : "DMR Mode Active");
        drawDMRmiddle();
        break;
      case 1:
        display->setCursor(0, 14);
        display->println("D-Star Mode Active");
        drawDSTARmiddle();
        break;
      case 2:
        display->setCursor(0, 14);
        display->println("YSF Mode Active");
        drawYSFmiddle();
        break;
      case 3:
        display->setCursor(0, 14);
        display->println("P25 Mode Active");
        drawP25middle();
        break;
      case 4:
        display->setCursor(0, 14);
        display->println("NXDN Mode Active");
        drawNXDNmiddle();
        break;
      case 5:
        display->setCursor(0, 14);
        display->println("POCSAG Mode Active");
        drawPOCSAGmiddle();
        break;
      case 6:
        display->setCursor(0, 14);
        display->println("DAPNET Service");
        drawDAPNETmiddle();
        break;
      case 7:
        display->setCursor(0, 14);
        display->println("MQTT Service");
        drawMQTTmiddle();
        break;
      case 8:
        display->setCursor(0, 14);
        display->println("Telegram Bot Active");
        drawTelegramMiddle();
        break;
      case 9:
        display->setCursor(0, 14);
        display->println("WireGuard VPN");
        drawWireGuardMiddle();
        break;
      }
  }

  // ===== DIVIDER LINE 2 =====
  display->drawLine(0, 50, OLED_WIDTH - 1, 50, SSD1306_WHITE);

  // ===== BOTTOM BAR (y=54): Cycling network info =====
  // Advance cycle timer
  unsigned long now = millis();
  if (now - lastBottomCycle >= BOTTOM_CYCLE_INTERVAL)
  {
    oledBottomCycle++;
    lastBottomCycle = now;
  }

  // Build list of available bottom lines
  String bottomLines[5];
  bool bottomCenter[5];
  int bottomCount = 0;

  if (WiFi.status() == WL_CONNECTED)
  {
    bottomLines[bottomCount] = "WiFi: " + WiFi.localIP().toString();
    bottomCenter[bottomCount] = false;
    bottomCount++;
  }
  if (ethConnected)
  {
    bottomLines[bottomCount] = "ETH: " + ETH.localIP().toString();
    bottomCenter[bottomCount] = false;
    bottomCount++;
  }
  if (softAPActive)
  {
    bottomLines[bottomCount] = "AP: " + WiFi.softAPIP().toString();
    bottomCenter[bottomCount] = false;
    bottomCount++;
  }
  // add uptime
    // Uptime at y=26
  // unsigned long uptimeSec = millis() / 1000;
  // unsigned long hrs = uptimeSec / 3600;
  // unsigned long mins = (uptimeSec % 3600) / 60;
  // unsigned long secs = uptimeSec % 60;
  // display->setCursor(0, 26);
  // display->print("Up: ");
  // if (hrs > 0)
  // {
  //   display->print(hrs);
  //   display->print("h ");
  // }
  // display->print(mins);
  // display->print("m ");
  // display->print(secs);
  // display->println("s");

  // Always add callsign
  bottomLines[bottomCount] = userCallsign + " - ESP32 HS";
  bottomCenter[bottomCount] = true;
  bottomCount++;

  // If no network at all and no AP, show "No Network" instead of just callsign
  if (WiFi.status() != WL_CONNECTED && !ethConnected && !softAPActive)
  {
    // Replace the list: just "No Network" and callsign
    bottomLines[0] = "No Network";
    bottomCenter[0] = true;
    bottomLines[1] = userCallsign + " - ESP32 HS";
    bottomCenter[1] = true;
    bottomCount = 2;
  }

  int idx = oledBottomCycle % bottomCount;
  String bottomLine = bottomLines[idx];

  if (bottomCenter[idx])
  {
    display->getTextBounds(bottomLine, 0, 0, &x1, &y1, &w, &h);
    display->setCursor((OLED_WIDTH - w) / 2, 54);
  }
  else
  {
    display->setCursor(0, 54);
  }
  display->print(bottomLine);

  oledShow();
}

void displayWiFiStatus()
{
  oledClear();
  display->setTextSize(1);
  display->setTextColor(SSD1306_WHITE);
  display->setCursor(0, 0);

  display->println("WiFi Status:");
  display->println("");

  if (WiFi.status() == WL_CONNECTED)
  {
    display->println("Connected!");
    display->println("");
    display->print("SSID: ");
    display->println(WiFi.SSID());
    display->print("IP: ");
    display->println(WiFi.localIP());
  }
  else
  {
    display->println("Connecting...");
  }

  oledShow();
}

void displayDownloadProgress()
{
  oledClear();
  display->setTextSize(1);
  display->setTextColor(SSD1306_WHITE);

  // Determine which file is being downloaded
  if (csvDownloadActive)
  {
    // File type at top (small text, centered)
    String fileType = "RadioID CSV";
    int16_t x1, y1;
    uint16_t w, h;
    display->getTextBounds(fileType, 0, 0, &x1, &y1, &w, &h);
    display->setCursor((128 - w) / 2, 0);
    display->print(fileType);

    // Progress percentage (medium size, centered)
    String percentText = String(csvDownloadProgress) + "%";
    display->setTextSize(2);
    display->getTextBounds(percentText, 0, 0, &x1, &y1, &w, &h);
    display->setCursor((128 - w) / 2, 12);
    display->print(percentText);
    display->setTextSize(1);

    // Progress bar (20px height)
    int barWidth = 124;
    int barHeight = 20;
    int barY = 32;
    int filledWidth = (barWidth * csvDownloadProgress) / 100;
    display->drawRect(2, barY, barWidth, barHeight, SSD1306_WHITE);
    if (filledWidth > 0)
    {
      display->fillRect(2, barY, filledWidth, barHeight, SSD1306_WHITE);
    }

    // Bytes transferred at bottom (centered)
    float mbWritten = csvBytesWritten / 1048576.0;
    float mbTotal = csvBytesTotal / 1048576.0;
    String sizeText = String(mbWritten, 1) + " / " + String(mbTotal, 1) + " MB";
    display->getTextBounds(sizeText, 0, 0, &x1, &y1, &w, &h);
    display->setCursor((128 - w) / 2, 56);
    display->print(sizeText);
  }
  else if (sqliteDownloadActive)
  {
    // File type at top (small text, centered)
    String fileType = "SQLite DB";
    int16_t x1, y1;
    uint16_t w, h;
    display->getTextBounds(fileType, 0, 0, &x1, &y1, &w, &h);
    display->setCursor((128 - w) / 2, 0);
    display->print(fileType);

    // Progress percentage (medium size, centered)
    String percentText = String(sqliteDownloadProgress) + "%";
    display->setTextSize(2);
    display->getTextBounds(percentText, 0, 0, &x1, &y1, &w, &h);
    display->setCursor((128 - w) / 2, 12);
    display->print(percentText);
    display->setTextSize(1);

    // Progress bar (20px height)
    int barWidth = 124;
    int barHeight = 20;
    int barY = 32;
    int filledWidth = (barWidth * sqliteDownloadProgress) / 100;
    display->drawRect(2, barY, barWidth, barHeight, SSD1306_WHITE);
    if (filledWidth > 0)
    {
      display->fillRect(2, barY, filledWidth, barHeight, SSD1306_WHITE);
    }

    // Bytes transferred at bottom (centered)
    float mbWritten = sqliteBytesWritten / 1048576.0;
    float mbTotal = sqliteBytesTotal / 1048576.0;
    String sizeText = String(mbWritten, 1) + " / " + String(mbTotal, 1) + " MB";
    display->getTextBounds(sizeText, 0, 0, &x1, &y1, &w, &h);
    display->setCursor((128 - w) / 2, 56);
    display->print(sizeText);
  }
  else if (espFirmwareUpdateActive)
  {
    // ESP32 firmware type at top
    String fwType = "ESP32 Firmware";
    int16_t x1, y1;
    uint16_t w, h;
    display->getTextBounds(fwType, 0, 0, &x1, &y1, &w, &h);
    display->setCursor((128 - w) / 2, 0);
    display->print(fwType);

    // Progress percentage (large)
    String percentText = String(espFirmwareUpdateProgress) + "%";
    display->setTextSize(2);
    display->getTextBounds(percentText, 0, 0, &x1, &y1, &w, &h);
    display->setCursor((128 - w) / 2, 12);
    display->print(percentText);
    display->setTextSize(1);

    // Progress bar
    int barWidth = 124;
    int barHeight = 20;
    int barY = 32;
    int filledWidth = (barWidth * espFirmwareUpdateProgress) / 100;
    display->drawRect(2, barY, barWidth, barHeight, SSD1306_WHITE);
    if (filledWidth > 0)
    {
      display->fillRect(2, barY, filledWidth, barHeight, SSD1306_WHITE);
    }

    // Bytes transferred
    float kbWritten = espFirmwareBytesWritten / 1024.0;
    String sizeText;
    if (espFirmwareBytesTotal > 0) {
      float kbTotal = espFirmwareBytesTotal / 1024.0;
      sizeText = String(kbWritten, 1) + " / " + String(kbTotal, 1) + " KB";
    } else {
      sizeText = String(kbWritten, 1) + " KB";
    }
    display->getTextBounds(sizeText, 0, 0, &x1, &y1, &w, &h);
    display->setCursor((128 - w) / 2, 56);
    display->print(sizeText);
  }

  oledShow();
}

void displayFirmwareUpdateProgress()
{
  oledClear();
  display->setTextSize(1);
  display->setTextColor(SSD1306_WHITE);

  // Determine which firmware is being updated
  if (modemFirmwareUpdateActive)
  {
    // Firmware type at top
    String fwType = "Modem Firmware";
    int16_t x1, y1;
    uint16_t w, h;
    display->getTextBounds(fwType, 0, 0, &x1, &y1, &w, &h);
    display->setCursor((128 - w) / 2, 0);
    display->print(fwType);

    // Progress percentage (large)
    String percentText = String(modemFirmwareUpdateProgress) + "%";
    display->setTextSize(2);
    display->getTextBounds(percentText, 0, 0, &x1, &y1, &w, &h);
    display->setCursor((128 - w) / 2, 12);
    display->print(percentText);
    display->setTextSize(1);

    // Progress bar
    int barWidth = 124;
    int barHeight = 20;
    int barY = 32;
    int filledWidth = (barWidth * modemFirmwareUpdateProgress) / 100;
    display->drawRect(2, barY, barWidth, barHeight, SSD1306_WHITE);
    if (filledWidth > 0)
    {
      display->fillRect(2, barY, filledWidth, barHeight, SSD1306_WHITE);
    }

    // Bytes transferred
    float kbWritten = modemFirmwareBytesWritten / 1024.0;
    String sizeText;
    if (modemFirmwareBytesTotal > 0) {
      float kbTotal = modemFirmwareBytesTotal / 1024.0;
      sizeText = String(kbWritten, 1) + " / " + String(kbTotal, 1) + " KB";
    } else {
      sizeText = String(kbWritten, 1) + " KB";
    }
    display->getTextBounds(sizeText, 0, 0, &x1, &y1, &w, &h);
    display->setCursor((128 - w) / 2, 56);
    display->print(sizeText);
  }
  else if (espFirmwareUpdateActive)
  {
    // ESP32 firmware type at top
    String fwType = "ESP32 Firmware";
    int16_t x1, y1;
    uint16_t w, h;
    display->getTextBounds(fwType, 0, 0, &x1, &y1, &w, &h);
    display->setCursor((128 - w) / 2, 0);
    display->print(fwType);

    // Progress percentage (large)
    String percentText = String(espFirmwareUpdateProgress) + "%";
    display->setTextSize(2);
    display->getTextBounds(percentText, 0, 0, &x1, &y1, &w, &h);
    display->setCursor((128 - w) / 2, 12);
    display->print(percentText);
    display->setTextSize(1);

    // Progress bar
    int barWidth = 124;
    int barHeight = 20;
    int barY = 32;
    int filledWidth = (barWidth * espFirmwareUpdateProgress) / 100;
    display->drawRect(2, barY, barWidth, barHeight, SSD1306_WHITE);
    if (filledWidth > 0)
    {
      display->fillRect(2, barY, filledWidth, barHeight, SSD1306_WHITE);
    }

    // Bytes transferred
    float kbWritten = espFirmwareBytesWritten / 1024.0;
    String sizeText;
    if (espFirmwareBytesTotal > 0) {
      float kbTotal = espFirmwareBytesTotal / 1024.0;
      sizeText = String(kbWritten, 1) + " / " + String(kbTotal, 1) + " KB";
    } else {
      sizeText = String(kbWritten, 1) + " KB";
    }
    display->getTextBounds(sizeText, 0, 0, &x1, &y1, &w, &h);
    display->setCursor((128 - w) / 2, 56);
    display->print(sizeText);
  }

  oledShow();
}

void displayRebootMessage()
{
  // Also called from the web and OTA tasks (/flash-firmware, ArduinoOTA): on a board without the OLED (the TFT
  // boards) `display` is never made, and the reboot after a firmware upload ended in a panic instead
  if (!display) return;
  oledClear();
  display->setTextSize(2);
  display->setTextColor(SSD1306_WHITE);

  // "Rebooting..." centered
  String msg = "Rebooting";
  int16_t x1, y1;
  uint16_t w, h;
  display->getTextBounds(msg, 0, 0, &x1, &y1, &w, &h);
  display->setCursor((128 - w) / 2, 28);
  display->print(msg);

  oledShow();
}
void displayFirmwareReadyMessage()
{
  oledClear();
  display->setTextSize(1);
  display->setTextColor(SSD1306_WHITE);

  // Title
  String title = "Firmware Ready";
  int16_t x1, y1;
  uint16_t w, h;
  display->getTextBounds(title, 0, 0, &x1, &y1, &w, &h);
  display->setCursor((128 - w) / 2, 10);
  display->print(title);

  // Message line 1
  String msg1 = "Download complete!";
  display->getTextBounds(msg1, 0, 0, &x1, &y1, &w, &h);
  display->setCursor((128 - w) / 2, 28);
  display->print(msg1);

  // Message line 2
  String msg2 = "Click FLASH button";
  display->getTextBounds(msg2, 0, 0, &x1, &y1, &w, &h);
  display->setCursor((128 - w) / 2, 40);
  display->print(msg2);

  // Message line 3
  String msg3 = "on web page";
  display->getTextBounds(msg3, 0, 0, &x1, &y1, &w, &h);
  display->setCursor((128 - w) / 2, 52);
  display->print(msg3);

  oledShow();
}

void displayArduinoOtaProgress()
{
  oledClear();
  display->setTextSize(1);
  display->setTextColor(SSD1306_WHITE);

  // Title at top (centered)
  String title = "Arduino OTA";
  int16_t x1, y1;
  uint16_t w, h;
  display->getTextBounds(title, 0, 0, &x1, &y1, &w, &h);
  display->setCursor((128 - w) / 2, 0);
  display->print(title);

  // Progress percentage (large, centered)
  String percentText = String(arduinoOtaProgress) + "%";
  display->setTextSize(2);
  display->getTextBounds(percentText, 0, 0, &x1, &y1, &w, &h);
  display->setCursor((128 - w) / 2, 12);
  display->print(percentText);
  display->setTextSize(1);

  // Progress bar
  int barWidth = 124;
  int barHeight = 20;
  int barY = 32;
  int filledWidth = (barWidth * arduinoOtaProgress) / 100;
  display->drawRect(2, barY, barWidth, barHeight, SSD1306_WHITE);
  if (filledWidth > 0)
  {
    display->fillRect(2, barY, filledWidth, barHeight, SSD1306_WHITE);
  }

  // Bytes transferred at bottom (centered)
  float kbWritten = arduinoOtaBytesWritten / 1024.0;
  float kbTotal = arduinoOtaBytesTotal / 1024.0;
  String sizeText = String(kbWritten, 1) + " / " + String(kbTotal, 1) + " KB";
  display->getTextBounds(sizeText, 0, 0, &x1, &y1, &w, &h);
  display->setCursor((128 - w) / 2, 56);
  display->print(sizeText);

  oledShow();
}