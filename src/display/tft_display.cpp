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
 *
 * Radio setup, Wi-Fi networks and Web page (QR code) menu screens: the idea and layout are from
 * fernandofatech's Community Edition fork (github.com/fernandofatech/esp32-mmdvm-hotspot-ce),
 * reimplemented here against our own menu/event architecture and backends. The Wi-Fi network
 * search, on-screen keyboard and join-and-save code is Fernando's own code from that fork, taken
 * over with his work credited (adapted: no translations / privacy mode, our slot-switch request).
 * The Today screen (and its tracker in system_activity.cpp) is also Fernando's code from that fork.
 */

#include "src/display/tft_display.h"
#include "src/system/time_mark.h"

#if BOARD_HAS_TFT

#include <Arduino_GFX_Library.h>
#include <WiFi.h>
#include <LittleFS.h>
#include "soc/gpio_reg.h"   // encoder interrupt reads the GPIO register directly
#include <Preferences.h>
#include <time.h>
#include "src/system/system_logger.h"
#include "src/system/system_origin.h"
#include "src/system/system_activity.h"
#include "src/system/system_worldmap.h"
#include "src/display/worldmap_data.h"
#include "src/display/flags_data.h"
#include "src/display/flags_data_big.h"   // 72x54 flags, big text call screen
#include "src/system/system_modem.h"   // mmdvmReady, modemPresent
#include "src/mmdvm/mmdvm_dmr.h"       // dmrLastNetTxMs / dmrLastNetRxMs (data arrows), dmrRequestUnlink()
#include "src/mmdvm/mmdvm_mode.h"      // multi-mode core: active mode, mode switch (Mode menu item)
#include "src/mmdvm/mmdvm_ysf.h"       // YSF reflector, link state
#include "src/mmdvm/mmdvm_nxdn.h"      // DMR > NXDN: link state
#include "src/mmdvm/mmdvm_p25.h"       // C4FM > P25: link state
#include "src/system/system_ysfdir.h"   // YSF reflector list (YSF reflectors menu item)
#include "src/mmdvm/mmdvm_dstar.h"      // D-Star reflectors menu item: link, favourites
#include "src/mmdvm/mmdvm_m17.h"        // M17 reflectors menu item: link, parrot
#include "src/mmdvm/mmdvm_ysf2dmr.h"    // C4FM > DMR talkgroup menu item
#include "src/mmdvm/mmdvm_nxdn2dmr.h"   // NXDN > DMR talkgroup menu item
#include "src/system/system_dstardir.h"   // D-Star reflector list
#include "src/system/system_m17dir.h"     // M17 reflector list
#include "src/system/system_p25nxdndir.h" // P25 / NXDN reflector lists
#include "src/system/system_tgdir.h"      // BrandMeister talkgroup list (DMR, C4FM / NXDN > DMR)
#include "src/web/include/bm_servers.h"   // findKnownServer(): is the DMR master a BrandMeister one
// The saved YSF reflector number for the YSF menu; 0 when an FCS room is linked (its number is a room)
static uint32_t ysfListId() { return ysfOnFcs() ? 0 : ysfSettings.reflId; }
#include "src/services/service_mqtt.h"  // publishMqtt (battery), mqttApply (Services screen)
#include "src/services/service_telegram.h"
#include "src/system/system_watchlist.h"   // stars on the call screen
#include "src/system/text_logic.h"         // screenText(): letters the fonts do not have
#include "src/system/nets_logic.h"         // netLeft(): net reminder
#include "src/system/system_quiet.h"       // quiet hours: the screen stays dark
#include "src/system/system_bands.h"       // band conditions
#include "src/system/system_wifi.h"     // wifiRequestSwitch() (Wi-Fi networks screen)
#include "src/system/system_power.h"    // powerMode, powerModeName() (Power menu item)
#include <qrcode.h>                     // Web page (QR code) screen, bundled with the arduino-esp32 framework
#include "src/system/system_fwcheck.h"  // latest version on GitHub (Firmware update screen)
#include "src/system/system_fwupdate.h"
#include "src/web/handlers/web_handlers_config.h"   // applyConfigString() (Snapshots screen)
#include "src/web/handlers/web_handlers_snapshots.h"   // snapshotSaveFlash()
#include "src/web/include/timezones.h"              // TIME_ZONES (Time zone screen)
#include "src/web/handlers/web_handlers_bootlogos.h" // logo pack download (Boot logo screen)
#include "src/system/system_dmrfavs.h"             // DMR favourite talkgroups
#include "src/mmdvm/mmdvm_pocsag.h"                // Pager screen: send a page, what waits
#include "src/mmdvm/mmdvm_dapnet.h"                // Pager screen: received pages; POCSAG on / off
#include "src/mmdvm/pocsag_codec.h"                // POCSAG_RIC_MAX
#include "src/system/system_bmapi.h"               // static talkgroups (BrandMeister / TGIF Manager)
#include "src/services/system_espnow.h"            // UniversalMesh inbox / mesh info (UniversalMesh screen)
#include "src/display/tft_menu_wheel.h"     // menu style "Wheel"
#include "src/web/include/worldmap_svg.h"   // country outlines (map zoom), the same data as the web Live View
extern "C" {
#include "miniz.h"                           // ROM miniz: tinfl_decompress() (map zoom)
} // requestDeviceFirmwareUpdate() (Firmware update screen)
#include <esp_sleep.h>                  // empty battery: deep sleep, a button wakes it
#include <driver/gpio.h>
#include <driver/rtc_io.h>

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
extern String hotspotLatitude, hotspotLongitude;
extern volatile bool arduinoOtaUpdateActive;      extern volatile int arduinoOtaProgress;
extern volatile bool espFirmwareUpdateActive;     extern volatile int espFirmwareUpdateProgress;
extern volatile bool modemFirmwareUpdateActive;   extern volatile int modemFirmwareUpdateProgress;
extern volatile bool csvDownloadActive;           extern volatile int csvDownloadProgress;
extern volatile bool sqliteDownloadActive;        extern volatile int sqliteDownloadProgress;
extern volatile bool rebootPending;
extern volatile bool firmwareReadyMessageActive;
extern volatile bool espFirmwareReadyToFlash;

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
static volatile int requestedStep = -1;   // from the web interface, applied by the TFT task
static int lastOnStep = 0;                // brightness to return to when switched on again

static void setBacklight(uint8_t level) {
  if (BOARD.tftBacklightPin >= 0) ledcWrite(BOARD.tftBacklightPin, level);
}

// The last brightness that is not "off" is saved (NVS "tft_bright"), so the screen comes back at that
// level after a reboot. "Off" is never saved: the screen must not start blank. Saved 3 s after the
// last change (button / menu / web), so clicking through the levels writes the settings only once.
extern uint8_t tftBrightness;
static unsigned long brightnessChangedMs = 0;     // 0 = nothing to save
static void rememberBrightness() { brightnessChangedMs = millis(); }
static void brightnessSaveTick() {
  if (!brightnessChangedMs || millis() - brightnessChangedMs < 3000) return;
  brightnessChangedMs = 0;
  if (lastOnStep == tftBrightness || lastOnStep < 0 || lastOnStep > 2) return;
  extern void saveSettings();
  tftBrightness = lastOnStep;
  saveSettings();
}

// Snapshot for the web interface: the web server asks for a frame, the TFT task copies the next
// complete frame into this PSRAM buffer right after drawing it (no half-drawn frames / tearing).
static uint16_t *webSnapshot = nullptr;
static volatile bool snapshotRequested = false;
static volatile bool snapshotReady = false;

static void flush() {
  if (!canvas) return;
  canvas->flush();
  if (snapshotRequested && webSnapshot) {
    memcpy(webSnapshot, canvas->getFramebuffer(), (size_t)canvas->width() * canvas->height() * 2);
    snapshotRequested = false;
    snapshotReady = true;
  }
}

static void centerText(const String &text, int16_t y, uint8_t size, uint16_t colour) {
  g->setTextSize(size);
  g->setTextColor(colour);
  int16_t x = (g->width() - (int16_t)text.length() * 6 * size) / 2;
  g->setCursor(x < 0 ? 0 : x, y);
  g->print(text);
}

// LiPo state of charge from the voltage under load (hotspot ~150 mA). A LiPo is not linear: flat in
// the middle, steep at both ends, so a straight line (3.0/3.3 V - 4.2 V) shows far too much at the
// low end. Approximate discharge curve, interpolated between the points.
static int batteryPercent(float volts) {
  static const float V[]   = {3.30f, 3.45f, 3.55f, 3.65f, 3.73f, 3.80f, 3.87f, 3.95f, 4.05f, 4.15f};
  static const int   PCT[] = {0,     4,     10,    22,    38,    52,    65,    78,    90,    100};
  const int N = sizeof(PCT) / sizeof(PCT[0]);
  if (volts <= V[0]) return 0;
  if (volts >= V[N - 1]) return 100;
  for (int i = 1; i < N; i++) {
    if (volts < V[i])
      return PCT[i - 1] + (int)((volts - V[i - 1]) / (V[i] - V[i - 1]) * (PCT[i] - PCT[i - 1]));
  }
  return 100;
}

// Battery voltage: 16 ADC readings averaged (removes ADC noise), 1:2 divider on the board.
// Raw = as the ADC sees it; batteryVolts() = with this unit's calibration factor applied.
static float batteryCalFactor = 1.0f;    // NVS "hwcal"/"bat_cal", see the calibration section below
static float batteryVoltsRaw() {
  if (BOARD.batteryPin < 0) return 0;
  uint32_t sum = 0;
  for (int i = 0; i < 16; i++) sum += analogReadMilliVolts(BOARD.batteryPin);
  return sum / 16.0f * 2 / 1000.0f;
}
static float batteryVolts() { return batteryVoltsRaw() * batteryCalFactor; }

// Battery or USB indicator, right-aligned at (rightX, y), text size 1
// Returns the left x of what was drawn (rightX when nothing)
// The board has no USB sense line: "USB" is guessed from the voltage (the charger lifts it to ~4.4 V).
// Smoothed (moving average) with hysteresis, so it does not flip around 4.3 V when the battery is
// nearly full. A full battery on USB can still read ~4.2 V: then it shows 100 %, which is also true.
static const float USB_ON_V = 4.35f, USB_OFF_V = 4.25f;
static float batteryAvg = 0;
static bool  onUsb = false;

// No cell fitted (bare board on USB): the divider reads well under any real cell voltage. Shown as
// USB, no warnings, no shutdown.
static const float BAT_ABSENT_V = 2.60f;
static bool  batteryPresent = true;

// On the S3 the USB port itself says when a computer is on it (USB-Serial-JTAG start-of-frame
// timer, as Meshtastic does for boards without a VBUS pin), so a full cell on a computer port is
// never taken for battery. A wall charger sends no frames: there the voltage still decides.
#include <soc/soc_caps.h>
#if SOC_USB_SERIAL_JTAG_SUPPORTED
#include <driver/usb_serial_jtag.h>
static bool usbHostPlugged() { return usb_serial_jtag_is_connected(); }
#else
static bool usbHostPlugged() { return false; }
#endif

// RF transmit draws extra current and the cell sags for the duration (and a moment after), so the %
// would dip on every call and a calibration running during calls would average the sag in. Readings
// are skipped while the modem is on the air (dmrTxActive: every voice mode, set by the mode core;
// pocsagTxInProgress: POCSAG pages and CW ID) and for BAT_TX_RECOVER_MS after. Idea from
// fernandofatech's Community Edition fork (github.com/fernandofatech/esp32-mmdvm-hotspot-ce), 2026-12-10.
extern volatile bool pocsagTxInProgress;
static const unsigned long BAT_TX_RECOVER_MS = 3000;
static bool batteryTxBusy() {
  static unsigned long lastTxMs = 0;
  if (dmrTxActive || pocsagTxInProgress) { lastTxMs = millis(); return true; }
  return lastTxMs && millis() - lastTxMs < BAT_TX_RECOVER_MS;
}

static float batterySmoothed() {
  if (batteryAvg > 0 && batteryTxBusy()) return batteryAvg;   // transmitting: keep the last value
  float v = batteryVolts();
  batteryAvg = (batteryAvg <= 0) ? v : batteryAvg + (v - batteryAvg) * 0.1f;   // ~10 readings
  batteryPresent = batteryAvg >= BAT_ABSENT_V;
  if (!batteryPresent || usbHostPlugged()) onUsb = true;   // no cell: it can only be running on USB
  else if (!onUsb && batteryAvg > USB_ON_V) onUsb = true;
  else if (onUsb && batteryAvg < USB_OFF_V) onUsb = false;
  return batteryAvg;
}

// Backlight at the chosen step; with the battery saver on and no USB, "full" becomes "mid".
// From fernandofatech's Community Edition fork (his applyBacklight() and tftBatterySaver).
extern bool tftBatterySaver;            // setting (NVS "tft_batsave"), menu item "Battery saver"
extern bool tftBigCall;                 // setting (NVS "tft_bigcall"), menu item "Call screen": big text instead of the map
static int8_t backlightUsb = -1;        // onUsb when the backlight was last applied
static void applyBacklight() {
  int step = brightnessStep;
  if (tftBatterySaver && BOARD.hasBattery && !onUsb && step == 0) step = 1;
  backlightUsb = onUsb;
  setBacklight(BRIGHTNESS_STEPS[step]);
}

// Fixed 4-character slot (24 px), text right-aligned in it, so the icons left of it never move
static int16_t drawBattery(int16_t rightX, int16_t y) {
  const int16_t SLOT_W = 4 * 6;
  if (!BOARD.hasBattery) return rightX;
  float v = batteryAvg > 0 ? batteryAvg : batterySmoothed();   // sampled every 2 s in the task loop
  int pct = batteryPercent(v);
  String txt = onUsb ? String("USB") : String(pct) + "%";
  uint16_t colour = (onUsb || pct > 30) ? C_GREEN : (pct > 10 ? C_ORANGE : RGB565_RED);
  g->setTextSize(1);
  g->setTextColor(colour);
  g->setCursor(rightX - (int16_t)txt.length() * 6, y);
  g->print(txt);
  return rightX - SLOT_W;
}

// ---- Status icons (phone style), right to left before the battery: WiFi, network, modem ----------
// Each icon is 15 px wide, 14 px high, drawn with lines/rectangles (no bitmaps). Room for more later
// (e.g. Bluetooth): add a draw function and one line in drawStatusIcons().
extern bool dmrServerEspNow;
static const uint16_t C_ICON_OFF = RGB565(70, 85, 95);

static void iconWifi(int16_t x, int16_t y) {           // 4 signal bars from the RSSI (15 x 14)
  bool up = WiFi.status() == WL_CONNECTED;
  int rssi = up ? WiFi.RSSI() : -100;
  int bars = !up ? 0 : rssi > -55 ? 4 : rssi > -65 ? 3 : rssi > -75 ? 2 : 1;
  for (int i = 0; i < 4; i++) {
    int16_t h = 5 + i * 3;
    g->fillRect(x + i * 4, y + 14 - h, 3, h, i < bars ? C_GREEN : C_ICON_OFF);
  }
  if (!up) {                                            // cross: not connected
    g->drawLine(x + 9, y, x + 15, y + 6, RGB565_RED);
    g->drawLine(x + 15, y, x + 9, y + 6, RGB565_RED);
  }
}

// BrandMeister data arrows (15 x 14): ↑ RF → network (green, like the RX badge), ↓ network → RF
// (red, like the TX badge). Dim when connected and idle, bright while DMRD packets flow
// (last packet in that direction < DATA_LIT_MS ago). Grey = DMR off, orange = connecting.
static const unsigned long DATA_LIT_MS = 200;
static bool dataFlowing(unsigned long lastMs) { return lastMs != 0 && millis() - lastMs < DATA_LIT_MS; }

static void iconNetwork(int16_t x, int16_t y, bool upActive, bool downActive) {
  uint16_t upC, downC;
  if (!modeDmrEnabled) {
    upC = downC = C_ICON_OFF;
  } else if (!(dmrLoggedIn || dmrServerEspNow)) {
    upC = downC = C_ORANGE;
  } else {
    upC   = upActive   ? RGB565(60, 230, 90)  : RGB565(25, 90, 40);    // bright / dim green
    downC = downActive ? RGB565(255, 60, 60)  : RGB565(100, 30, 30);   // bright / dim red
  }
  // up arrow (left): RF → network
  g->fillTriangle(x + 3, y, x, y + 5, x + 6, y + 5, upC);
  g->fillRect(x + 2, y + 5, 3, 9, upC);
  // down arrow (right): network → RF
  g->fillRect(x + 10, y, 3, 9, downC);
  g->fillTriangle(x + 11, y + 14, x + 8, y + 9, x + 14, y + 9, downC);
}

static void iconModem(int16_t x, int16_t y) {           // radio mast with waves (15 x 14)
  bool ok = modemPresent;
  uint16_t c = !mmdvmReady ? C_ICON_OFF : ok ? C_GREEN : RGB565(220, 50, 50);
  int16_t cx = x + 7;
  g->fillRect(cx - 1, y + 6, 2, 8, c);                  // mast
  g->fillCircle(cx, y + 5, 2, c);                       // top
  // inner waves (just around the top) and outer waves, left and right
  auto wave = [&](int16_t dx, int16_t bulge, int16_t top, int16_t bottom) {   // ( or ) shape
    int16_t mid = (top + bottom) / 2;
    g->drawLine(cx + dx, y + top, cx + dx + bulge, y + mid, c);
    g->drawLine(cx + dx + bulge, y + mid, cx + dx, y + bottom, c);
  };
  wave(-4, -1, 2, 8);  wave(4, 1, 2, 8);                // inner waves
  wave(-6, -2, 0, 10); wave(6, 2, 0, 10);               // outer waves
  if (mmdvmReady && !ok) {                              // slash: no modem
    g->drawLine(x, y + 14, x + 14, y, RGB565_WHITE);
    g->drawLine(x + 1, y + 14, x + 15, y, RGB565_WHITE);
  }
}

static void iconMail(int16_t x, int16_t y, uint16_t c) {   // envelope (15 x 11): unread mesh messages
  g->fillRoundRect(x, y + 2, 15, 11, 1, c);
  g->drawLine(x + 1, y + 3, x + 7, y + 8, C_BG);          // flap
  g->drawLine(x + 13, y + 3, x + 7, y + 8, C_BG);
}

// Draws the icons right-aligned ending at rightX; returns their left x
static void iconClock(int16_t x, int16_t y, uint16_t c) {  // clock (13 x 13): quiet hours
  g->drawCircle(x + 6, y + 6, 6, c);
  g->drawFastVLine(x + 6, y + 2, 5, c);
  g->drawFastHLine(x + 6, y + 6, 4, c);
}

static int16_t drawStatusIcons(int16_t rightX, int16_t y) {
  bool upActive = dataFlowing(dmrLastNetTxMs);
  bool downActive = dataFlowing(dmrLastNetRxMs);
  int16_t x = rightX - 15;
  iconWifi(x, y);                          x -= 20;
  iconNetwork(x, y, upActive, downActive); x -= 20;
  iconModem(x, y);
  return x;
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

// Custom boot logo: the same /bootlogo.bin as the OLED (LittleFS, 128x64, 1 bit per pixel, MSB first,
// row by row, 1024 bytes; chosen with the monitor icon in the file browser). Drawn 2x (256x128).
// Only needed on the boot screen: PSRAM (heap without PSRAM), freed by freeBootLogos() after it. It used to
// be a static array that kept 1 KB of internal RAM for good.
static const size_t BOOT_LOGO_BYTES = 1024;
static uint8_t *bootLogo = nullptr;
static int      bootLogoState = -1;          // -1 = not checked yet, 0 = none, 1 = loaded

static bool loadBootLogo() {
  if (bootLogoState < 0) {
    bootLogoState = 0;
    File f = LittleFS.open("/bootlogo.bin", "r");
    if (f && f.size() == BOOT_LOGO_BYTES) {
      bootLogo = (uint8_t *)ps_malloc(BOOT_LOGO_BYTES);
      if (!bootLogo) bootLogo = (uint8_t *)malloc(BOOT_LOGO_BYTES);
      if (bootLogo && f.read(bootLogo, BOOT_LOGO_BYTES) == BOOT_LOGO_BYTES) {
        bootLogoState = 1;
        addLogMessage("[TFT Task] Custom boot logo loaded from LittleFS");
      } else {
        free(bootLogo);
        bootLogo = nullptr;
      }
    }
    if (f) f.close();
  }
  return bootLogoState == 1;
}

// Colour boot logo: /bootlogo_tft.bin from tools/make_tft_logo.py ("TL01", width, height, RLE RGB565
// [count][lo][hi]), 320x170. Read once into PSRAM. Chosen with the same monitor icon in the file browser.
static uint8_t *tftLogo = nullptr;
static size_t   tftLogoLen = 0;
static int      tftLogoState = -1;          // -1 = not checked yet, 0 = none / invalid, 1 = loaded

static bool loadTftLogo() {
  if (tftLogoState >= 0) return tftLogoState == 1;
  tftLogoState = 0;
  File f = LittleFS.open("/bootlogo_tft.bin", "r");
  if (!f) return false;
  size_t len = f.size();
  uint8_t hdr[8];
  if (len > 8 && len < 120000 && f.read(hdr, 8) == 8 && memcmp(hdr, "TL01", 4) == 0 &&
      (hdr[4] | (hdr[5] << 8)) == g->width() && (hdr[6] | (hdr[7] << 8)) == g->height()) {
    tftLogoLen = len - 8;
    tftLogo = (uint8_t *)ps_malloc(tftLogoLen);
    if (tftLogo && f.read(tftLogo, tftLogoLen) == tftLogoLen) {
      tftLogoState = 1;
      addLogMessage("[TFT Task] Colour boot logo loaded from LittleFS (" + String(len) + " bytes)");
    } else if (tftLogo) {
      free(tftLogo);
      tftLogo = nullptr;
    }
  } else {
    addLogMessage("[TFT Task] /bootlogo_tft.bin is not a valid colour logo (make it with tools/make_tft_logo.py)");
  }
  f.close();
  return tftLogoState == 1;
}

static void drawRleLogo(const uint8_t *data, size_t len) {   // RLE RGB565 body of a "TL01" file
  const int w = g->width(), total = g->width() * g->height();
  int px = 0;
  for (size_t i = 0; i + 2 < len && px < total; i += 3) {
    int run = data[i];
    uint16_t colour = data[i + 1] | (data[i + 2] << 8);
    while (run > 0 && px < total) {                    // a run may continue on the next row
      int col = px % w, n = min(run, w - col);
      g->drawFastHLine(col, px / w, n, colour);
      px += n;
      run -= n;
    }
  }
}

static void drawTftLogo() { drawRleLogo(tftLogo, tftLogoLen); }

static void drawBootScreen(const char *line) {
  g->fillScreen(C_BG);
  if (loadTftLogo()) {                               // 1. colour logo, full screen + bottom strip
    drawTftLogo();
    g->fillRect(0, g->height() - 20, g->width(), 20, C_BG);   // two lines of 8 px in the 20 px strip
    if (line[0]) {
      centerText(String("PD2EMC & PD8JO  ") + firmwareVersion, g->height() - 19, 1, C_ORANGE);
      centerText(line, g->height() - 9, 1, C_MUTED);
    } else {
      centerText(String("PD2EMC & PD8JO  ") + firmwareVersion, g->height() - 14, 1, C_ORANGE);
    }
  } else if (loadBootLogo()) {                       // 2. OLED logo (1 bit) at 2x
    const int16_t ox = (g->width() - 256) / 2, oy = 4;
    for (int y = 0; y < 64; y++)
      for (int x = 0; x < 128; x++)
        if (bootLogo[y * 16 + (x >> 3)] & (0x80 >> (x & 7)))
          g->fillRect(ox + x * 2, oy + y * 2, 2, 2, RGB565_WHITE);
    centerText("PD2EMC & PD8JO  " + firmwareVersion, 140, 1, C_ORANGE);
    centerText(line, 156, 1, C_DIM);
  } else {                                           // 3. text boot screen
    centerText("ESP32 MMDVM Hotspot", 30, 2, RGB565_WHITE);
    centerText("PD2EMC & PD8JO", 62, 2, C_ORANGE);
    centerText(firmwareVersion, 100, 1, C_MUTED);
    centerText(String(BOARD.name), 116, 1, C_MUTED);
    centerText(line, 146, 1, C_DIM);
  }
  flush();
}

// The boot screen is over: both logos are never drawn again (they load again if it ever is)
static void freeBootLogos() {
  free(bootLogo);
  bootLogo = nullptr;
  bootLogoState = -1;
  free(tftLogo);
  tftLogo = nullptr;
  tftLogoLen = 0;
  tftLogoState = -1;
}

// New logo from the web interface (Boot Screen Maker, file browser) or removed: the TFT task drops the
// copies in PSRAM and reads the files again; with preview it shows the boot screen for 3 s.
// From fernandofatech's CE fork.
static volatile bool bootLogoReload = false;
static volatile unsigned long bootPreviewUntil = 0;

void tftReloadBootLogo(bool preview) {
  bootLogoReload = true;                       // first: the task reloads before it shows the preview
  if (preview) bootPreviewUntil = millis() + 3000;
}

static void applyBootLogoReload() {            // TFT task only (it owns the buffers and the display)
  if (!bootLogoReload) return;
  bootLogoReload = false;
  freeBootLogos();                             // read again at the next drawBootScreen()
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
  freeBootLogos();
}

// State badge centred in the top bar (Pi-Star style). Returns its left x.
//   TX      = hotspot transmitting on RF (network traffic, e.g. a call on TG 91)
//   RX      = hotspot receiving the user's radio (RF → network)
//   STARTING = no answer from the modem yet, the start-up still tries (init, quick retries)
//   NO MODEM = the modem gave no answer at init and the retries (not connected / wrong pins in Modem Settings)
//   IDLE    = connected, nobody talking;  OFFLINE = DMR enabled but not logged in (YSF: no reflector linked)
static int16_t drawStateBadge(bool live, bool fromRf, bool draw) {
  const char *state;
  uint16_t bg, fg;
  if (live && fromRf) {
    state = "RX";      bg = RGB565(40, 170, 80);   fg = RGB565_WHITE;
  } else if (live) {
    state = "TX";      bg = RGB565(230, 40, 40);   fg = RGB565_WHITE;
  } else if (modemSearching()) {                  // not answered yet, the start-up still tries
    state = "STARTING"; bg = C_ORANGE;             fg = RGB565_BLACK;
  } else if (mmdvmReady && !modemPresent) {
    state = "NO MODEM"; bg = RGB565(220, 50, 50);  fg = RGB565_WHITE;
  } else if ((modeDmrEnabled && !dmrLoggedIn) || (mmdvmActiveMode == MMDVM_MODE_YSF && !ysfLinked())) {
    state = "OFFLINE"; bg = C_ORANGE;              fg = RGB565_BLACK;
  } else {
    state = "IDLE";    bg = RGB565(60, 75, 85);    fg = RGB565_WHITE;
  }
  int16_t w = (int16_t)strlen(state) * 12 + 12;
  int16_t x = g->width() / 2 - w / 2;
  if (draw) {
    g->fillRoundRect(x, 2, w, 16, 4, bg);
    g->setTextSize(2);
    g->setTextColor(fg);
    g->setCursor(x + 6, 3);
    g->print(state);
  }
  return x;
}

// State for the badge on the normal screens: live call (network → TX, own radio → RX) or POCSAG (TX)
static void currentAirState(bool &live, bool &fromRf) {
  DmrCallInfo call = getDmrCallInfo();
  live = call.active || getPocsagTxInfo().active;
  fromRf = call.active && !call.fromNetwork;
}

// Top bar, the same on every screen except the left text (a page title here; the call screen
// prints the station callsign instead via the same layout) - state badge (TX / IDLE / OFFLINE),
// battery and status icons always shown, so they're visible no matter which screen you're on.
// A title is never cut: too long for the large letters next to the badge -> narrower ones. Keep titles
// short (8 letters fit next to every badge, 10 next to IDLE).
static int16_t u8W(const String &s);           // below, with the big text call screen
static void drawHeader(String title) {
  title.replace(" > ", ">");                   // cross modes: "C4FM>DMR"
  g->drawFastHLine(0, 20, g->width(), RGB565(30, 55, 70));   // page colour + divider, like the call screen
  bool live, fromRf;
  currentAirState(live, fromRf);
  int16_t badgeX = drawStateBadge(live, fromRf, true);
  int16_t batteryLeft = drawBattery(g->width() - 6, 7);
  int16_t iconsLeft = drawStatusIcons(batteryLeft - 6, 3);
  // Unread UniversalMesh messages: envelope, red with an unread 112, blue with an unread Home message, else orange. Next to the icons when
  // the state badge leaves room (it is centred), otherwise left of the badge (the title gets shorter).
  int16_t titleRight = badgeX, freeRight = iconsLeft;
  if (espnowMeshReady() && espnowInboxUnread() > 0) {
    uint16_t c = espnowInboxUnread112() ? RGB565(230, 40, 40) : espnowInboxUnreadHome() ? RGB565(60, 150, 255) : C_ORANGE;
    int16_t badgeRight = g->width() - badgeX;
    int16_t ex = iconsLeft - 20;
    if (ex < badgeRight + 3) { ex = badgeX - 19; titleRight = ex; }
    else freeRight = ex;
    iconMail(ex, 3, c);
  }
  // Quiet hours: a clock, grey when they are switched on, yellow while it is quiet. In the same place as the
  // envelope, or left of it; left of the badge only when the title keeps its large letters, else not at all
  if (quietHoursGet().on) {
    int16_t qx = freeRight - 16;
    if (qx < g->width() - badgeX + 2) {
      qx = titleRight - 16;
      if ((int)title.length() * 12 - 2 <= qx - 12) titleRight = qx;
      else qx = -1;
    }
    if (qx >= 0) iconClock(qx, 3, quietHoursNow() ? RGB565(255, 200, 0) : RGB565(120, 135, 145));
  }
  int16_t room = titleRight - 12;
  g->setTextColor(RGB565_WHITE);
  if ((int)title.length() * 12 - 2 <= room) {
    g->setTextSize(2);
    g->setCursor(6, 3);
    g->print(title);
    return;
  }
  g->setTextSize(1);
  g->setFont(u8g2_font_helvB14_tf);
  bool fits = u8W(title) <= room;
  if (!fits) { g->setFont(u8g2_font_helvR10_tf); fits = u8W(title) <= room; }
  if (fits) {
    g->setCursor(6, 16);
    g->print(title);
    g->setFont((const GFXfont *)nullptr);
  } else {                                     // the small 6x8 letters
    g->setFont((const GFXfont *)nullptr);
    g->setCursor(6, 7);
    g->print(title.substring(0, max(1, room / 6)));
  }
  g->setTextSize(2);                           // as after a large title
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

// Page 2: status
static void drawStatusPage() {
  g->fillScreen(C_BG);
  String title = userCallsign.length() ? userCallsign : String("NOCALL");
  drawHeader(title);

  // DMR network
  g->setTextSize(1);
  g->setTextColor(C_MUTED);
  g->setCursor(6, 28);
  bool ysfActive = mmdvmActiveMode == MMDVM_MODE_YSF;
  g->print(ysfActive ? "YSF REFLECTOR" : "DMR NETWORK");
  g->setTextSize(2);
  g->setCursor(6, 40);
  if (ysfActive) {
    g->setTextColor(ysfLinked() ? C_GREEN : C_ORANGE);
    g->print(ysfLinked() ? "LINKED" : ysfLinkStateName(ysfLinkState()));
  } else if (!modeDmrEnabled) {
    g->setTextColor(C_DIM);
    g->print("DMR off");
  } else if (dmrLoggedIn) {
    g->setTextColor(C_GREEN);
    g->print("CONNECTED");
  } else if (dmrAuthRefused()) {                    // from fernandofatech's CE fork
    g->setTextColor(RGB565(255, 90, 80));
    g->print("WRONG PASSWORD");
  } else {
    g->setTextColor(C_ORANGE);
    g->print("connecting...");
  }
  g->setTextSize(1);
  g->setTextColor(C_MUTED);
  g->setCursor(6, 60);
  if (ysfActive) g->print(String(ysfSettings.reflName) + (ysfSettings.reflHost[0] ? String("  ") + ysfSettings.reflHost : String("")));
  else g->print(dmrServer.substring(0, 50));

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
  centerText("Turn=pages  Hold=menu", g->height() - 11, 1, C_DIM);
  flush();
}

// Page 3: system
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
  centerText("Push=menu  Hold=main screen", g->height() - 24, 1, C_DIM);
  flush();
}

// --------------------------------- DMR call screen with world map ------------------------------
// Layout based on André's (Brazil) mockup, adapted to 320x170. Map + country positions: Natural Earth
// (public domain), generated into worldmap_data.h by tools/make_worldmap.py.

static const int16_t MAP_X = 4, MAP_Y = 26;
static const uint16_t C_GRID = RGB565(30, 55, 70);
static const uint16_t C_LAND = RGB565(70, 120, 135);

// The part of the world the map shows, in (lon, -lat) degrees like the web Live View's viewBox: the whole
// world (the default, the same projection as the bitmap) or a zoomed box (mapZoomFor() below).
static const float VIEW_WORLD[4] = {-180.0f, -WORLDMAP_LAT_TOP, 360.0f, WORLDMAP_LAT_TOP - WORLDMAP_LAT_BOTTOM};
static float mapView[4] = {-180.0f, -WORLDMAP_LAT_TOP, 360.0f, WORLDMAP_LAT_TOP - WORLDMAP_LAT_BOTTOM};

static void mapProject(float lat, float lon, float &x, float &y) {
  float cx = mapView[0] + mapView[2] / 2;
  while (lon - cx > 180.0f) lon -= 360.0f;            // the copy of the point nearest the view
  while (cx - lon > 180.0f) lon += 360.0f;
  x = MAP_X + (lon - mapView[0]) / mapView[2] * WORLDMAP_W;
  y = MAP_Y + (-lat - mapView[1]) / mapView[3] * WORLDMAP_H;
}

static bool mapOnMap(float x, float y) {
  return x >= MAP_X && x < MAP_X + WORLDMAP_W && y >= MAP_Y && y < MAP_Y + WORLDMAP_H;
}

static bool mapInside(float lat) {
  return lat <= WORLDMAP_LAT_TOP && lat >= WORLDMAP_LAT_BOTTOM;
}

// Land with soft borders (a darker shade where the country changes) and, optionally, one country lit up
// in the call colour. The country of each pixel is run-length encoded (WORLDMAP_CRLE); a row is decoded
// into a small buffer next to the previous one, so a border is found by looking left and up. Drawn only
// when the screen is redrawn, in the same draw calls as before. From fernandofatech's Community Edition
// fork (CE commit 228da23), all credit to him. Returns the number of lit pixels.
static const uint16_t C_BORDER = RGB565(44, 80, 92);

static int drawWorldMap(const char *litIso = nullptr, uint16_t litCol = 0, uint16_t litEdge = 0) {
  for (int lon = -180; lon <= 180; lon += 30) {
    float x, y; mapProject(0, lon, x, y);
    g->drawFastVLine((int16_t)x, MAP_Y, WORLDMAP_H, C_GRID);
  }
  for (int lat = 60; lat >= -60; lat -= 30) {
    float x, y; mapProject(lat, 0, x, y);
    g->drawFastHLine(MAP_X, (int16_t)y, WORLDMAP_W, C_GRID);
  }
  uint8_t lit = 0;
  int litPixels = 0;
  if (litIso && litIso[0])
    for (int i = 0; i < WORLDMAP_NCOUNTRY; i++)
      if (WORLDMAP_CISO[i][0] == litIso[0] && WORLDMAP_CISO[i][1] == litIso[1]) { lit = i + 1; break; }
  uint8_t prev[WORLDMAP_W], cur[WORLDMAP_W];
  memset(prev, 0, sizeof(prev));
  size_t k = 0;
  for (int row = 0; row < WORLDMAP_H; row++) {
    for (int col = 0; col < WORLDMAP_W && k + 1 < sizeof(WORLDMAP_CRLE); k += 2) {
      int n = min((int)WORLDMAP_CRLE[k], WORLDMAP_W - col);
      memset(cur + col, WORLDMAP_CRLE[k + 1], n);
      col += n;
    }
    int runStart = -1;
    uint16_t runCol = 0;
    for (int col = 0; col <= WORLDMAP_W; col++) {
      uint16_t c = 0;
      if (col < WORLDMAP_W && cur[col]) {
        uint8_t id = cur[col];
        bool edge = (col > 0 && cur[col - 1] && cur[col - 1] != id) || (prev[col] && prev[col] != id);
        if (lit && id == lit) litPixels++;
        c = (lit && id == lit) ? (edge ? litEdge : litCol) : (edge && id != 255 ? C_BORDER : C_LAND);
      }
      if (runStart >= 0 && c != runCol) {
        g->drawFastHLine(MAP_X + runStart, MAP_Y + row, col - runStart, runCol);
        runStart = -1;
      }
      if (c && runStart < 0) { runStart = col; runCol = c; }
    }
    memcpy(prev, cur, sizeof(prev));
  }
  return litPixels;
}


// ---- Map zoom: the country outlines of the web Live View, drawn on the TFT ---------------------------
// When home and the caller are close (the same region), the whole-world map puts both dots next to each
// other; then the map zooms to fit both and the caller's whole country, as the web Live View does (its
// zoom rules: computeZoomBox() in live_js.h; country box and same-country zoom after fernandofatech's
// CE fork). The outlines are the ones already in the firmware for the Live View (worldmap_svg.h,
// Natural Earth 1:110m, gzipped): unpacked once with the ROM's miniz into PSRAM, kept as points in
// 1/100 degree, the text freed. The zoomed map is drawn into its own buffer, redrawn only when the view
// or the lit country changes. Anything failing: the world map as before.
struct MzRing { uint32_t first; uint16_t count; int16_t box[4]; float area; };   // box: x0, y0, x1, y1 (1/100 deg)
struct MzCountry { char iso[2]; uint16_t firstRing, rings; };
static int16_t   *mzPts = nullptr;          // x, y pairs: lon * 100, -lat * 100
static MzRing    *mzRings = nullptr;
static MzCountry *mzCountries = nullptr;
static int mzNCountries = 0, mzState = -1;  // -1 = not loaded yet, 0 = failed, 1 = ready
static uint16_t *mzBuf = nullptr;           // WORLDMAP_W x WORLDMAP_H, the zoomed map
static float mzBufView[4] = {0, 0, 0, 0};
static char mzBufIso[3] = "";
static uint16_t mzBufLit = 0;

static bool mzLoad() {
  if (mzState >= 0) return mzState == 1;
  mzState = 0;
  unsigned long t0 = millis();
  const uint8_t *gz = WORLDMAP_JS_GZ;
  size_t gzLen = WORLDMAP_JS_GZ_LEN;
  if (gzLen < 18 || gz[0] != 0x1f || gz[1] != 0x8b || gz[2] != 8) return false;
  size_t pos = 10;                                      // gzip header, optional fields (RFC 1952)
  uint8_t flg = gz[3];
  if (flg & 4) pos += 2 + (gz[pos] | (gz[pos + 1] << 8));
  if (flg & 8) while (pos < gzLen && gz[pos++]) {}
  if (flg & 16) while (pos < gzLen && gz[pos++]) {}
  if (flg & 2) pos += 2;
  size_t textLen = gz[gzLen - 4] | (gz[gzLen - 3] << 8) | (gz[gzLen - 2] << 16) | ((size_t)gz[gzLen - 1] << 24);
  char *text = (char *)ps_malloc(textLen + 1);
  tinfl_decompressor *dec = (tinfl_decompressor *)ps_malloc(sizeof(tinfl_decompressor));
  bool ok = false;
  if (text && dec) {
    tinfl_init(dec);
    size_t inBytes = gzLen - pos - 8, outBytes = textLen;
    ok = tinfl_decompress(dec, gz + pos, &inBytes, (uint8_t *)text, (uint8_t *)text, &outBytes,
                          TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF) == TINFL_STATUS_DONE && outBytes == textLen;
  }
  free(dec);
  if (!ok) { free(text); addLogMessage("[TFT Task] Map zoom: could not unpack the outlines"); return false; }
  text[textLen] = 0;
  // Count first: countries ("XX":"), rings (M), points (commas)
  int nc = 0, nr = 0, np = 0;
  for (size_t i = 0; i < textLen; i++) {
    char c = text[i];
    if (c == 'M') nr++;
    else if (c == ',') np++;
    else if (c == ':' && i >= 3 && text[i - 1] == '"' && text[i - 4] == '"') nc++;
  }
  mzPts = (int16_t *)ps_malloc((size_t)np * 4);
  mzRings = (MzRing *)ps_malloc((size_t)nr * sizeof(MzRing));
  mzCountries = (MzCountry *)ps_malloc((size_t)nc * sizeof(MzCountry));
  if (!mzPts || !mzRings || !mzCountries) {
    free(text); free(mzPts); free(mzRings); free(mzCountries);
    mzPts = nullptr; mzRings = nullptr; mzCountries = nullptr;
    return false;
  }
  int ci = -1, ri = -1;
  uint32_t pi = 0;
  const char *q = text;
  while (*q) {
    if (q[0] == '"' && q[1] && q[2] && q[3] == '"' && q[4] == ':' && ci + 1 < nc) {   // "XX": a new country
      ci++;
      mzCountries[ci] = {{q[1], q[2]}, (uint16_t)(ri + 1), 0};
      q += 5;
      continue;
    }
    if (*q == 'M' && ci >= 0 && ri + 1 < nr) {          // a new ring
      ri++;
      mzRings[ri] = {pi, 0, {32767, 32767, -32768, -32768}, 0};
      mzCountries[ci].rings++;
      q++;
    }
    if (ri >= 0 && (*q == '-' || (*q >= '0' && *q <= '9')) && pi < (uint32_t)np) {     // "x,y"
      char *e;
      float x = strtof(q, &e);
      if (*e != ',') { q = e; continue; }
      float y = strtof(e + 1, &e);
      q = e;
      int16_t ix = (int16_t)lroundf(x * 100), iy = (int16_t)lroundf(y * 100);
      mzPts[pi * 2] = ix; mzPts[pi * 2 + 1] = iy;
      MzRing &r = mzRings[ri];
      r.count++;
      pi++;
      if (ix < r.box[0]) r.box[0] = ix;
      if (iy < r.box[1]) r.box[1] = iy;
      if (ix > r.box[2]) r.box[2] = ix;
      if (iy > r.box[3]) r.box[3] = iy;
      continue;
    }
    q++;
  }
  free(text);
  mzNCountries = ci + 1;
  for (int r = 0; r <= ri; r++) {                       // ring area (shoelace), for the country box
    const MzRing &g0 = mzRings[r];
    float a = 0;
    for (uint16_t i = 0; i < g0.count; i++) {
      uint32_t j = g0.first + i, k = g0.first + (i + 1) % g0.count;
      a += (float)mzPts[j * 2] * mzPts[k * 2 + 1] - (float)mzPts[k * 2] * mzPts[j * 2 + 1];
    }
    mzRings[r].area = fabsf(a) / 2;
  }
  mzState = 1;
  addLogMessage("[TFT Task] Map zoom: " + String(mzNCountries) + " countries, " + String(ri + 1) + " rings, " +
                String(pi) + " points (" + String(millis() - t0) + " ms)");
  return true;
}

static const MzCountry *mzFind(const char *iso) {
  if (!iso || !iso[0]) return nullptr;
  for (int i = 0; i < mzNCountries; i++)
    if (mzCountries[i].iso[0] == iso[0] && mzCountries[i].iso[1] == iso[1]) return &mzCountries[i];
  return nullptr;
}

// Box (degrees, x0 y0 x1 y1) of a country's significant pieces (>= 20 % of its largest), each moved
// next to lonRef - so Alaska or Russia is not cut off. Same idea as countryBox() in live_js.h / the CE fork.
static bool mzCountryBox(const MzCountry *c, float lonRef, float box[4]) {
  if (!c) return false;
  float big = 0;
  for (int r = 0; r < c->rings; r++) big = max(big, mzRings[c->firstRing + r].area);
  bool have = false;
  for (int r = 0; r < c->rings; r++) {
    const MzRing &g0 = mzRings[c->firstRing + r];
    if (g0.area < big * 0.2f) continue;
    float b0 = g0.box[0] / 100.0f, b1 = g0.box[1] / 100.0f, b2 = g0.box[2] / 100.0f, b3 = g0.box[3] / 100.0f;
    float k = roundf((lonRef - (b0 + b2) / 2) / 360.0f) * 360.0f;
    if (!have) { box[0] = b0 + k; box[1] = b1; box[2] = b2 + k; box[3] = b3; have = true; }
    else { box[0] = min(box[0], b0 + k); box[1] = min(box[1], b1); box[2] = max(box[2], b2 + k); box[3] = max(box[3], b3); }
  }
  return have;
}

static float angularSepDeg(float lat1, float lon1, float lat2, float lon2) {
  float a1 = radians(lat1), a2 = radians(lat2), d = radians(lon2 - lon1);
  return degrees(acosf(constrain(sinf(a1) * sinf(a2) + cosf(a1) * cosf(a2) * cosf(d), -1.0f, 1.0f)));
}

// The view for home + caller, or false = the whole world (far apart, or no outlines). The rules and
// numbers of computeZoomBox() in live_js.h.
static bool mapZoomFor(float oLat, float oLon, float cLat, float cLon, const char *iso, float view[4]) {
  const float THRESHOLD = 40, MIN_SPAN = 12, PADDING = 2.4f, SAME_PADDING = 1.3f, SAME_MIN_SPAN = 3;
  const float aspect = (float)WORLDMAP_W / WORLDMAP_H;
  if (angularSepDeg(oLat, oLon, cLat, cLon) > THRESHOLD || !mzLoad()) return false;
  float lon2 = cLon;
  if (fabsf(lon2 - oLon) > 180) lon2 += lon2 < oLon ? 360 : -360;
  float minX = min(oLon, lon2), maxX = max(oLon, lon2), minY = min(-oLat, -cLat), maxY = max(-oLat, -cLat);
  float cb[4];
  bool same = false;
  if (mzCountryBox(mzFind(iso), lon2, cb)) {
    minX = min(minX, cb[0]); minY = min(minY, cb[1]); maxX = max(maxX, cb[2]); maxY = max(maxY, cb[3]);
    float ob[4];                                        // home inside the caller's country (its box)
    same = mzCountryBox(mzFind(iso), oLon, ob) && oLon >= ob[0] && oLon <= ob[2] && -oLat >= ob[1] && -oLat <= ob[3];
  }
  float cx = (minX + maxX) / 2, cy = (minY + maxY) / 2, sx;
  if (same) sx = max(max(maxX - minX, SAME_MIN_SPAN) * SAME_PADDING, max(maxY - minY, SAME_MIN_SPAN / aspect) * SAME_PADDING * aspect);
  else      sx = max(max(maxX - minX, MIN_SPAN) * PADDING, max(maxY - minY, MIN_SPAN / aspect) * PADDING * aspect);
  view[0] = cx - sx / 2; view[1] = cy - sx / aspect / 2; view[2] = sx; view[3] = sx / aspect;
  return true;
}

// Line into the map buffer (borders)
static void mzLine(int x0, int y0, int x1, int y1, uint16_t c) {
  int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1, dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1, err = dx + dy;
  if (dx > 2 * WORLDMAP_W || -dy > 2 * WORLDMAP_H) return;   // nonsense (a wrapped edge): skip
  for (;;) {
    if (x0 >= 0 && x0 < WORLDMAP_W && y0 >= 0 && y0 < WORLDMAP_H) mzBuf[y0 * WORLDMAP_W + x0] = c;
    if (x0 == x1 && y0 == y1) break;
    int e2 = 2 * err;
    if (e2 >= dy) { err += dy; x0 += sx; }
    if (e2 <= dx) { err += dx; y0 += sy; }
  }
}

// One country into the buffer, at a longitude shift (-360 / 0 / +360): even-odd scanline fill of all its
// rings, then their outlines. Returns the filled pixels.
static int mzDrawCountry(const MzCountry &c, float shift, uint16_t fill, uint16_t edge) {
  const float sx = WORLDMAP_W / mapView[2], sy = WORLDMAP_H / mapView[3];
  float bx0 = 1e9, by0 = 1e9, bx1 = -1e9, by1 = -1e9;   // country box in pixels: skip it when outside
  for (int r = 0; r < c.rings; r++) {
    const MzRing &g0 = mzRings[c.firstRing + r];
    bx0 = min(bx0, (g0.box[0] / 100.0f + shift - mapView[0]) * sx); bx1 = max(bx1, (g0.box[2] / 100.0f + shift - mapView[0]) * sx);
    by0 = min(by0, (g0.box[1] / 100.0f - mapView[1]) * sy);         by1 = max(by1, (g0.box[3] / 100.0f - mapView[1]) * sy);
  }
  if (bx1 < 0 || by1 < 0 || bx0 >= WORLDMAP_W || by0 >= WORLDMAP_H) return 0;
  int filled = 0;
  int y0 = max(0, (int)floorf(by0)), y1 = min(WORLDMAP_H - 1, (int)ceilf(by1));
  static float xs[256];
  for (int y = y0; y <= y1; y++) {
    float yc = y + 0.5f;
    int n = 0;
    for (int r = 0; r < c.rings && n < 256; r++) {
      const MzRing &g0 = mzRings[c.firstRing + r];
      if ((g0.box[1] / 100.0f - mapView[1]) * sy > yc || (g0.box[3] / 100.0f - mapView[1]) * sy < yc) continue;
      for (uint16_t i = 0; i < g0.count && n < 256; i++) {
        uint32_t a = g0.first + i, b = g0.first + (i + 1) % g0.count;
        float ay = (mzPts[a * 2 + 1] / 100.0f - mapView[1]) * sy, by = (mzPts[b * 2 + 1] / 100.0f - mapView[1]) * sy;
        if ((ay > yc) == (by > yc)) continue;
        float ax = (mzPts[a * 2] / 100.0f + shift - mapView[0]) * sx, bx = (mzPts[b * 2] / 100.0f + shift - mapView[0]) * sx;
        xs[n++] = ax + (yc - ay) / (by - ay) * (bx - ax);
      }
    }
    for (int i = 1; i < n; i++) for (int j = i; j > 0 && xs[j] < xs[j - 1]; j--) { float t = xs[j]; xs[j] = xs[j - 1]; xs[j - 1] = t; }
    for (int i = 0; i + 1 < n; i += 2) {
      int xa = max(0, (int)lroundf(xs[i])), xb = min(WORLDMAP_W - 1, (int)lroundf(xs[i + 1]) - 1);
      for (int x = xa; x <= xb; x++) mzBuf[y * WORLDMAP_W + x] = fill;
      if (xb >= xa) filled += xb - xa + 1;
    }
  }
  for (int r = 0; r < c.rings; r++) {                   // outlines (the borders between countries)
    const MzRing &g0 = mzRings[c.firstRing + r];
    for (uint16_t i = 0; i < g0.count; i++) {
      uint32_t a = g0.first + i, b = g0.first + (i + 1) % g0.count;
      mzLine((int)floorf((mzPts[a * 2] / 100.0f + shift - mapView[0]) * sx), (int)floorf((mzPts[a * 2 + 1] / 100.0f - mapView[1]) * sy),
             (int)floorf((mzPts[b * 2] / 100.0f + shift - mapView[0]) * sx), (int)floorf((mzPts[b * 2 + 1] / 100.0f - mapView[1]) * sy), edge);
    }
  }
  return filled;
}

// Zoomed map (mapView) with one country lit; drawn into mzBuf only when something changed. Returns the
// lit pixels (as drawWorldMap()), -1 = could not draw (the caller falls back to the world map).
static int mzLitPixels = 0;
static int drawZoomedMap(const char *litIso, uint16_t litCol, uint16_t litEdge) {
  if (!mzBuf) mzBuf = (uint16_t *)ps_malloc(WORLDMAP_W * WORLDMAP_H * 2);
  if (!mzBuf) return -1;
  bool same = memcmp(mzBufView, mapView, sizeof(mapView)) == 0 && mzBufLit == litCol &&
              strncmp(mzBufIso, litIso ? litIso : "", 2) == 0;
  if (!same) {
    unsigned long t0 = millis();
    for (int i = 0; i < WORLDMAP_W * WORLDMAP_H; i++) mzBuf[i] = C_BG;
    float step = mapView[2] > 60 ? 30 : mapView[2] > 20 ? 10 : 5;   // grid: like the world map, finer when zoomed
    for (float lon = ceilf(mapView[0] / step) * step; lon < mapView[0] + mapView[2]; lon += step) {
      int x = (int)((lon - mapView[0]) / mapView[2] * WORLDMAP_W);
      for (int y = 0; y < WORLDMAP_H; y++) if (x >= 0 && x < WORLDMAP_W) mzBuf[y * WORLDMAP_W + x] = C_GRID;
    }
    for (float yy = ceilf(mapView[1] / step) * step; yy < mapView[1] + mapView[3]; yy += step) {
      int y = (int)((yy - mapView[1]) / mapView[3] * WORLDMAP_H);
      for (int x = 0; x < WORLDMAP_W; x++) if (y >= 0 && y < WORLDMAP_H) mzBuf[y * WORLDMAP_W + x] = C_GRID;
    }
    const MzCountry *lit = mzFind(litIso);
    mzLitPixels = 0;
    for (int pass = 0; pass < 2; pass++)                // the lit country last, on top of its neighbours' borders
      for (int i = 0; i < mzNCountries; i++) {
        bool isLit = &mzCountries[i] == lit;
        if (isLit != (pass == 1)) continue;
        for (int k = -1; k <= 1; k++) {
          int px = mzDrawCountry(mzCountries[i], k * 360.0f, isLit ? litCol : C_LAND, isLit ? litEdge : C_BORDER);
          if (isLit) mzLitPixels += px;
        }
      }
    memcpy(mzBufView, mapView, sizeof(mapView));
    mzBufLit = litCol;
    strncpy(mzBufIso, litIso ? litIso : "", 2);
    mzBufIso[2] = 0;
    static unsigned long lastLog = 0;
    if (millis() - lastLog > 10000) {
      lastLog = millis();
      addLogMessage("[TFT Task] Map zoom: " + String(mapView[2], 1) + " x " + String(mapView[3], 1) + " deg on " +
                    String(litIso ? litIso : "-") + ", drawn in " + String(millis() - t0) + " ms");
    }
  }
  g->draw16bitRGBBitmap(MAP_X, MAP_Y, mzBuf, WORLDMAP_W, WORLDMAP_H);
  return mzLitPixels;
}

// Country name (from the DMR user database, same as the web flags) -> label point.
// Shared with the web Live View (src/system/system_worldmap.cpp), which needs the same
// lookup in boards without a TFT.
static bool findCountry(const String &name, float &lat, float &lon, const char **iso = nullptr) {
  return findCountryLatLon(name, lat, lon, iso);
}

// Country flag (flag-icons, MIT; generated by tools/make_flags.py): 24x18 (flags_data.h) for the map
// screen and the lists, or with big = true 72x54 (flags_data_big.h) for the big text call screen, each
// rendered at its own size from the originals so it stays sharp.
// RGB565 run-length encoded: [count][colour lo][colour hi]. Returns false if there is no flag.
static bool drawFlag(const char *iso, int16_t x, int16_t y, bool big = false) {
  if (!iso || !iso[0]) return false;
  const FlagEntry *index = big ? FLAG_BIG_INDEX : FLAG_INDEX;
  const size_t count = big ? sizeof(FLAG_BIG_INDEX) / sizeof(FLAG_BIG_INDEX[0]) : sizeof(FLAG_INDEX) / sizeof(FLAG_INDEX[0]);
  const uint8_t *data = big ? FLAG_BIG_DATA : FLAG_DATA;
  const int w = big ? FLAG_BIG_W : FLAG_W, h = big ? FLAG_BIG_H : FLAG_H;
  const FlagEntry *f = nullptr;
  for (size_t i = 0; i < count; i++) {
    if (index[i].iso[0] == iso[0] && index[i].iso[1] == iso[1]) { f = &index[i]; break; }
  }
  if (!f) return false;
  int px = 0;
  for (uint32_t i = f->offset; i < f->offset + f->length && px < w * h; i += 3) {
    int run = data[i];
    uint16_t colour = data[i + 1] | (data[i + 2] << 8);
    while (run > 0) {                                  // a run may continue on the next row
      int col = px % w, row = px / w;
      int n = min(run, w - col);
      g->drawFastHLine(x + col, y + row, n, colour);
      px += n;
      run -= n;
    }
  }
  return true;
}

// Own position from the hotspot settings (Hotspot Config). 0.0 / 0.0 = not set.
static bool ownPosition(float &lat, float &lon) {
  lat = hotspotLatitude.toFloat();
  lon = hotspotLongitude.toFloat();
  return !(lat == 0.0f && lon == 0.0f);
}

// Dashed great-circle arc between two points
static void drawGreatCircle(float lat1, float lon1, float lat2, float lon2, uint16_t colour) {
  float va[3], vb[3];
  auto toVec = [](float lat, float lon, float v[3]) {
    float la = radians(lat), lo = radians(lon);
    v[0] = cosf(la) * cosf(lo); v[1] = cosf(la) * sinf(lo); v[2] = sinf(la);
  };
  toVec(lat1, lon1, va);
  toVec(lat2, lon2, vb);
  float omega = acosf(constrain(va[0] * vb[0] + va[1] * vb[1] + va[2] * vb[2], -1.0f, 1.0f));
  if (omega < 1e-4f) return;
  const int STEPS = 60;
  float px = 0, py = 0;
  for (int i = 0; i <= STEPS; i++) {
    float t = (float)i / STEPS;
    float s1 = sinf((1 - t) * omega) / sinf(omega), s2 = sinf(t * omega) / sinf(omega);
    float v[3] = {s1 * va[0] + s2 * vb[0], s1 * va[1] + s2 * vb[1], s1 * va[2] + s2 * vb[2]};
    float lat = degrees(asinf(constrain(v[2], -1.0f, 1.0f))), lon = degrees(atan2f(v[1], v[0]));
    float x, y;
    mapProject(constrain(lat, WORLDMAP_LAT_BOTTOM, WORLDMAP_LAT_TOP), lon, x, y);
    if (i > 0 && (i / 3) % 2 == 0 && fabsf(x - px) < WORLDMAP_W / 2 &&   // dashes; skip date-line jump
        mapOnMap(px, py) && mapOnMap(x, y))                               // zoomed: only inside the map
      g->drawLine((int16_t)px, (int16_t)py, (int16_t)x, (int16_t)y, colour);
    px = x; py = y;
  }
}

// Print text cut to maxChars (fixed 6 px font * size)
static void printFit(const String &text, int16_t x, int16_t y, uint8_t size, uint16_t colour, int maxChars) {
  g->setTextSize(size);
  g->setTextColor(colour);
  g->setCursor(x, y);
  g->print(text.length() > (unsigned)maxChars ? text.substring(0, maxChars) : text);
}

// What the call screen shows: a live call, the last heard station, or "listening" (nothing yet)
struct CallView {
  bool     live;          // true = someone is talking now (bright, pulsing dot)
  bool     fromRf;        // live call from the user's own radio (RX) instead of the network (TX)
  bool     empty;         // true = no call since boot (map + own position + status only)
  String   callsign, name, city, state, country;
  uint32_t talkgroup;
  uint8_t  slot;
  bool     groupCall;
  String   bottomLine;    // duration (live) or "LAST HEARD hh:mm"
  uint8_t  mode = MMDVM_MODE_DMR;   // multi-mode: YSF calls show the reflector instead of TG / slot
  String   dest;
};

static void drawPageDots(bool low = false);   // defined with the page-rotation state below; called from drawCallView()
                                // too, so the dots still show when a live call takes over the screen
                                // directly (drawVoiceActivityScreen()), bypassing drawPage()

static void drawCallViewBig(const CallView &v);

// Text of the call screens (u8g2 fonts, see "Big text call screen" below). base = baseline
static void u8Print(const String &s, int16_t x, int16_t base, const uint8_t *font, uint16_t colour, int16_t maxW);

// In the first font in which it fits maxW pixels, else cut in the last one. Returns the width
static int16_t u8Fit(const String &s, int16_t x, int16_t base, std::initializer_list<const uint8_t *> fonts, uint16_t colour, int16_t maxW) {
  const uint8_t *font = nullptr;
  int16_t w = 0;
  g->setTextSize(1);                             // the width is measured in this size
  for (const uint8_t *f : fonts) {
    font = f;
    g->setFont(f);
    w = u8W(s);
    if (w <= maxW) break;
  }
  u8Print(s, x, base, font, colour, maxW);
  return min(w, maxW);
}

// RadioID region names often end in a word that adds nothing next to the country ("Central Anatolia
// Region", "Osaka Prefecture"): left out, so more places fit the larger font
static String shortState(const String &state) {
  static const char *const FILLER[] = {" Region", " Province", " Prefecture", " Oblast", " Governorate",
                                       " District", " Voivodeship", " Krai", " Department"};
  String st = state;
  for (const char *f : FILLER) {
    size_t n = strlen(f);
    if (st.length() > n && st.substring(st.length() - n).equalsIgnoreCase(f)) { st.remove(st.length() - n); break; }
  }
  st.trim();
  return st;
}

// Watch list: which stars this call gets (WatchStar bits), and the star itself
static uint8_t viewStars(const CallView &v) {
  if (v.empty || v.fromRf) return 0;
  WatchCall c = {};
  strlcpy(c.callsign, v.callsign.c_str(), sizeof(c.callsign));
  strlcpy(c.dest, v.dest.c_str(), sizeof(c.dest));
  c.talkgroup = v.talkgroup; c.groupCall = v.groupCall; c.fromNetwork = true; c.mode = v.mode;
  return watchListStars(c);
}

static void drawStar(int16_t cx, int16_t cy, int16_t r, bool live) {
  const uint16_t colour = live ? RGB565(255, 200, 0) : RGB565(170, 135, 20);
  int16_t x[10], y[10];
  for (int i = 0; i < 10; i++) {                  // point, notch, point, ...
    float a = i * PI / 5, d = i % 2 ? r * 0.42f : r;
    x[i] = cx + lroundf(d * sinf(a));
    y[i] = cy - lroundf(d * cosf(a));
  }
  for (int i = 0; i < 10; i++) g->fillTriangle(cx, cy, x[i], y[i], x[(i + 1) % 10], y[(i + 1) % 10], colour);
}

static void drawCallView(const CallView &v, int pulse) {
  if (tftBigCall) { drawCallViewBig(v); return; }   // menu "Call screen: big text"
  g->fillScreen(C_BG);

  // Top bar: same as every other screen (drawHeader()), just with the station callsign as the
  // left text instead of a page title.
  String station = (userCallsign.length() ? userCallsign : String("NOCALL"));
  station.toUpperCase();
  drawHeader(station);

  // Map with the caller's country lit up (call colour while live, dimmer for the last heard), own
  // position (green), caller country (orange; pulsing only when live), arc
  float oLat, oLon, cLat, cLon, ox, oy, cx, cy;
  bool haveOwn = ownPosition(oLat, oLon) && mapInside(oLat);
  const char *callerIso = nullptr;
  bool haveCaller = !v.empty && findCountry(v.country, cLat, cLon, &callerIso) && mapInside(cLat);
  int litPixels = 0;
  uint16_t litCol = !v.live ? RGB565(112, 98, 62) : v.fromRf ? RGB565(52, 150, 88) : RGB565(196, 120, 42);
  uint16_t litEdge = !v.live ? RGB565(84, 74, 48) : v.fromRf ? RGB565(36, 108, 64) : RGB565(150, 90, 30);
  // Zoomed in when home and the caller are close (the web Live View's rules), else the whole world
  memcpy(mapView, VIEW_WORLD, sizeof(mapView));
  bool zoomed = haveOwn && haveCaller && mapZoomFor(oLat, oLon, cLat, cLon, callerIso, mapView);
  if (zoomed && (litPixels = drawZoomedMap(callerIso, litCol, litEdge)) < 0) {
    zoomed = false;
    litPixels = 0;
    memcpy(mapView, VIEW_WORLD, sizeof(mapView));
  }
  if (!zoomed) litPixels = haveCaller ? drawWorldMap(callerIso, litCol, litEdge) : drawWorldMap();
  uint16_t accent = v.live ? C_ORANGE : RGB565(180, 140, 60);
  if (haveOwn && haveCaller) drawGreatCircle(oLat, oLon, cLat, cLon, accent);
  if (haveOwn) {
    mapProject(oLat, oLon, ox, oy);
    if (mapOnMap(ox, oy)) g->fillCircle((int16_t)ox, (int16_t)oy, 3, C_GREEN);
  }
  if (haveCaller) {
    mapProject(cLat, cLon, cx, cy);
    if (mapOnMap(cx, cy)) {
      if (v.live) g->drawCircle((int16_t)cx, (int16_t)cy, 4 + pulse, RGB565(120, 90, 30));
      if (litPixels >= 3) g->fillCircle((int16_t)cx, (int16_t)cy, 1, RGB565_WHITE);   // the lit country shows
      else g->fillCircle((int16_t)cx, (int16_t)cy, 3, accent);                          // too small to see lit
    }
  }

  const uint8_t stars = viewStars(v);               // watch list

  // Under the map: network + mode, talkgroup + slot (or connection state when empty)
  g->setUTF8Print(true);
  const int16_t LEFT_W = MAP_X + WORLDMAP_W - 6;   // from x = 6 to the right edge of the map
  String net = dmrServer;
  net.toLowerCase();
  net = (net.indexOf("brandmeister") >= 0) ? String("BRANDMEISTER - DMR")
      : (net.indexOf("tgif") >= 0)       ? String("TGIF - DMR")
                                         : String("DMR - ") + dmrServer;
  uint8_t viewMode = v.empty ? (uint8_t)mmdvmActiveMode : v.mode;
  if (viewMode == MMDVM_MODE_YSF)
    net = String("YSF - ") + (ysfSettings.reflName[0] ? String(ysfSettings.reflName) : String("no reflector"));
  u8Fit(net, 6, 119, {u8g2_font_helvR10_tf, u8g2_font_helvR08_tf}, C_MUTED, LEFT_W);
  if (v.empty && viewMode == MMDVM_MODE_YSF) {
    u8Fit(ysfLinked() ? "LINKED" : ysfLinkStateName(ysfLinkState()), 6, 141, {u8g2_font_helvB14_tf, u8g2_font_helvR12_tf},
          ysfLinked() ? C_GREEN : C_ORANGE, LEFT_W);
  } else if (v.empty) {
    bool connected = modeDmrEnabled && dmrLoggedIn;
    bool badPass = modeDmrEnabled && dmrAuthRefused();   // from fernandofatech's CE fork
    u8Fit(!modeDmrEnabled ? "DMR off" : connected ? "CONNECTED" : badPass ? "WRONG PASSWORD" : "connecting...", 6, 141,
          {u8g2_font_helvB14_tf, u8g2_font_helvR12_tf}, connected ? C_GREEN : badPass ? RGB565(255, 90, 80) : C_ORANGE, LEFT_W);
  } else {
    String route;
    if (v.mode != MMDVM_MODE_DMR) route = String(mmdvmModeName(v.mode)) + " " + v.dest;   // YSF: the reflector
    if (v.talkgroup) route = String(v.groupCall ? "TG " : "PRIV ") + String(v.talkgroup);
    if (v.slot) route += (route.length() ? "  TS" : "TS") + String(v.slot);
    // Country flag at a fixed spot near the right of the map, with some room before the panel. The text gets
    // the smaller letters to make room for it (no flag when it is still too long, e.g. a reflector name)
    const int16_t rx = stars & WATCH_STAR_DEST ? 24 : 6;   // room for a star in front of it
    int16_t flagX = MAP_X + WORLDMAP_W - FLAG_W - 6, besideFlag = flagX - 8 - rx;
    g->setTextSize(1);
    g->setFont(u8g2_font_helvR12_tf);
    bool flag = callerIso && u8W(route) <= besideFlag;
    u8Fit(route, rx, 141, {u8g2_font_helvB14_tf, u8g2_font_helvR12_tf}, accent, flag ? besideFlag : LEFT_W + 6 - rx);
    if (rx > 6) drawStar(13, 135, 8, v.live);
    if (flag) drawFlag(callerIso, flagX, 125);
  }

  // Right: caller panel
  g->fillRoundRect(196, 26, 120, 124, 6, C_BAR);
  const int16_t PX = 201, PW = 112;
  if (v.empty) {
    u8Fit("LISTENING", PX, 52, {u8g2_font_helvB14_tf, u8g2_font_helvR12_tf}, C_MUTED, PW);
    u8Fit("Waiting for", PX, 76, {u8g2_font_helvR10_tf}, C_DIM, PW);
    u8Fit("the first call", PX, 90, {u8g2_font_helvR10_tf}, C_DIM, PW);
  } else {
    uint16_t main = v.live ? C_GREEN : RGB565(150, 200, 165);
    uint16_t text = v.live ? RGB565_WHITE : C_MUTED;
    // Callsign: Logisoso, narrow and as wide for every letter: 28 px up to 6 letters, 24 px for 7 (also a DMR ID),
    // longer (PD2EMC-99) in Helvetica
    u8Fit(v.callsign, PX, 58, {u8g2_font_logisoso28_tr, u8g2_font_logisoso24_tr, u8g2_font_helvB14_tf, u8g2_font_helvR12_tf}, main, PW);
    u8Fit(v.name, PX, 79, {u8g2_font_helvB14_tf, u8g2_font_helvR12_tf}, text, PW);
    // City, state, country: a line each, without the ones that say the same
    String st = shortState(v.state);
    if (st.equalsIgnoreCase(v.city) || st.equalsIgnoreCase(v.country)) st = "";
    int16_t y = 95;
    for (const String *t : {&v.city, (const String *)&st, &v.country}) {
      if (!t->length()) continue;
      u8Fit(*t, PX, y, {u8g2_font_helvR10_tf, u8g2_font_helvR08_tf}, C_MUTED, PW);
      y += 14;
    }
    // On the watch list: a star in the corner (next to the callsign it would cost large letters)
    const bool star = stars & WATCH_STAR_CALL;
    const int16_t bw = star ? PW - 18 : PW;
    String bottom = v.bottomLine;
    if (star) bottom.replace("LAST HEARD", "HEARD");         // the full text does not fit next to the star
    if (v.live) u8Fit(bottom, PX, 144, {u8g2_font_helvB14_tf}, C_GREEN, bw);
    else        u8Fit(bottom, PX, 144, {u8g2_font_helvR10_tf, u8g2_font_helvR08_tf}, C_DIM, bw);
    if (star) drawStar(PX + PW - 7, 138, 8, v.live);
  }
  g->setUTF8Print(false);                        // the built-in font for the rest of the screen and every other one
  g->setFont((const GFXfont *)nullptr);

  // Footer
  g->setTextSize(1);
  g->setTextColor(C_DIM);
  g->setCursor(42, g->height() - 11);
  g->print("ESP32 MMDVM Hotspot - PD2EMC & PD8JO");
  drawPageDots();   // drawn here (not just in drawPage()) so it still shows when a live call takes
                     // over the screen directly via drawVoiceActivityScreen(), bypassing drawPage()
  flush();
}

// Live call
// Big text call screen (menu "Call screen: big text"): no map, the caller in large type, readable from
// a distance. Same top bar, page dots and footer as the map screen; used for the live call and for the
// last heard station, in every mode.
//   callsign (size 5, size 4 when longer than 7: a DMR ID or a suffix)    flag 3x (top right)
//   name (size 3)
//   city, state (size 2, size 1 when too long)
//   country (size 2)
//   TG 91  TS2 (bottom left, size 2)       duration (size 2) or "LAST HEARD hh:mm" (bottom right)
// ---- Big text call screen: u8g2 fonts (U8g2 library by olikraus, BSD; Logisoso by Mathieu Gabiot,
// Adobe Helvetica from X11), drawn at their own size instead of the scaled
// 5x7 font, so the large text has clean edges. Text is UTF-8: the _tf fonts have the accented letters of
// Latin-1 (Kraków, São Paulo); letters outside it are left out. y is the baseline for these fonts.
static int16_t u8W(const String &s) {
  int16_t x1, y1;
  uint16_t w, h;
  g->getTextBounds(s, 0, 0, &x1, &y1, &w, &h);
  return (int16_t)w;
}

// Cut from the end until it fits maxW pixels, never inside a UTF-8 letter
static String u8Cut(String s, int16_t maxW) {
  while (s.length() && u8W(s) > maxW) {
    int n = s.length() - 1;
    while (n > 0 && ((uint8_t)s[n] & 0xC0) == 0x80) n--;
    s.remove(n);
  }
  s.trim();
  return s;
}

static void u8Print(const String &s, int16_t x, int16_t base, const uint8_t *font, uint16_t colour, int16_t maxW) {
  g->setFont(font);
  g->setTextSize(1);
  g->setTextColor(colour);
  g->setCursor(x, base);
  g->print(u8Cut(s, maxW));
}

static void u8Center(const String &s, int16_t base, const uint8_t *font, uint16_t colour) {
  g->setFont(font);
  g->setTextSize(1);
  g->setTextColor(colour);
  String t = u8Cut(s, g->width() - 12);
  int16_t x = (g->width() - u8W(t)) / 2;
  g->setCursor(x < 0 ? 0 : x, base);
  g->print(t);
}

static void drawCallViewBig(const CallView &v) {
  g->fillScreen(C_BG);
  String station = (userCallsign.length() ? userCallsign : String("NOCALL"));
  station.toUpperCase();
  drawHeader(station);
  const int16_t W = g->width();
  g->setUTF8Print(true);

  if (v.empty) {
    u8Center("LISTENING", 70, u8g2_font_helvB24_tr, C_MUTED);
    uint8_t viewMode = (uint8_t)mmdvmActiveMode;
    String state;
    uint16_t c;
    if (viewMode == MMDVM_MODE_YSF) {
      state = ysfLinked() ? "LINKED" : ysfLinkStateName(ysfLinkState());
      c = ysfLinked() ? C_GREEN : C_ORANGE;
    } else {
      bool connected = modeDmrEnabled && dmrLoggedIn;
      bool badPass = modeDmrEnabled && dmrAuthRefused();
      state = !modeDmrEnabled ? "DMR off" : connected ? "CONNECTED" : badPass ? "WRONG PASSWORD" : "connecting...";
      c = connected ? C_GREEN : badPass ? RGB565(255, 90, 80) : C_ORANGE;
    }
    u8Center(state, 110, u8g2_font_helvB14_tf, c);
    u8Center("Waiting for the first call", 134, u8g2_font_helvR10_tf, C_DIM);
  } else {
    uint16_t main = v.live ? C_GREEN : RGB565(150, 200, 165);
    uint16_t text = v.live ? RGB565_WHITE : C_MUTED;
    uint16_t accent = v.live ? C_ORANGE : RGB565(180, 140, 60);

    // Flag 72x54 (its own set, sharp) top right, next to the callsign; it reaches into the name row
    const char *iso = nullptr;
    float la, lo;
    const int16_t FW = FLAG_BIG_W;
    bool flag = findCountry(v.country, la, lo, &iso) && iso && drawFlag(iso, W - 6 - FW, 26, true);
    int16_t textW = W - 12 - (flag ? FW + 8 : 0);           // width left of the flag
    const uint8_t stars = viewStars(v);                      // watch list: a star behind the callsign / before the talkgroup
    const int16_t csW = stars & WATCH_STAR_CALL ? textW - 30 : textW;

    // Callsign (Logisoso, the largest of 42 / 38 / 32 px that fits), name (Helvetica bold 18) left of
    // the flag
    static const struct { const uint8_t *font; int16_t base; } CS[] = {
      {u8g2_font_logisoso42_tr, 67}, {u8g2_font_logisoso38_tr, 65}, {u8g2_font_logisoso32_tr, 62}};
    g->setTextSize(1);                                       // the width is measured in this size
    int cs = 0;
    for (; cs < 2; cs++) {
      g->setFont(CS[cs].font);
      if (u8W(v.callsign) <= csW) break;
    }
    u8Print(v.callsign, 6, CS[cs].base, CS[cs].font, main, csW);
    if (stars & WATCH_STAR_CALL) drawStar(6 + min(u8W(v.callsign), csW) + 18, 46, 12, v.live);
    u8Print(v.name, 6, 92, u8g2_font_helvB18_tf, text, textW);

    // Place and country over the full width, both in the text colour: "city, state" (once when they
    // are the same), Helvetica 14 when it fits, else 10; the country under it
    String st = shortState(v.state);
    String place = v.city;
    if (st.length() && !st.equalsIgnoreCase(v.city) && !st.equalsIgnoreCase(v.country))
      place = place.length() ? place + ", " + st : st;
    const int16_t fullW = W - 12;
    if (place.length()) {                                    // place first, the country under it
      g->setFont(u8g2_font_helvR14_tf);
      if (u8W(place) <= fullW) u8Print(place, 6, 113, u8g2_font_helvR14_tf, text, fullW);
      else u8Print(place, 6, 112, u8g2_font_helvR10_tf, text, fullW);   // too long: smaller
      u8Print(v.country, 6, 134, u8g2_font_helvR14_tf, text, fullW);
    } else {
      u8Print(v.country, 6, 113, u8g2_font_helvR14_tf, text, fullW);
    }

    // Bottom left: talkgroup (and the slot on a duplex hotspot), or the mode and its reflector; the
    // slot is left out when both do not fit. Up to the page dots, during a call up to the duration (the
    // dots are at the bottom edge then)
    String r1, r2;
    if (v.talkgroup) r1 = String(v.groupCall ? "TG " : "PRIV ") + String(v.talkgroup);
    else if (v.mode != MMDVM_MODE_DMR) { r1 = mmdvmModeName(v.mode); r2 = v.dest; }
    extern uint32_t dmrRxFreq, dmrTxFreq;
    if (v.slot && dmrRxFreq != dmrTxFreq) r2 = "TS" + String(v.slot);   // slot on a duplex hotspot only (simplex: always TS2)
    int16_t leftW = W / 2 - 30;                              // up to the page dots
    if (v.live) {
      g->setFont(u8g2_font_helvB14_tf);
      leftW = W - 12 - 10 - u8W(v.bottomLine);
    }
    const int16_t rx = stars & WATCH_STAR_DEST ? 24 : 6;
    leftW -= rx - 6;
    if (rx > 6) drawStar(13, v.live ? 152 : 151, 8, v.live);
    g->setFont(u8g2_font_helvB14_tf);
    String route = r1;
    if (r2.length()) {
      String both = route.length() ? route + "  " + r2 : r2;
      if (u8W(both) <= leftW || !route.length()) route = both;
    }
    u8Print(route, rx, v.live ? 158 : 157, u8g2_font_helvB14_tf, accent, leftW);

    // During a call the name of the talkgroup next to it, when the BrandMeister list on the hotspot
    // knows it (the cached list only, never a download)
    if (v.live && v.talkgroup && v.groupCall && v.mode == MMDVM_MODE_DMR && bmApiNet() == BMNET_BM) {
      tgDirLoadCache();
      int16_t used = u8W(route) + 8;                         // still in the font of the talkgroup
      if (leftW - used > 30) u8Print(tgDirName(v.talkgroup), rx + used, 158, u8g2_font_helvR12_tf, C_MUTED, leftW - used);
    }

    // Bottom right: the duration (live, Helvetica bold 14), or "LAST HEARD hh:mm" / "RF hh:mm BER x%"
    // (Helvetica 10); the page dots stay in the middle
    if (v.bottomLine.length()) {
      const uint8_t *f = v.live ? u8g2_font_helvB14_tf : u8g2_font_helvR10_tf;
      g->setFont(f);
      String d = u8Cut(v.bottomLine, W / 2 - 30);
      u8Print(d, W - 6 - u8W(d), v.live ? 158 : 156, f, v.live ? C_GREEN : C_DIM, W / 2 - 30);
    }
  }

  // Back to the built-in font for the rest of the screen and every other screen
  g->setUTF8Print(false);
  g->setFont((const GFXfont *)nullptr);

  // Footer: as on the map screen; left out only while someone is talking
  if (!v.live) {
    g->setTextSize(1);
    g->setTextColor(C_DIM);
    g->setCursor(42, g->height() - 11);
    g->print("ESP32 MMDVM Hotspot - PD2EMC & PD8JO");
  }
  drawPageDots(v.live);
  flush();
}

// A state from the user database that says nothing ("All Regions") is shown as no state
static String cleanState(const String &s) {
  return s.equalsIgnoreCase("All Regions") ? String() : s;
}

static void drawCallScreen(const DmrCallInfo &call, int pulse) {
  CallView v;
  v.live = true; v.empty = false; v.fromRf = !call.fromNetwork;
  v.callsign = call.callsign.length() ? call.callsign : call.id;
  v.name = screenText(call.name); v.city = screenText(call.city);
  v.state = screenText(cleanState(call.state)); v.country = screenText(call.country);
  v.talkgroup = call.talkgroup; v.slot = call.slot; v.groupCall = call.groupCall;
  v.mode = call.mode; v.dest = call.dest;
  unsigned long secs = (millis() - call.startMillis) / 1000;
  char dur[12];
  snprintf(dur, sizeof(dur), "%lu:%02lu", secs / 60, secs % 60);
  v.bottomLine = dur;
  drawCallView(v, pulse);
}

// Main screen when nobody is talking: last heard station from the call history
static void drawLastHeardPage() {
  DmrLastHeard h = getDmrLastHeard();
  CallView v;
  v.live = false; v.fromRf = false; v.empty = !h.valid;
  v.talkgroup = 0; v.slot = 0; v.groupCall = true;
  if (h.valid) {
    v.callsign = h.callsign; v.name = screenText(h.name); v.city = screenText(h.city);
    v.state = screenText(cleanState(h.state)); v.country = screenText(h.country);
    v.talkgroup = h.talkgroup; v.slot = h.slot; v.groupCall = h.groupCall;
    v.mode = h.mode; v.dest = h.dest;
    v.bottomLine = "LAST HEARD " + h.time.substring(0, 5);
    if (!h.fromNetwork && h.berX10 >= 0)          // own RF call: time + bit error rate
      v.bottomLine = "RF " + h.time.substring(0, 5) + " BER " + String(h.berX10 / 10) + "." + String(h.berX10 % 10) + "%";
  }
  drawCallView(v, 0);
}

static String agoText(uint32_t secs) {
  if (secs < 60)    return String(secs) + "s";
  if (secs < 3600)  return String(secs / 60) + "m";
  if (secs < 86400) return String(secs / 3600) + "h";
  return String(secs / 86400) + "d";
}

// Page 1: recent calls (history list, on-device version of the web "Last 15 Calls")
static void drawRecentCallsPage() {
  g->fillScreen(C_BG);
  drawHeader("RECENT");   // "RECENT CALLS" gets cut off by the TX/RX badge

  // 5 rows in text size 2 (fewer but readable from a distance):
  //   callsign | first name | TG (right-aligned) | age (right-aligned)
  // Columns are placed from both ends, the name gets whatever is left (long TG / ID → shorter name).
  const int16_t CW = 12;                         // character width at text size 2
  DmrLastHeard rows[5];
  int count = getDmrCallHistoryList(rows, 5);
  if (count == 0) {
    centerText("No calls yet", 80, 2, C_MUTED);
  } else {
    int16_t y = 26;
    for (int i = 0; i < count; i++) {
      const DmrLastHeard &r = rows[i];
      uint16_t colour = r.fromNetwork ? C_GREEN : C_ORANGE;

      String cs = r.callsign.length() ? r.callsign : r.id;
      if (cs.length() > 7) cs = cs.substring(0, 7);
      printFit(cs, 6, y, 2, colour, 7);                // x 6..90

      // Flag in a fixed column after the callsign (same flags as the call screen; country comes from
      // the DMR database, or from the callsign prefix when the database has none)
      float fLat, fLon;
      const char *iso = nullptr;
      if (findCountry(r.country, fLat, fLon, &iso)) drawFlag(iso, 96, y - 1);   // 24x18, x 96..120

      // Age in a fixed 3-character column ("5s".."59s", "1m".."59m", "1h".."23h", "1d".."99d"),
      // right-aligned inside it, so the TG column does not shift between "1m" and "36s"
      String ago = r.secondsAgo >= 100UL * 86400UL ? String("99d") : agoText(r.secondsAgo);
      int16_t ageCol = g->width() - 6 - 3 * CW;
      printFit(ago, ageCol + (3 - (int16_t)ago.length()) * CW, y, 2, C_DIM, 3);

      String tg = r.mode != MMDVM_MODE_DMR ? String(mmdvmModeName(r.mode)) : String(r.groupCall ? "TG" : "PV") + String(r.talkgroup);
      int16_t tgX = ageCol - CW - (int16_t)tg.length() * CW;
      printFit(tg, tgX, y, 2, C_MUTED, 9);

      // First name only (database names are "First Last"), in the gap between callsign and TG
      String name = screenText(r.name, true);         // the built-in font: ASCII only
      name.trim();
      int sp = name.indexOf(' ');
      if (sp > 0) name = name.substring(0, sp);
      const int16_t nameX = 96 + FLAG_W + 6;          // aligned column after the flag (x 126)
      int maxName = (tgX - CW - nameX) / CW;
      if (name.length() && maxName >= 3)
        printFit(name, nameX, y, 2, RGB565_WHITE, maxName);
      y += 26;
    }
  }
  centerText("Turn=pages  Hold=menu", g->height() - 11, 1, C_DIM);
  flush();
}

// ------------------------------------- POCSAG / progress ---------------------------------------

static void drawPocsagScreen(const PocsagTxInfo &pg) {
  g->fillScreen(C_BG);
  drawHeader("POCSAG TX");
  printFit("RIC " + pg.ric, 6, 30, 2, C_ORANGE, 25);
  // Message wrapped over up to 5 lines of 26 characters (size 2)
  for (int line = 0; line < 5; line++) {
    int from = line * 26;
    if (from >= (int)pg.message.length()) break;
    printFit(pg.message.substring(from, from + 26), 6, 56 + line * 18, 2, RGB565_WHITE, 26);
  }
  flush();
}

static void drawProgressScreen(const char *title, int percent, const char *note) {
  g->fillScreen(C_BG);
  drawHeader(title);
  percent = constrain(percent, 0, 100);
  centerText(String(percent) + "%", 50, 4, RGB565_WHITE);
  g->drawRoundRect(20, 100, g->width() - 40, 18, 4, C_MUTED);
  g->fillRoundRect(22, 102, (g->width() - 44) * percent / 100, 14, 3, C_GREEN);
  centerText(note, 130, 1, C_MUTED);
  flush();
}

static void drawMessageScreen(const char *title, const char *l1, const char *l2) {
  g->fillScreen(C_BG);
  drawHeader(title);
  centerText(l1, 60, 2, RGB565_WHITE);
  centerText(l2, 96, 1, C_MUTED);
  flush();
}

// Notices from other tasks (tftNotify), e.g. the TX time limit. From fernandofatech's CE fork.
static char notifyTitle[24], notifyL1[40], notifyL2[40];
static volatile unsigned long notifyUntil = 0;

void tftNotify(const char *title, const char *line1, const char *line2, uint32_t ms) {
  notifyUntil = 0;                             // not drawn while the texts change
  strlcpy(notifyTitle, title ? title : "", sizeof(notifyTitle));
  strlcpy(notifyL1, line1 ? line1 : "", sizeof(notifyL1));
  strlcpy(notifyL2, line2 ? line2 : "", sizeof(notifyL2));
  notifyUntil = millis() + ms;
}

// ---- UniversalMesh messages on the screen (tftMeshMessage, from the mesh task) -----------------------
// 112: red alarm screen with the message, over everything but updates / reboot, until a push (or 2 min);
// the screen wakes and goes to full brightness while it shows. Ch 1: a short notice (8 s) once no call
// or page is on, dropped when it could not show within a minute.
static char alarmText[189], alarmFrom[48], alarmWhen[8];
static volatile bool alarmActive = false;
static volatile bool alarmFresh = false;          // just raised: the TFT task wakes the screen
static volatile unsigned long alarmSetMs = 0;
static const unsigned long ALARM_MAX_MS = 120000;
static char chatText[189], chatFrom[48], chatCh[8], chatWhen[8];
static volatile unsigned long chatSetMs = 0, chatUntil = 0;   // chatSetMs 0 = no notice

static void clockHHMM(char *out, size_t n) {      // "15:22", "" when the clock is not set yet
  time_t now = time(nullptr);
  out[0] = 0;
  if (now < 1700000000) return;
  struct tm t;
  localtime_r(&now, &t);
  snprintf(out, n, "%02d:%02d", t.tm_hour, t.tm_min);
}

void tftMeshMessage(bool is112, const char *ch, const char *from, const char *text) {
  if (is112) {
    alarmActive = false;                          // not drawn while the texts change
    strlcpy(alarmText, text ? text : "", sizeof(alarmText));
    strlcpy(alarmFrom, from ? from : "", sizeof(alarmFrom));
    clockHHMM(alarmWhen, sizeof(alarmWhen));
    alarmSetMs = millis();
    alarmFresh = true;
    alarmActive = true;
  } else {
    chatSetMs = 0;
    strlcpy(chatText, text ? text : "", sizeof(chatText));
    strlcpy(chatFrom, from ? from : "", sizeof(chatFrom));
    strlcpy(chatCh, ch ? ch : "", sizeof(chatCh));
    clockHHMM(chatWhen, sizeof(chatWhen));
    chatUntil = 0;
    chatSetMs = timeMark(millis());
  }
}

// Text broken at spaces into lines of perLine characters (centred), at most maxLines; "..." when cut
static void drawWrapped(const char *t, int16_t y, uint8_t size, uint16_t colour, int perLine, int maxLines, int16_t lineH) {
  for (int line = 0; line < maxLines && *t; line++) {
    int n = strlen(t);
    bool more = false;
    if (n > perLine) {
      n = perLine;
      for (int i = perLine; i > perLine / 2; i--) if (t[i] == ' ') { n = i; break; }
      more = true;
    }
    String part = String(t).substring(0, n);
    t += n;
    while (*t == ' ') t++;
    if (more && line == maxLines - 1 && *t) part = part.substring(0, max(0, perLine - 3)) + "...";
    centerText(part, y + line * lineH, size, colour);
  }
}

static bool alarmShowing() {
  if (!alarmActive) return false;
  if (millis() - alarmSetMs > ALARM_MAX_MS) { alarmActive = false; return false; }
  return true;
}

static void drawAlarmScreen() {
  const int16_t W = g->width(), H = g->height();
  bool blink = (millis() / 500) % 2;
  g->fillScreen(RGB565(150, 0, 0));
  uint16_t border = blink ? RGB565_WHITE : C_ORANGE;
  for (int i = 0; i < 4; i++) g->drawRect(i, i, W - 2 * i, H - 2 * i, border);
  centerText("112 EMERGENCY", 10, 3, RGB565_WHITE);
  // size 2 (25 characters a line, 5 lines) when it fits, else size 1 (50 a line, 10 lines)
  if (strlen(alarmText) <= 110) drawWrapped(alarmText, 44, 2, RGB565_WHITE, 25, 5, 18);
  else                          drawWrapped(alarmText, 40, 1, RGB565_WHITE, 50, 10, 10);
  String from = String("from ") + alarmFrom + (alarmWhen[0] ? String("  ") + alarmWhen : String(""));
  centerText(from, H - 30, 1, C_ORANGE);
  centerText("Push = OK", H - 16, 1, RGB565_WHITE);
  flush();
}

static bool drawChatNotice() {                     // Ch 1 message: once no call is on, for 8 s
  if (!chatSetMs) return false;
  if (!chatUntil) {
    if (millis() - chatSetMs > 60000UL) { chatSetMs = 0; return false; }   // too old by now
    chatUntil = millis() + 8000;
  }
  if ((long)(chatUntil - millis()) <= 0) { chatSetMs = 0; return false; }
  g->fillScreen(C_BG);
  drawHeader(!strcmp(chatCh, "Home") ? String("MESH HOME") : String("MESH Ch ") + chatCh);
  if (strlen(chatText) <= 110) drawWrapped(chatText, 36, 2, RGB565_WHITE, 25, 5, 18);
  else                         drawWrapped(chatText, 32, 1, RGB565_WHITE, 50, 10, 10);
  String from = String("from ") + chatFrom + (chatWhen[0] ? String("  ") + chatWhen : String(""));
  centerText(from, g->height() - 14, 1, C_MUTED);
  flush();
  return true;
}

// Net reminder: at once for 10 s, also over a call (only the picture). It waits while somebody is in the menu,
// until the net has been on for a minute
static char netName[40], netWhenText[32];
static uint32_t netStartsAt = 0;
static volatile unsigned long netUntil = 0;       // 0 = not shown yet
static volatile bool netActive = false;

void tftNetReminder(const char *name, const char *when, uint32_t startsAt) {
  netActive = false;                              // not drawn while the texts change
  strlcpy(netName, name, sizeof(netName));
  strlcpy(netWhenText, when, sizeof(netWhenText));
  netStartsAt = startsAt;
  netUntil = 0;
  netActive = true;
}

static bool netReminderShowing() {
  if (!netActive) return false;
  if (netUntil ? (long)(netUntil - millis()) <= 0 : (uint32_t)time(nullptr) >= netStartsAt + 60) netActive = false;
  return netActive;
}

bool tftNetReminderBusy() { return netReminderShowing(); }

static bool drawNetReminder() {
  if (!netReminderShowing()) return false;
  if (!netUntil) netUntil = (millis() + 10000) | 1;
  g->fillScreen(C_BG);
  drawHeader("REMINDER");
  int n = strlen(netName);                        // size 3: 17 characters a line, size 2: 25
  if (n <= 17) centerText(netName, 40, 3, RGB565_WHITE);
  else         drawWrapped(netName, 36, 2, RGB565_WHITE, 25, 2, 18);
  if (strlen(netWhenText) <= 17) centerText(netWhenText, 82, 3, C_GREEN);
  else                           drawWrapped(netWhenText, 80, 2, C_GREEN, 25, 2, 18);
  centerText(netLeftText(netLeft(netStartsAt, (uint32_t)time(nullptr))).c_str(), 124, 2, C_MUTED);
  flush();
  return true;
}

// System messages (updates, downloads, reboot) always come first: the device is busy.
static bool drawSystemMessageScreen() {
  applyBootLogoReload();
  if (arduinoOtaUpdateActive) {
    drawProgressScreen("ARDUINO OTA", arduinoOtaProgress, "Do not power off");
    return true;
  }
  if (modemFirmwareUpdateActive || espFirmwareUpdateActive) {
    bool modem = modemFirmwareUpdateActive;
    drawProgressScreen(modem ? "MODEM UPDATE" : "ESP32 UPDATE",
                       modem ? modemFirmwareUpdateProgress : espFirmwareUpdateProgress, "Do not power off");
    return true;
  }
  if (csvDownloadActive || sqliteDownloadActive) {
    drawProgressScreen("DATABASE", csvDownloadActive ? csvDownloadProgress : sqliteDownloadProgress,
                       "Downloading DMR user database");
    return true;
  }
  if (rebootPending) {
    drawMessageScreen("SYSTEM", "Rebooting...", "");
    return true;
  }
  if (firmwareReadyMessageActive) {   // input: push = reboot now, hold = later (see tftTask)
    drawMessageScreen("FIRMWARE", "Firmware ready", "Push=reboot now   Hold=later");
    return true;
  }
  if (alarmShowing()) {                        // UniversalMesh 112 (push = OK)
    drawAlarmScreen();
    return true;
  }
  if (bootPreviewUntil) {                      // new boot screen from the web interface: show it
    if ((long)(bootPreviewUntil - millis()) > 0) {
      drawBootScreen("");
      return true;
    }
    bootPreviewUntil = 0;
    freeBootLogos();                           // only needed on the boot screen
  }
  unsigned long until = notifyUntil;
  if (until && (long)(until - millis()) > 0) {
    drawMessageScreen(notifyTitle, notifyL1, notifyL2);
    return true;
  }
  return false;
}

// End the on-screen display of finished calls / pages (the OLED task does this on OLED boards)
static void expireActivity() {
  PocsagTxInfo pg = getPocsagTxInfo();
  if (pg.active && pg.displayUntil > 0 && millis() > pg.displayUntil) clearPocsagTxDisplay();
  DmrCallInfo call = getDmrCallInfo();
  if (call.active && call.displayUntil > 0 && millis() > call.displayUntil) clearDmrTxUserInfo();
}

// Voice activity takes over the screen in automatic mode: POCSAG page, then live DMR call.
static bool drawVoiceActivityScreen(int pulse) {
  expireActivity();
  PocsagTxInfo pg = getPocsagTxInfo();
  if (pg.active) {
    drawPocsagScreen(pg);
    return true;
  }
  DmrCallInfo call = getDmrCallInfo();
  if (call.active) {
    drawCallScreen(call, pulse);
    return true;
  }
  return false;
}

// ------------------------------------------ Task -----------------------------------------------

// Pages (button 2 / encoder cycles): main (live call / last heard), recent calls, today, status.
// Everything in MenuItem is menu-only (long-press button 1 opens the menu, same long-press
// closes it again from anywhere inside it) — see ScreenMode below.
enum : int { PG_CALL, PG_RECENT, PG_BANDS, PG_TODAY, PG_STATUS, PAGE_COUNT };
static int page = PG_CALL;
static bool pageShown(int p) { return p != PG_BANDS || bandsOn(); }   // the conditions only while they are switched on
static void pageTurn(int dir) {
  do page = (page + dir + PAGE_COUNT) % PAGE_COUNT; while (!pageShown(page));
}

enum class ScreenMode { Normal, Menu, System, RadioSetup, Wifi, Phone, Qr, Firmware, About, Mode, Ysf, Battery, Pick, Calib, TxLevel, Freq, RadioVal, TimeZone, Snap, Logo, Static, Mesh, Pager, Services, Watch, Quiet };
static ScreenMode mode = ScreenMode::Normal;
extern int mmdvmTxLevel;                // 1-255, NVS mmdvm_txlvl (.ino)
extern uint32_t dmrRxFreq, dmrTxFreq;   // Hz, what the hotspot receives / sends on
extern uint8_t dmrColorCode, dmrRfPower;
extern uint8_t tftScreenTimeoutMin;     // minutes, 0 = never (NVS "tft_timeout")
static String mhzText(uint32_t hz) {    // 434.0125, five decimals only when needed
  char b[16];
  if (hz % 100) snprintf(b, sizeof(b), "%lu.%05lu", (unsigned long)(hz / 1000000UL), (unsigned long)(hz % 1000000UL / 10));
  else          snprintf(b, sizeof(b), "%lu.%04lu", (unsigned long)(hz / 1000000UL), (unsigned long)(hz % 1000000UL / 100));
  return String(b);
}
// Menu items; keep in sync with MENU_ITEMS below. Most labels are built at draw time (they show the
// current value) - see menuLabel().
enum MenuItem { MI_LINK_HEARD, MI_WATCH, MI_DSTAR, MI_M17, MI_TGREFL, MI_X2D, MI_STATIC, MI_MESH, MI_PAGER, MI_SYSTEM, MI_BATTERY, MI_MODE, MI_YSF, MI_POWER, MI_BRIGHT, MI_BATSAVER, MI_SCREEN_OFF, MI_TIMEOUT, MI_QUIET, MI_BANDS, MI_TZONE, MI_ROTATE, MI_CALLSCR, MI_STYLE, MI_LOGO, MI_RADIO, MI_FREQ, MI_CCODE, MI_RFPOWER, MI_CALIB, MI_TXLEVEL, MI_SNAP, MI_UNLINK,
                MI_WIFI, MI_PHONE, MI_QR, MI_SERVICES, MI_FIRMWARE, MI_CWID, MI_RESTART, MI_OFF, MI_ABOUT, MI_BACK,
                MG_TG, MG_RADIO, MG_NET, MG_SETTINGS, MG_SYSTEM,    // the groups: an item that opens its own page of items
                MI_COUNT };
static const char *MENU_ITEMS[] = { "Link TG", "Watch list", "D-Star reflectors", "M17 reflectors", "Talkgroups", "DMR talkgroup", "Static talkgroups", "UniversalMesh", "Pager", "System info", "Battery", "Mode", "YSF reflectors", "Power", "Brightness", "Battery saver", "Screen off", "Screen timeout", "Quiet hours", "Conditions", "Time zone", "Rotate 180", "Call screen", "Menu style", "Boot logo",
                                     "Radio setup", "Frequency", "Color code", "RF power", "Calibrate", "TX level", "Snapshots", "Disconnect talkgroups", "Wi-Fi networks", "Set up with phone", "Web page (QR code)", "Services",
                                     "Firmware update", "Send CW ID", "Restart hotspot", "Switch off", "About", "Back",
                                     "Talkgroups", "Radio", "Network", "Settings", "System" };
static_assert((int)(sizeof(MENU_ITEMS) / sizeof(MENU_ITEMS[0])) == MI_COUNT, "MENU_ITEMS and MenuItem must stay in sync");

// The first page has the groups (Talkgroups, Radio, Network, Settings, System) and Mode; a group opens its
// own page. menuGroup = the page shown, MG_HOME = the first one. The list is built each time it is shown,
// so it only offers what applies now (idea and approach from fernandofatech's CE fork, his menuBuild()):
// what belongs to the active mode comes first, Battery only on a board with a battery, Back last.
// menuIndex is the position in this list.
static bool tgrLinkActive();
static bool x2dActive();
static bool staticActive();
static void drawStaticPage();
static void drawWatchPage();
static void drawQuietPage();
static void pkOpen(uint8_t kind);
static void drawPickPage();
static bool pickInput(uint8_t ev);
enum : uint8_t { PK_DSTAR_, PK_M17_, PK_TGR_, PK_X2D_ };   // = PickKind below (used before it is declared)

// "Link TG <heard>" (DMR): the talkgroup of the call on now, else of the last call heard; not offered
// when it is linked already or a control ID (4000-5000). From fernandofatech's CE fork.
static uint32_t heardTg = 0;
static String heardCall;
static void heardTgUpdate() {
  heardTg = 0; heardCall = "";
  DmrCallInfo call = getDmrCallInfo();
  if (call.active && call.groupCall && call.talkgroup) {
    heardTg = call.talkgroup; heardCall = call.callsign.length() ? call.callsign : call.id;
  } else {
    DmrLastHeard h = getDmrLastHeard();
    if (h.valid && h.groupCall && h.talkgroup) { heardTg = h.talkgroup; heardCall = h.callsign; }
  }
  if (heardTg == dmrLinkedTg[2] || (heardTg >= 4000 && heardTg <= 5000)) heardTg = 0;
}

static uint8_t menuItems[MI_COUNT];
static int menuCount = 0;
static int menuIndex = 0;
static const uint8_t MG_HOME = MI_COUNT;
static uint8_t menuGroup = MG_HOME;
extern bool tftMenuWheel;               // setting (NVS "tft_menuwheel"), menu item "Menu style": wheel of icons or list
static void menuAdd(int i) { if (menuCount < MI_COUNT) menuItems[menuCount++] = i; }

static bool ysfNetworkActive() {                          // the modes whose network side is a YSF reflector
  return mmdvmActiveMode == MMDVM_MODE_YSF || mmdvmActiveMode == MMDVM_MODE_DMR2YSF ||
         mmdvmActiveMode == MMDVM_MODE_NXDN2YSF || mmdvmActiveMode == MMDVM_MODE_P252YSF;
}

// What belongs to the active mode: its talkgroups or reflectors
static void menuAddTg() {
  bool dmr = mmdvmActiveMode == MMDVM_MODE_DMR && modeDmrEnabled;
  heardTgUpdate();
  if (dmr && heardTg) menuAdd(MI_LINK_HEARD);
  if (ysfNetworkActive()) menuAdd(MI_YSF);
  if (mmdvmActiveMode == MMDVM_MODE_DSTAR) menuAdd(MI_DSTAR);
  if (mmdvmActiveMode == MMDVM_MODE_M17) menuAdd(MI_M17);
  if (tgrLinkActive()) menuAdd(MI_TGREFL);
  if (x2dActive()) menuAdd(MI_X2D);
  if (staticActive()) menuAdd(MI_STATIC);
  if (dmr) menuAdd(MI_UNLINK);
}

// Rebuilds the list; the selection stays on the same item when the list changes (another mode chosen)
static void menuBuild() {
  int had = (menuIndex >= 0 && menuIndex < menuCount) ? menuItems[menuIndex] : -1;
  menuCount = 0;
  switch (menuGroup) {
    case MG_TG:
      menuAddTg();
      break;
    case MG_RADIO:
      menuAdd(MI_RADIO); menuAdd(MI_FREQ);
      if (mmdvmModemMode(mmdvmActiveMode) == MMDVM_MODE_DMR) menuAdd(MI_CCODE);     // the radio side is DMR
      menuAdd(MI_RFPOWER);
      if (mmdvmActiveMode == MMDVM_MODE_DMR && modeDmrEnabled) menuAdd(MI_CALIB);   // the BER is measured on DMR calls
      menuAdd(MI_TXLEVEL);
      menuAdd(MI_CWID);
      break;
    case MG_NET:
      menuAdd(MI_WIFI); menuAdd(MI_PHONE); menuAdd(MI_QR); menuAdd(MI_SERVICES);
      break;
    case MG_SETTINGS:
      menuAdd(MI_BRIGHT); menuAdd(MI_SCREEN_OFF); menuAdd(MI_TIMEOUT); menuAdd(MI_QUIET); menuAdd(MI_CALLSCR); menuAdd(MI_BANDS); menuAdd(MI_STYLE); menuAdd(MI_ROTATE);
      menuAdd(MI_LOGO); menuAdd(MI_TZONE); menuAdd(MI_POWER);
      if (BOARD.hasBattery) { menuAdd(MI_BATTERY); menuAdd(MI_BATSAVER); }
      break;
    case MG_SYSTEM:
      menuAdd(MI_SYSTEM); menuAdd(MI_FIRMWARE); menuAdd(MI_SNAP); menuAdd(MI_RESTART);
      if (BOARD.hasBattery) menuAdd(MI_OFF);
      menuAdd(MI_ABOUT);
      break;
    default: {
      bool mesh = espnowMeshReady(), unread = mesh && espnowInboxUnread() > 0;
      if (unread) menuAdd(MI_MESH);                          // new mesh messages: first
      int before = menuCount;
      menuAddTg();
      if (menuCount - before > 1) { menuCount = before; menuAdd(MG_TG); }   // one item: no group around it
      menuAdd(MI_WATCH);
      menuAdd(MI_MODE); menuAdd(MG_RADIO); menuAdd(MG_NET); menuAdd(MG_SETTINGS); menuAdd(MG_SYSTEM);
      if (modePocsagEnabled) menuAdd(MI_PAGER);              // only while POCSAG is on
      if (mesh && !unread) menuAdd(MI_MESH);                 // only while UniversalMesh is on
      break;
    }
  }
  menuAdd(MI_BACK);
  menuIndex = 0;
  for (int i = 0; i < menuCount; i++) if (menuItems[i] == had) menuIndex = i;
}

// Shows a page of the menu with this item selected (-1 = the first one)
static void menuOpen(uint8_t group, int item = -1) {
  menuGroup = group;
  menuCount = 0;                                             // nothing to keep: menuBuild() starts on the first item
  menuBuild();
  for (int i = 0; i < menuCount; i++) if (menuItems[i] == item) menuIndex = i;
}
// One page back; false = this was the first page
static bool menuUp() {
  if (menuGroup == MG_HOME) return false;
  menuOpen(MG_HOME, menuGroup);
  return true;
}

static int pulsePhase = 0;
static bool appliedFlip = false;   // rotation currently set on the panel (setting tftFlip may change)

// 5 rows in text size 2 (same size as Recent Calls, readable from a distance); the list scrolls
// with the knob, the bar on the right shows where you are.
static const int MENU_ROWS = 5;
static int menuTop = 0;                                   // first item shown

// "Disconnect talkgroups" (a call to 4000, Fernando's dmrRequestUnlink() from PR #10): the label names
// the TG it drops when known, and says "sent" for a few seconds after a push (stays in the menu)
static unsigned long unlinkSentMs = 0;
// "Restart hotspot" needs a second push within a few seconds (CE does the same)
static unsigned long restartArmedMs = 0;                 // Restart or Switch off pushed once
static bool restartArmed() { return restartArmedMs && millis() - restartArmedMs < 5000; }
static String menuTgrLabel();
static String menuX2dLabel();
static String menuLabel(int i) {
  if (i == MI_POWER) return String("Power: ") + powerModeName(powerMode);
  if (i == MI_BATTERY) {
    float v; int pct; bool usb;
    if (!tftBatteryStatus(v, pct, usb)) return BOARD.hasBattery ? "Battery" : "Battery: none";
    return String("Battery: ") + (usb ? String("USB") : String(pct) + "%");
  }
  if (i == MI_MODE) return String("Mode: ") + (mmdvmActiveMode == MMDVM_MODE_NONE ? "off" : mmdvmModeName(mmdvmActiveMode));
  if (i == MI_YSF && ysfSettings.reflName[0]) return String("YSF: ") + ysfSettings.reflName;
  if (i == MI_BRIGHT) {                                   // steps 0..2 (off is not offered in the menu)
    static const char *const NAMES[] = {"Full", "Mid", "Dim"};
    return String("Brightness: ") + NAMES[constrain(lastOnStep, 0, 2)];
  }
  if (i == MI_STYLE) return String("Menu style: ") + (tftMenuWheel ? "wheel" : "simple");
  if (i == MI_BATSAVER) return String("Battery saver: ") + (tftBatterySaver ? "on" : "off");
  if (i == MI_CALLSCR) return String("Call screen: ") + (tftBigCall ? "big text" : "map");
  if (i == MI_ROTATE) { extern bool tftFlip; return String("Rotate 180: ") + (tftFlip ? "on" : "off"); }
  if (i == MI_UNLINK) {
    if (unlinkSentMs && millis() - unlinkSentMs < 3000) return "Disconnect: sent (4000)";
    return dmrLinkedTg[2] ? "Disconnect TG " + String(dmrLinkedTg[2]) : String(MENU_ITEMS[i]);
  }
  const bool armed = restartArmed() && i == menuItems[menuIndex];   // only the item that was pushed
  if (i == MI_RESTART && armed) return "Push again to restart";
  if (i == MI_OFF && armed) return "Push again: off";
  if (i == MI_TIMEOUT) return "Screen timeout: " + (tftScreenTimeoutMin ? String(tftScreenTimeoutMin) + " min" : String("never"));
  if (i == MI_BANDS) return String("Conditions: ") + (bandsOn() ? "on" : "off");
  if (i == MI_QUIET) return String("Quiet hours: ") + (quietHoursGet().on ? "on" : "off");
  if (i == MI_PHONE && wifiSetupApOn()) return "Set up with phone: on";
  if (i == MI_MESH) {
    int u = espnowInboxUnread();
    return u ? "UniversalMesh (" + String(u) + " new)" : String(MENU_ITEMS[i]);
  }
  if (i == MI_TXLEVEL) return "TX level: " + String(mmdvmTxLevel);
  if (i == MI_FREQ) return dmrRxFreq == dmrTxFreq ? "Frequency: " + mhzText(dmrRxFreq) : String(MENU_ITEMS[i]);
  if (i == MI_CCODE) return "Color code: " + String(dmrColorCode);
  if (i == MI_RFPOWER) return "RF power: " + String(dmrRfPower);
  if (i == MI_LINK_HEARD) return "Link TG " + String(heardTg) + (heardCall.length() ? " (" + heardCall + ")" : String(""));
  if (i == MI_DSTAR && dstarSettings.reflName[0]) return "D-Star: " + dstarLinkedName();
  if (i == MI_M17 && m17Settings.reflName[0]) return "M17: " + m17LinkedName();
  if (i == MI_TGREFL) return menuTgrLabel();
  if (i == MI_X2D) return menuX2dLabel();
  return MENU_ITEMS[i];
}

// Wheel style: icon (Open Iconic, see tft_menu_wheel.h) and colour of an item. A group and its items share a colour.
static const uint16_t WC_TG = RGB565(30, 130, 75), WC_MODE = RGB565(45, 95, 190), WC_RADIO = RGB565(200, 95, 20),
                      WC_NET = RGB565(0, 125, 145), WC_SET = RGB565(115, 75, 170), WC_SYS = RGB565(170, 45, 60),
                      WC_MESH = RGB565(0, 95, 135), WC_BACK = RGB565(75, 90, 105), WC_FAV = RGB565(185, 130, 0), WC_RED = RGB565(190, 25, 30),
                      WC_OFF = RGB565(45, 55, 65), WC_PAGER = RGB565(150, 50, 110);
static WheelIcon menuIcon(int i) {
  switch (i) {
    case MG_TG:         return {228, WC_TG, 0, nullptr};       // people
    case MI_LINK_HEARD: return {198, WC_TG, 0, nullptr};       // chain link
    case MI_WATCH:      return {258, WC_FAV, 0, nullptr};      // star
    case MI_X2D:        return {199, WC_TG, 0, nullptr};       // list
    case MI_YSF: case MI_DSTAR: case MI_M17: case MI_TGREFL: return {228, WC_TG, 0, nullptr};
    case MI_STATIC:     return {232, WC_TG, 0, nullptr};       // pin
    case MI_UNLINK:     return {121, WC_TG, 0, nullptr};       // cross
    case MI_MODE:       return {WHEEL_HT, WC_MODE, 0, nullptr};     // walkie-talkie
    case MG_RADIO:      return {WHEEL_TOWER, WC_RADIO, 0, nullptr}; // radio tower
    case MI_RADIO:      return {122, WC_RADIO, 0, nullptr};    // clipboard
    case MI_FREQ:       return {238, WC_RADIO, 0, nullptr};    // pulse
    case MI_CCODE:      return {261, WC_RADIO, 0, nullptr};    // tag
    case MI_RFPOWER:    return {253, WC_RADIO, 0, nullptr};    // signal bars
    case MI_CALIB:      return {263, WC_RADIO, 0, nullptr};    // target
    case MI_TXLEVEL:    return {85, WC_RADIO, 0, nullptr};     // sound bars
    case MI_CWID:       return {155, WC_RADIO, 0, nullptr};    // dots
    case MG_NET:        return {281, WC_NET, 0, nullptr};      // Wi-Fi
    case MI_WIFI:       return {281, WC_NET, 0, nullptr};
    case MI_PHONE:      return {230, WC_NET, 0, nullptr};      // phone
    case MI_QR:         return {179, WC_NET, 0, nullptr};      // four squares
    case MI_SERVICES:   return {239, WC_NET, 0, nullptr};      // puzzle piece
    case MG_SETTINGS:   return {129, WC_SET, 0, nullptr};      // gear
    case MI_BRIGHT:     return {259, WC_SET, 0, nullptr};      // sun
    case MI_SCREEN_OFF: return {223, WC_SET, 0, nullptr};      // moon
    case MI_TIMEOUT:    return {123, WC_SET, 0, nullptr};      // clock
    case MI_QUIET:      return {93, WC_SET, 0, nullptr};       // bell
    case MI_BANDS:      return {88, WC_SET, 0, nullptr};       // bar chart
    case MI_TZONE:      return {175, WC_SET, 0, nullptr};      // globe
    case MI_CALLSCR:    return {208, WC_SET, 0, nullptr};      // map
    case MI_STYLE:      return {200, WC_SET, 0, nullptr};      // list with blocks
    case MI_ROTATE:     return {243, WC_SET, 0, nullptr};      // round arrow
    case MI_LOGO:       return {185, WC_SET, 0, nullptr};      // picture
    case MI_POWER:      return {96, WC_SET, 0, nullptr};       // lightning
    case MI_BATTERY:    return {91, WC_SET, 0, nullptr};       // battery, full
    case MI_BATSAVER:   return {90, WC_SET, 0, nullptr};       // battery, empty
    case MG_SYSTEM:     return {282, WC_SYS, 0, nullptr};      // wrench
    case MI_SYSTEM:     return {188, WC_SYS, 0, nullptr};      // i
    case MI_FIRMWARE:   return {125, WC_SYS, 0, nullptr};      // cloud, down
    case MI_SNAP:       return {99, WC_SYS, 0, nullptr};       // box
    case MI_RESTART:    return {235, WC_SYS, 0, nullptr};      // power
    case MI_OFF:        return {121, WC_SYS, 0, nullptr};      // cross
    case MI_ABOUT:      return {240, WC_SYS, 0, nullptr};      // question mark
    case MI_PAGER:      return {WHEEL_PAGER, WC_PAGER, 0, nullptr};
    case MI_MESH:       return {WHEEL_MESH, WC_MESH, espnowMeshReady() ? espnowInboxUnread() : 0, nullptr};
    default:            return {80, WC_BACK, 0, nullptr};      // arrow left
  }
}

// Wheel style: one line (about 50 characters) that says what the item does
static String menuWhat(int i) {
  switch (i) {
    case MG_TG:         return dmrLinkedTg[2] ? "Linked to TG " + String(dmrLinkedTg[2]) + ". Link another or disconnect"
                                              : String("Link a talkgroup, favourites, disconnect");
    case MI_LINK_HEARD: return "Join the talkgroup you just heard";
    case MI_WATCH:      return "A message when somebody is heard";
    case MI_X2D:        return "Favourites and the list: pick one to link";
    case MI_YSF: case MI_DSTAR: case MI_M17: return "Choose the reflector to talk on";
    case MI_TGREFL:     return "Choose the talkgroup to talk on";
    case MI_STATIC:     return "Talkgroups that always stay on";
    case MI_UNLINK:     return "Leave the talkgroup you linked";
    case MI_MODE:       return "DMR, YSF or another mode, POCSAG on / off";
    case MG_RADIO:      return "Frequency, power, calibrate, TX level, CW ID";
    case MI_RADIO:      return "What to program in your radio";
    case MI_FREQ:       return "Move the hotspot to another frequency";
    case MI_CCODE:      return "Must be the same in your radio";
    case MI_RFPOWER:    return "How far the hotspot reaches";
    case MI_CALIB:      return "Bad audio? Tune the modem to your radio";
    case MI_TXLEVEL:    return "How strongly the modem modulates";
    case MI_CWID:       return "Send your callsign in Morse now";
    case MG_NET:        return "Wi-Fi, phone setup, web page, services";
    case MI_WIFI:       return "Switch to another network or add one";
    case MI_PHONE:      return "Do the settings on your phone";
    case MI_QR:         return "Scan the code to open the web page";
    case MI_SERVICES:   return "DAPNET, Telegram, MQTT, WireGuard: on / off";
    case MG_SETTINGS:   return "Screen, menu, time zone, power, battery";
    case MI_BRIGHT:     return "Push to change: full, mid, dim";
    case MI_SCREEN_OFF: return "Dark until you turn or push the knob";
    case MI_TIMEOUT:    return "Push to change: dark after this many minutes";
    case MI_QUIET: {
      QuietHours q = quietHoursGet();
      char a[8], b[8];
      quietText(q.from, a, sizeof(a));
      quietText(q.to, b, sizeof(b));
      return String(a) + " - " + b + ": no screen, no messages";
    }
    case MI_BANDS:      return "HF bands: a screen after the last callers";
    case MI_TZONE:      return "The right clock in another country";
    case MI_CALLSCR:    return "Push to change: map or big text";
    case MI_STYLE:      return "Push to change: wheel or simple list";
    case MI_ROTATE:     return "Turn the picture upside down";
    case MI_LOGO:       return "Choose the picture at start-up";
    case MI_POWER:      return "Push to change: speed or less power use";
    case MI_BATTERY:    return "Charge, voltage and calibration";
    case MI_BATSAVER:   return "Less bright on battery, so it lasts longer";
    case MG_SYSTEM:     return "Info, firmware update, snapshots, restart";
    case MI_SYSTEM:     return "Uptime, memory, temperature";
    case MI_FIRMWARE:   return "Look for a new version and install it";
    case MI_SNAP:       return "Save this setup or load another one";
    case MI_RESTART:    return restartArmed() ? "Push again to restart, turn to cancel" : "Push twice to restart";
    case MI_OFF:        return restartArmed() ? "Push again to switch off, turn to cancel" : "Push twice. A push on the knob starts it again";
    case MI_ABOUT:      return "Version, makers and license";
    case MI_MESH:       return "Messages over UniversalMesh: read and send";
    case MI_PAGER:      return "Send a page, see what came in and went out";
    default:            return menuGroup == MG_HOME ? "Close the menu" : "Back to the first page";
  }
}

// The wheel slides to the new item: from one step beside it to the middle in WHEEL_MS
static const unsigned long WHEEL_MS = 140;
static unsigned long wheelTurnMs = 0;             // 0 = at rest
static int wheelDir = 0;                          // 1 = turned right
static void wheelTurn(int dir) { wheelTurnMs = millis(); wheelDir = dir; }

static float wheelShift() {                       // how far it still has to go, 0 = at rest
  if (!wheelTurnMs) return 0;
  float t = (millis() - wheelTurnMs) / (float)WHEEL_MS;
  if (t >= 1) { wheelTurnMs = 0; return 0; }
  return wheelDir * (1 - t) * (1 - t);            // slows down at the end
}

static void drawMenuWheel() {
  WheelIcon icons[MI_COUNT];
  for (int i = 0; i < menuCount; i++) icons[i] = menuIcon(menuItems[i]);
  int item = menuItems[menuIndex];
  wheelDraw(g, icons, menuCount, menuIndex, wheelShift(), menuLabel(item), menuWhat(item));
}

static void drawMenuPage() {
  g->fillScreen(C_BG);
  String title = menuGroup == MG_HOME ? String("MENU") : String(MENU_ITEMS[menuGroup]);
  title.toUpperCase();
  drawHeader(menuGroup == MG_TG ? String("GROUPS") : title);
  menuBuild();
  const char *hint = menuGroup == MG_HOME ? "Turn=choose  Push=select  Hold=close" : "Turn=choose  Push=select  Hold=back";
  if (tftMenuWheel) {
    drawMenuWheel();
    centerText(hint, g->height() - 11, 1, C_DIM);
    flush();
    return;
  }
  if (menuIndex < menuTop) menuTop = menuIndex;           // keep the selection in view
  if (menuIndex >= menuTop + MENU_ROWS) menuTop = menuIndex - MENU_ROWS + 1;
  const int16_t ROW_H = 26, Y0 = 28, BAR_X = g->width() - 6;
  if (menuTop > max(0, menuCount - MENU_ROWS)) menuTop = max(0, menuCount - MENU_ROWS);   // list got shorter
  for (int r = 0; r < MENU_ROWS && menuTop + r < menuCount; r++) {
    int i = menuTop + r;
    int16_t y = Y0 + r * ROW_H;
    bool sel = (i == menuIndex);
    if (sel) g->fillRoundRect(4, y - 4, BAR_X - 10, ROW_H - 2, 3, C_BAR);
    String label = menuLabel(menuItems[i]);
    printFit(label, 12, y, 2, sel ? RGB565_WHITE : C_MUTED, 23);
    if (menuItems[i] > MI_BACK) printFit(">", BAR_X - 24, y, 2, sel ? RGB565_WHITE : C_DIM, 1);   // opens a page of its own
  }
  if (menuCount > MENU_ROWS) {                            // scrollbar
    int16_t trackY = Y0 - 4, trackH = MENU_ROWS * ROW_H - 2;
    int16_t thumbH = max(8, trackH * MENU_ROWS / menuCount);
    int16_t thumbY = trackY + (trackH - thumbH) * menuTop / (menuCount - MENU_ROWS);
    g->fillRoundRect(BAR_X, trackY, 3, trackH, 1, C_BAR);
    g->fillRoundRect(BAR_X, thumbY, 3, thumbH, 1, C_MUTED);
  }
  centerText(hint, g->height() - 11, 1, C_DIM);
  flush();
}

static void drawAboutPage() {
  g->fillScreen(C_BG);
  drawHeader("ABOUT");
  int16_t y = 30;
  centerText("ESP32 MMDVM Hotspot", y, 2, RGB565_WHITE);     y += 20;
  centerText("PD2EMC & PD8JO", y, 1, C_ORANGE);               y += 14;
  centerText("Version " + firmwareVersion, y, 1, C_MUTED);    y += 12;
  centerText(String(BOARD.name), y, 1, C_MUTED);              y += 18;
  centerText("Free for licensed hams", y, 1, C_DIM);          y += 12;
  centerText("github.com/javastraat/", y, 1, C_DIM);          y += 10;
  centerText("esp32_mmdvm_hotspot", y, 1, C_DIM);             y += 18;
  centerText("73!", y, 1, C_GREEN);
  centerText("Push=menu  Hold=main screen", g->height() - 24, 1, C_DIM);
  flush();
}

// ---- Today: calls, airtime, busiest talkgroups (reset at midnight) -----------------------------
// fernandofatech's Community Edition fork, taken over with credit (no translations / privacy mode).
// Here a page in the rotation after Recent Calls (his fork has it in the menu).
static String fmtDur(uint32_t s) {
  if (s >= 3600) return String(s / 3600) + "h" + (s % 3600 / 60 < 10 ? "0" : "") + String(s % 3600 / 60);
  if (s >= 60) return String(s / 60) + " min " + String(s % 60) + " s";
  return String(s) + " s";
}

static void drawTodayPage() {
  DmrTodayStats d = getDmrToday();
  g->fillScreen(C_BG);
  drawHeader("TODAY");
  g->setTextSize(1);
  auto row = [&](int y, const char *k, const String &v, uint16_t c) {
    g->setTextColor(C_DIM); g->setCursor(8, y); g->print(k);
    printFit(v, 96, y, 1, c, 36);
  };
  row(30, "Calls", String(d.calls) + "  (your radio " + String(d.rfCalls) + ")", RGB565_WHITE);
  row(46, "On air", fmtDur(d.airSec) + "  (you " + fmtDur(d.rfAirSec) + ")", RGB565_WHITE);
  row(62, "Longest", d.longestSec ? fmtDur(d.longestSec) + "  " + d.longestCallsign : String("-"), C_MUTED);
  g->setTextColor(C_DIM); g->setCursor(8, 82); g->print("Busiest talkgroups");
  if (!d.tgCount) printFit("none yet", 8, 98, 1, C_MUTED, 40);
  uint16_t maxC = d.tgCount ? d.tgCalls[0] : 1;
  for (int i = 0; i < d.tgCount && i < 3; i++) {
    int y = 96 + i * 14;
    printFit("TG " + String(d.tg[i]), 8, y, 1, C_ORANGE, 10);
    int w = 150 * d.tgCalls[i] / max<uint16_t>(maxC, 1);
    g->fillRoundRect(80, y, max(w, 3), 8, 2, C_GREEN);
    printFit(String(d.tgCalls[i]), 236, y, 1, C_MUTED, 6);
  }
  centerText("Turn=pages  Hold=menu", g->height() - 11, 1, C_DIM);
  flush();
}

// ---- Band conditions (HF) and solar data, from HamQSL.com by N0NBH and NOAA (system_bands.h) ----
static void drawBandsPage() {
  static const uint16_t RED = RGB565(255, 95, 85);
  g->fillScreen(C_BG);
  drawHeader("CONDITIONS");
  BandData d;
  if (!bandsGet(d)) {
    String why = bandsWhy();
    centerText("Band conditions", 56, 2, C_MUTED);
    printFit(why, max(4, (int)(g->width() - (int)why.length() * 6) / 2), 86, 1, C_ORANGE, 52);
  } else {
    auto small = [](int x, int y, const char *t, uint16_t c) { g->setTextSize(1); g->setTextColor(c); g->setCursor(x, y); g->print(t); };
    int now = bandsDayNow();                       // day or night here: that column stands out
    if (now >= 0) g->fillRoundRect(now ? 98 : 158, 23, 60, 100, 3, C_BAR);
    small(104, 26, "Day", now == 1 ? RGB565_WHITE : C_MUTED);
    small(164, 26, "Night", now == 0 ? RGB565_WHITE : C_MUTED);
    for (int i = 0; i < BANDS; i++) {
      int y = 38 + i * 22;
      printFit(BAND_NAMES[i], 8, y, 2, RGB565_WHITE, 7);
      for (int night = 0; night < 2; night++) {
        uint8_t c = d.cond[i][night];
        printFit(bandCondText(c), night ? 164 : 104, y, 2, c == BC_GOOD ? C_GREEN : c == BC_FAIR ? C_ORANGE : c == BC_POOR ? RED : C_DIM, 4);
      }
    }
    static const char *const NAMES[4] = {"SFI", "A", "K", "Spots"};
    const int values[4] = {d.flux, d.a, d.k, d.spots};
    for (int i = 0; i < 4; i++) {
      int y = 38 + i * 22;
      small(232, y + 4, NAMES[i], C_MUTED);
      uint16_t c = i == 2 && d.k >= 5 ? RED : i == 2 && d.k == 4 ? C_ORANGE : RGB565_WHITE;   // K 5 and more: a storm
      printFit(values[i] < 0 ? String("-") : String(values[i]), 268, y, 2, c, 4);
    }
    String warn = bandsWarning(d);
    if (warn.length()) printFit(warn, max(4, (int)(g->width() - (int)warn.length() * 6) / 2), 126, 1, C_ORANGE, 52);
    small(8, 138, d.noaa ? "NOAA, only the numbers" : warn.length() ? "HAMQSL.com, N0NBH + NOAA" : "HAMQSL.com, N0NBH", C_DIM);
    bool old = bandsOld(d, (uint32_t)time(nullptr));
    String when = (old ? "old: " : "updated ") + bandsWhen(d);
    printFit(when, g->width() - 8 - (int)when.length() * 6, 138, 1, old ? C_ORANGE : C_DIM, 26);
  }
  centerText("Turn=pages  Hold=menu", g->height() - 11, 1, C_DIM);
  flush();
}

// ---- Radio setup: what to program in the radio's channel ---------------------------------------
static void drawRadioPage() {
  extern uint32_t userDmrId;
  g->fillScreen(C_BG);
  drawHeader("RF SETUP");
  bool simplex = dmrRxFreq == dmrTxFreq;
  auto row = [&](int y, const char *k, const String &v, uint8_t size, uint16_t c) {
    g->setTextSize(1); g->setTextColor(C_MUTED); g->setCursor(8, y + (size > 1 ? 4 : 0)); g->print(k);
    printFit(v, 100, y, size, c, size > 1 ? 16 : 36);
  };
  if (simplex) row(28, "Frequency", mhzText(dmrRxFreq) + " MHz", 2, C_GREEN);
  else {
    row(28, "Radio RX", mhzText(dmrTxFreq) + " MHz", 2, C_GREEN);   // the radio listens to what the hotspot sends
    row(48, "Radio TX", mhzText(dmrRxFreq) + " MHz", 2, C_GREEN);
  }
  int y = simplex ? 52 : 72;
  row(y,      "Color code", String(dmrColorCode), 2, RGB565_WHITE);
  row(y + 22, "Time slot",  simplex ? String("2") : String("1 or 2"), 2, RGB565_WHITE);
  row(y + 44, "Your ID",    String(userDmrId) + "  " + (userCallsign.length() ? userCallsign : String("NOCALL")), 1, C_MUTED);
  centerText("Push=menu  Hold=main screen", g->height() - 24, 1, C_DIM);
  flush();
}

// ---- Wi-Fi networks (knob only) -----------------------------------------------------------------
// From fernandofatech's Community Edition fork (github.com/fernandofatech/esp32-mmdvm-hotspot-ce):
// saved list, search, on-screen keyboard and join - his code, adapted to this firmware (no
// translations / privacy mode, our slot switch request, a status line instead of his pop-up).
//
// Saved list: the saved slots with the signal from a scan; push connects. Its last row opens the
// search: every network in range, strongest first. Picking one that is saved connects to that
// slot; an open one is tried at once; one with a password opens an on-screen keyboard (turn walks
// the keys, push types). Once it has connected: "Save to" - pick the slot (the free / same-name one is
// pre-selected) and its name (pre-filled with the slot's current name, same keyboard). A wrong password
// never gets that far. (Slot + name choice after connecting added here, not in the CE fork.)
extern String wifiSlotLabel[WIFI_SLOT_COUNT];
extern String wifiSlotSsid[WIFI_SLOT_COUNT];
enum WifiView : uint8_t { WV_SAVED, WV_SCAN, WV_KEYS, WV_SLOT, WV_TRYING };   // order: >= WV_KEYS = typing/choosing
static uint8_t wifiView = WV_SAVED;
static int wifiSel = 0;                      // saved list: index among the saved slots, n = "Search"
static int8_t wifiRssi[WIFI_SLOT_COUNT];     // 0 = not seen in the scan
static bool wifiScanning = false;
static int wifiConnecting = -1;              // slot being switched to, -1 = none
static unsigned long wifiConnectMs = 0;
static bool wifiSwitchFailed = false;        // last switch did not connect
static String wifiNote;                      // short result line on the saved list ("Connected and saved")
static unsigned long wifiNoteUntil = 0;
static unsigned long wifiLastInputMs = 0;    // typing a password may take longer than the manual-mode hold

struct ScanNet { char ssid[33]; int8_t rssi; bool open; int8_t slot; };
static const int SCAN_MAX = 16;
static ScanNet scanNets[SCAN_MAX];
static int scanCount = 0;                    // -1 = never scanned
static int scanSel = 0;                      // index in scanNets, scanCount = "Search again"
static const int LIST_ROWS = 6;              // rows that fit between header and hint

static char kbSsid[33];                      // network the password is for
static char kbText[65];                      // WPA2 passphrase: up to 63 characters
static uint8_t kbLen = 0;
static int kbSel = 0;
static uint8_t kbMode = 0;                   // 0 = abc, 1 = ABC, 2 = symbols
static bool kbHide = false;
static bool tryFailed = false;               // keyboard shows "did not connect"
static bool kbTooShort = false;              // OK with less than 8 characters (WPA minimum)
static bool tryWasOpen = false;              // the network being tried has no password
static uint8_t kbTarget = 0;                 // what the keyboard types: 0 = password, 1 = slot name, 2 = snapshot name, 3 = YSF search, 4 = search in another picker
static char kbName[21];                      // slot name, max 20 characters like the web page
static uint8_t kbNameLen = 0;
static int slotSel = 0;                      // "Save to" list: selected slot

static int wifiSaved(int *slots) {
  int n = 0;
  for (int i = 0; i < WIFI_SLOT_COUNT; i++) if (wifiSlotUsed(wifiSlotSsid[i])) slots[n++] = i;
  return n;
}

static String wifiShownName(int slot) {
  return wifiSlotLabel[slot].length() ? wifiSlotLabel[slot] + " (" + wifiSlotSsid[slot] + ")" : wifiSlotSsid[slot];
}

static uint8_t wifiScanRetries = 0;
static bool wifiScanDeferred = false;        // asked for while a chosen network was being joined

// A network chosen here (or by Improv) is being joined: no scan and no hold now, they would disturb
// that connect from this task. The scan starts when the WiFi task is done (wifiPollScan).
static void wifiStartScan() {
  memset(wifiRssi, 0, sizeof(wifiRssi));
  wifiScanRetries = 0;
  wifiScanDeferred = wifiConnectBusy();
  if (wifiScanDeferred) { wifiScanning = true; return; }
  wifiScanHold(15000);                       // no connection attempt while scanning: it aborts the scan
  wifiScanning = WiFi.scanNetworks(true /* async */, false) == WIFI_SCAN_RUNNING;
}

static bool wifiPollScan() {                 // true when results arrived
  if (!wifiScanning) return false;
  if (wifiScanDeferred) {
    if (wifiConnectBusy()) return false;
    uint8_t retries = wifiScanRetries;
    wifiStartScan();
    wifiScanRetries = retries;
    return false;
  }
  int n = WiFi.scanComplete();
  if (n == WIFI_SCAN_RUNNING) return false;
  if (n < 0 && wifiConnectBusy()) {          // a chosen network stopped the scan: search again after it
    wifiScanDeferred = true;
    return false;
  }
  if (n < 0 && wifiScanRetries < 2) {        // failed (a connection attempt got in the way): again
    wifiScanRetries++;
    wifiScanHold(15000);
    wifiScanning = WiFi.scanNetworks(true, false) == WIFI_SCAN_RUNNING;
    if (wifiScanning) return false;
  }
  wifiScanning = false;
  wifiScanHold(5000);                        // time to pick one before reconnect attempts resume
  scanCount = 0;
  for (int k = 0; k < n; k++) {
    String ssid = WiFi.SSID(k);
    int8_t rssi = WiFi.RSSI(k);
    for (int i = 0; i < WIFI_SLOT_COUNT; i++)
      if (wifiSlotUsed(wifiSlotSsid[i]) && ssid == wifiSlotSsid[i] && (wifiRssi[i] == 0 || rssi > wifiRssi[i]))
        wifiRssi[i] = rssi;
    if (!ssid.length()) continue;                       // hidden network: no name to show or join
    int at = -1;
    for (int j = 0; j < scanCount; j++) if (ssid == scanNets[j].ssid) at = j;
    if (at >= 0) { if (rssi > scanNets[at].rssi) scanNets[at].rssi = rssi; continue; }   // same name, other AP
    if (scanCount == SCAN_MAX) {                        // full: keep the strongest
      int weakest = 0;
      for (int j = 1; j < SCAN_MAX; j++) if (scanNets[j].rssi < scanNets[weakest].rssi) weakest = j;
      if (rssi <= scanNets[weakest].rssi) continue;
      at = weakest;
    } else {
      at = scanCount++;
    }
    strlcpy(scanNets[at].ssid, ssid.c_str(), sizeof(scanNets[at].ssid));
    scanNets[at].rssi = rssi;
    scanNets[at].open = WiFi.encryptionType(k) == WIFI_AUTH_OPEN;
    scanNets[at].slot = -1;
    for (int i = 0; i < WIFI_SLOT_COUNT; i++) if (wifiSlotUsed(wifiSlotSsid[i]) && ssid == wifiSlotSsid[i]) scanNets[at].slot = i;
  }
  for (int a = 1; a < scanCount; a++)                   // strongest first
    for (int b = a; b > 0 && scanNets[b].rssi > scanNets[b - 1].rssi; b--) {
      ScanNet t = scanNets[b]; scanNets[b] = scanNets[b - 1]; scanNets[b - 1] = t;
    }
  WiFi.scanDelete();
  return true;
}

static void iconSignal(int16_t x, int16_t y, int8_t rssi) {   // 4 bars, 13 x 10
  int bars = rssi >= -55 ? 4 : rssi >= -67 ? 3 : rssi >= -78 ? 2 : rssi ? 1 : 0;
  for (int i = 0; i < 4; i++)
    g->fillRect(x + i * 3, y + 9 - (i + 1) * 2 - 1, 2, (i + 1) * 2 + 1, i < bars ? C_GREEN : C_ICON_OFF);
}

static void iconLock(int16_t x, int16_t y, uint16_t c) {      // padlock, 7 x 9
  g->drawRoundRect(x + 1, y, 5, 6, 2, c);
  g->fillRect(x, y + 4, 7, 5, c);
}

static int listTop(int sel, int count) {     // first row shown so that the selection is visible
  int top = sel - LIST_ROWS + 2;
  if (top > count - LIST_ROWS) top = count - LIST_ROWS;
  return top < 0 ? 0 : top;
}

static void drawWifiSaved() {
  int slots[WIFI_SLOT_COUNT];
  int n = wifiSaved(slots);
  g->fillScreen(C_BG);
  drawHeader("WI-FI");
  bool sta = WiFi.status() == WL_CONNECTED;
  int rows = n + 2, top = listTop(wifiSel, rows);          // the saved ones, search, Back
  for (int i = top; i < rows && i < top + LIST_ROWS; i++) {
    int16_t y = 28 + (i - top) * 18;
    bool sel = i == wifiSel;
    if (sel) g->fillRoundRect(2, y - 5, g->width() - 4, 18, 3, C_BAR);
    if (i == n + 1) { printFit("Back", 20, y, 1, sel ? RGB565_WHITE : C_MUTED, 40); continue; }
    if (i == n) {                                       // search
      g->drawCircle(10, y + 2, 3, C_ORANGE);
      g->drawLine(12, y + 5, 15, y + 8, C_ORANGE);
      printFit(n ? "Search for networks..." : "No saved networks: search...", 20, y, 1, sel ? RGB565_WHITE : C_ORANGE, 40);
      continue;
    }
    int s = slots[i];
    bool cur = sta && WiFi.SSID() == wifiSlotSsid[s];
    g->fillCircle(10, y + 3, 3, cur ? C_GREEN : C_ICON_OFF);
    printFit(wifiShownName(s), 20, y, 1, sel ? RGB565_WHITE : C_MUTED, 34);
    String sig = wifiConnecting == s ? String("connecting") : wifiScanning ? String("...")
               : wifiRssi[s] ? String(wifiRssi[s]) + " dBm" : String("not seen");
    printFit(sig, 236, y, 1, wifiConnecting == s ? C_ORANGE : wifiRssi[s] ? C_GREEN : C_DIM, 14);
  }
  String hint = wifiSel > n ? "push: back" : wifiSel == n ? "push: search   hold: back" : "turn: move   push: connect   hold: back";
  uint16_t hc = C_DIM;
  if (wifiSwitchFailed && wifiConnecting < 0) { hint = "did not connect: back to the usual order"; hc = C_ORANGE; }
  if (wifiNote.length() && millis() < wifiNoteUntil) { hint = wifiNote; hc = C_GREEN; }
  centerText(hint, g->height() - 24, 1, hc);
  flush();
}

static void drawWifiScan() {
  g->fillScreen(C_BG);
  drawHeader("NETWORKS");
  if (wifiScanning || scanCount < 0) {
    centerText("Searching...", 70, 2, C_ORANGE);
    centerText("a few seconds", 96, 1, C_DIM);
  } else {
    int rows = scanCount + 2, top = listTop(scanSel, rows);        // the networks, search again, Back
    bool sta = WiFi.status() == WL_CONNECTED;
    for (int i = top; i < rows && i < top + LIST_ROWS; i++) {
      int16_t y = 28 + (i - top) * 18;
      bool sel = i == scanSel;
      if (sel) g->fillRoundRect(2, y - 5, g->width() - 4, 18, 3, C_BAR);
      if (i > scanCount) { printFit("Back", 20, y, 1, sel ? RGB565_WHITE : C_MUTED, 40); continue; }
      if (i == scanCount) {
        printFit(scanCount ? "Search again" : "Nothing found: search again", 20, y, 1, sel ? RGB565_WHITE : C_ORANGE, 40);
        continue;
      }
      const ScanNet &w = scanNets[i];
      bool cur = sta && WiFi.SSID() == w.ssid;
      iconSignal(4, y - 1, w.rssi);
      printFit(w.ssid, 22, y, 1, sel ? RGB565_WHITE : cur ? C_GREEN : C_MUTED, 30);
      String tag = cur ? "in use" : w.slot >= 0 ? "saved" : w.open ? "open" : "";
      if (tag.length()) printFit(tag, 222, y, 1, cur || w.slot >= 0 ? C_GREEN : C_ORANGE, 7);
      if (!w.open) iconLock(268, y - 1, C_MUTED);
      printFit(String(w.rssi), 284, y, 1, C_DIM, 4);
    }
    if (rows > LIST_ROWS) {                    // where am I in a long list
      int h = 18 * LIST_ROWS - 6, bar = max(8, h * LIST_ROWS / rows);
      int pos = (h - bar) * top / max(1, rows - LIST_ROWS);
      g->fillRect(g->width() - 3, 23, 2, h, C_BAR);
      g->fillRect(g->width() - 3, 23 + pos, 2, bar, C_MUTED);
    }
  }
  centerText("push: join   hold: back", g->height() - 24, 1, C_DIM);
  flush();
}

// On-screen keyboard: 4 rows of keys + a row of actions, walked in reading order by the knob
// (turning past the end wraps to the start, so the actions are close from both sides).
static const char *const KB_ROWS[3][4] = {
  {"1234567890-", "qwertyuiop=", "asdfghjkl;'", "zxcvbnm,./_"},
  {"1234567890_", "QWERTYUIOP+", "ASDFGHJKL:\"", "ZXCVBNM<>?@"},
  {"1234567890#", "!@$%^&*()_+", "-=[]{}\\|;:'", "\",.<>/?`~"},
};
enum KbAction : uint8_t { KA_CASE, KA_SYM, KA_SPACE, KA_DEL, KA_SHOW, KA_OK, KA_COUNT };
static const int KB_TOP = 57, KB_KEY_H = 19, KB_COLS = 11;

static int kbKeyCount() {
  int n = 0;
  for (int r = 0; r < 4; r++) n += strlen(KB_ROWS[kbMode][r]);
  return n + KA_COUNT;
}

// Key k: its character (0 for an action), action, and box on the screen
static char kbKey(int k, int &act, int16_t &x, int16_t &y, int16_t &w) {
  const int kw = g->width() / KB_COLS;
  for (int r = 0; r < 4; r++) {
    int len = strlen(KB_ROWS[kbMode][r]);
    if (k < len) {
      act = -1;
      x = (g->width() - len * kw) / 2 + k * kw; y = KB_TOP + r * (KB_KEY_H + 1); w = kw - 2;
      return KB_ROWS[kbMode][r][k];
    }
    k -= len;
  }
  const int aw = g->width() / KA_COUNT;
  act = k; x = k * aw + 1; y = KB_TOP + 4 * (KB_KEY_H + 1) + 2; w = aw - 2;
  return 0;
}

static void kbOpen(const char *ssid) {
  if (strcmp(kbSsid, ssid) != 0) { kbLen = 0; kbText[0] = 0; }   // same network again: keep what was typed
  strlcpy(kbSsid, ssid, sizeof(kbSsid));
  kbSel = 0; kbMode = 0; kbHide = false; tryFailed = false; kbTarget = 0;
  wifiView = WV_KEYS;
}

static void slotOpen(const char *ssid) {      // "Save to" list, the suggested slot pre-selected
  strlcpy(kbSsid, ssid, sizeof(kbSsid));
  slotSel = wifiSlotFor(ssid);
  wifiView = WV_SLOT;
}

static String ysfSearchLine();
static String pkSearchLine();
static String snapNote;                       // snapshot name keyboard: what is wrong with the name

static void nameOpen(int slot) {              // name keyboard, pre-filled with the slot's current name
  strlcpy(kbName, wifiSlotLabel[slot].c_str(), sizeof(kbName));
  kbNameLen = strlen(kbName);
  kbSel = 0; kbMode = 0; kbTarget = 1;
  wifiView = WV_KEYS;
}

static void wifiJoin(const char *ssid, const char *pass) {   // connect only; saved after the slot choice
  if (wifiRequestTry(ssid, pass, WIFI_SAVE_ASK)) {
    strlcpy(kbSsid, ssid, sizeof(kbSsid));
    wifiView = WV_TRYING; tryFailed = false;
    addLogMessage(String("[TFT Task] Joining \"") + ssid + "\" from the screen");
  }
}

static void drawWifiKeys() {
  bool name = kbTarget != 0;
  g->fillScreen(C_BG);
  drawHeader(kbTarget >= 3 ? "SEARCH" : name ? "NAME" : "PASSWORD");
  if (kbTarget == 2) printFit(snapNote.length() ? snapNote : String("Name for this setup"), 6, 24, 1, snapNote.length() ? C_ORANGE : C_MUTED, 52);
  else if (kbTarget >= 3) printFit(kbTarget == 3 ? ysfSearchLine() : pkSearchLine(), 6, 24, 1, C_MUTED, 52);
  else if (name) printFit("Name for slot " + String(slotSel) + " (" + kbSsid + ")", 6, 24, 1, C_MUTED, 52);
  else if (tryFailed) printFit("Did not connect: check the password", 6, 24, 1, C_ORANGE, 52);
  else if (kbTooShort) printFit("A Wi-Fi password has at least 8 characters", 6, 24, 1, C_ORANGE, 52);
  else printFit("for " + String(kbSsid), 6, 24, 1, C_MUTED, 52);
  // typed text: size 2, the end stays visible (the name is never hidden)
  const char *buf = name ? kbName : kbText;
  int len = name ? kbNameLen : kbLen;
  bool hide = kbHide && !name;
  g->drawRoundRect(2, 34, g->width() - 4, 20, 3, C_DIM);
  String shown;
  for (int i = 0; i < len; i++) shown += (hide && i < len - 1) ? '*' : buf[i];
  const int fit = (g->width() - 16) / 12 - 1;
  if ((int)shown.length() > fit) shown = shown.substring(shown.length() - fit);
  printFit(shown, 7, 37, 2, RGB565_WHITE, fit);
  if ((millis() / 500) % 2) g->fillRect(7 + shown.length() * 12, 37, 2, 15, C_GREEN);   // cursor
  static const char *const ACT[] = {"aA", "#+=", "space", "del", "show", "OK"};
  int n = kbKeyCount();
  for (int k = 0; k < n; k++) {
    int act; int16_t x, y, w;
    char c = kbKey(k, act, x, y, w);
    bool sel = k == kbSel;
    uint16_t face = sel ? C_GREEN : act == KA_OK ? RGB565(25, 80, 50) : C_BAR;
    g->fillRoundRect(x, y, w, KB_KEY_H, 3, face);
    uint16_t ink = sel ? C_BG : RGB565_WHITE;
    if (act < 0) {
      g->setTextSize(2); g->setTextColor(ink);
      g->setCursor(x + (w - 12) / 2, y + 2); g->print(c);
    } else {
      String t = act == KA_CASE ? (kbMode == 1 ? "abc" : "ABC") : act == KA_SYM ? (kbMode == 2 ? "abc" : "#+=")
               : act == KA_SHOW ? String(kbHide ? "show" : "hide") : String(ACT[act]);
      g->setTextSize(1); g->setTextColor(ink);
      g->setCursor(x + (w - (int)t.length() * 6) / 2, y + 6); g->print(t);
    }
  }
  flush();
}

// "Save to": the 6 slots with their name and the network in them now
static void drawWifiSlots() {
  g->fillScreen(C_BG);
  drawHeader("SAVE TO");
  printFit("Connected to " + String(kbSsid) + " - save in slot:", 6, 24, 1, C_GREEN, 52);
  bool sta = WiFi.status() == WL_CONNECTED;
  for (int i = 0; i < WIFI_SLOT_COUNT; i++) {
    int16_t y = 40 + i * 16;
    bool sel = i == slotSel;
    if (sel) g->fillRoundRect(2, y - 4, g->width() - 4, 16, 3, C_BAR);
    printFit(String(i), 8, y, 1, sel ? RGB565_WHITE : C_DIM, 1);
    printFit(wifiSlotLabel[i], 22, y, 1, sel ? RGB565_WHITE : C_MUTED, 20);
    bool used = wifiSlotUsed(wifiSlotSsid[i]);
    bool cur = used && sta && WiFi.SSID() == wifiSlotSsid[i];
    String what = !used ? String("empty") : wifiSlotSsid[i] == kbSsid ? String("this network") : wifiSlotSsid[i];
    printFit(what, 150, y, 1, !used || wifiSlotSsid[i] == kbSsid ? C_GREEN : cur ? C_ORANGE : C_DIM, 22);
  }
  bool replaces = wifiSlotUsed(wifiSlotSsid[slotSel]) && wifiSlotSsid[slotSel] != kbSsid;
  centerText(replaces ? String("replaces " + wifiSlotSsid[slotSel] + "   hold: don't save") : String("push: choose   hold: don't save"),
             g->height() - 24, 1, replaces ? C_ORANGE : C_DIM);
  flush();
}

static void drawWifiTrying() {
  g->fillScreen(C_BG);
  drawHeader("WI-FI");
  centerText("Connecting to", 46, 1, C_MUTED);
  String name = kbSsid;
  centerText(name.length() > 25 ? name.substring(0, 25) : name, 62, 2, RGB565_WHITE);
  int dots = (millis() / 400) % 4;
  for (int i = 0; i < 3; i++) g->fillCircle(g->width() / 2 - 12 + i * 12, 96, 3, i < dots ? C_GREEN : C_ICON_OFF);
  centerText("then you choose the slot and name", 116, 1, C_DIM);
  flush();
}

static void drawWifiPage() {
  switch (wifiView) {
    case WV_SCAN:   drawWifiScan(); break;
    case WV_KEYS:   drawWifiKeys(); break;
    case WV_SLOT:   drawWifiSlots(); break;
    case WV_TRYING: drawWifiTrying(); break;
    default:        drawWifiSaved(); break;
  }
}

// ---- Web page QR code: point the phone camera at the screen, no IP to type ----------------------
static uint8_t qrBits[57 * 57 / 8 + 1];
static int qrSize = 0;
static void qrCapture(esp_qrcode_handle_t q) {
  qrSize = esp_qrcode_get_size(q);
  memset(qrBits, 0, sizeof(qrBits));
  for (int y = 0; y < qrSize; y++)
    for (int x = 0; x < qrSize; x++)
      if (esp_qrcode_get_module(q, x, y)) { int k = y * qrSize + x; qrBits[k >> 3] |= 1 << (k & 7); }
}

// QR code of text, white quiet zone included, at (x0, y0) and at most maxSide pixels wide.
// Returns its side in pixels, 0 when the text does not fit in a QR code.
static int drawQrCode(const String &text, int x0, int y0, int maxSide) {
  esp_qrcode_config_t cfg = ESP_QRCODE_CONFIG_DEFAULT();
  cfg.display_func = qrCapture;
  cfg.max_qrcode_version = 10;
  qrSize = 0;
  esp_qrcode_generate(&cfg, text.c_str());
  if (qrSize <= 0) return 0;
  int scale = min(4, maxSide / (qrSize + 4));
  int side = (qrSize + 4) * scale;
  g->fillRect(x0, y0, side, side, RGB565_WHITE);
  for (int y = 0; y < qrSize; y++)
    for (int x = 0; x < qrSize; x++) {
      int k = y * qrSize + x;
      if (qrBits[k >> 3] & (1 << (k & 7))) g->fillRect(x0 + (x + 2) * scale, y0 + (y + 2) * scale, scale, scale, RGB565(0, 0, 0));
    }
  return side;
}

static void drawQrPage() {
  extern String mdnsHostname;
  bool ap = !(WiFi.getMode() & WIFI_MODE_STA) || WiFi.status() != WL_CONNECTED;
  String ip = (ap ? WiFi.softAPIP() : WiFi.localIP()).toString();
  String url = "http://" + ip + "/";
  g->fillScreen(C_BG);
  drawHeader("WEB PAGE");
  int side = drawQrCode(url, 8, 26, 130);
  if (side > 0) {
    int tx = 8 + side + 12;
    g->setTextSize(1); g->setTextColor(C_MUTED);
    g->setCursor(tx, 36); g->print("Scan with the phone");
    g->setCursor(tx, 48); g->print("camera to open the");
    g->setCursor(tx, 60); g->print("dashboard:");
    g->setTextColor(C_GREEN); g->setCursor(tx, 80); g->print(ip);
    g->setTextColor(C_DIM); g->setCursor(tx, 96); g->print(mdnsHostname + ".local");
    if (ap) { g->setTextColor(C_ORANGE); g->setCursor(tx, 112); g->print("Join its Wi-Fi first"); }
  }
  centerText("Push=menu  Hold=main screen", g->height() - 24, 1, C_DIM);
  flush();
}

// ---- Set up with phone: the setup access point now, and a QR code to join it ---------------------
// For a first setup without Wi-Fi, or on the road (phone hotspot instead of the home network): no
// waiting until every saved network has failed. The phone camera joins the AP from the code, the
// captive portal then opens the web pages (setup wizard, Wi-Fi page). Turn: join code -> page code ->
// stop. The WiFi task starts and ends the AP (wifiSetupApStart); it stays while a phone is on it.
bool setupNeeded();                                       // web_handlers_setup.cpp: still N0CALL
static const uint32_t PHONE_SETUP_MS = 10UL * 60UL * 1000UL;
static uint8_t phoneView = 0;                             // 0 = join the Wi-Fi, 1 = open the page, 2 = stop

static void phoneOpen() {
  phoneView = 0;
  if (!wifiSetupApOn()) {
    wifiSetupApStart(PHONE_SETUP_MS);
    addLogMessage("[TFT Task] Set up with phone (menu): setup access point for 10 min");
  }
}

// Wi-Fi QR code text (WIFI:T:WPA;S:...;P:...;;): \ ; , : " are escaped with a backslash
static String qrWifiEscape(const String &v) {
  String o;
  for (unsigned i = 0; i < v.length(); i++) {
    char c = v[i];
    if (c == '\\' || c == ';' || c == ',' || c == ':' || c == '"') o += '\\';
    o += c;
  }
  return o;
}

static void drawPhonePage() {
  extern String wifiApSsid, wifiApPassword;
  g->fillScreen(C_BG);
  drawHeader("PHONE");
  uint32_t left = wifiSetupApLeftMs();
  const char *hint = "Turn=next  Push=menu  Hold=main screen";
  if (!left || !softAPActive) {                           // asked for, not up yet - or its time is over
    centerText(left ? "Starting the access point..." : "Phone setup has ended", 80, 1, left ? C_MUTED : C_DIM);
    centerText("Push=menu  Hold=main screen", g->height() - 24, 1, C_DIM);
    flush();
    return;
  }
  String ip = WiFi.softAPIP().toString();
  int phones = WiFi.softAPgetStationNum();
  String status = (phones ? String(phones) + (phones == 1 ? " phone on it" : " phones on it") : String("No phone yet")) +
                  ", ends in " + String((left + 59999UL) / 60000UL) + " min";
  if (phoneView == 2) {                                   // stop now
    centerText("Stop the setup access point?", 58, 1, C_MUTED);
    centerText("Push = stop now", 80, 2, C_ORANGE);
    centerText(status, 110, 1, phones ? C_GREEN : C_DIM);
    centerText(hint, g->height() - 24, 1, C_DIM);
    flush();
    return;
  }
  String code = phoneView == 0
      ? (wifiApPassword.length() ? "WIFI:T:WPA;S:" + qrWifiEscape(wifiApSsid) + ";P:" + qrWifiEscape(wifiApPassword) + ";;"
                                 : "WIFI:T:nopass;S:" + qrWifiEscape(wifiApSsid) + ";;")
      : "http://" + ip + (setupNeeded() ? "/" : "/system-wifi");   // same page as the captive portal opens
  int side = drawQrCode(code, 8, 26, 130);
  int tx = 8 + side + 12, chars = (g->width() - tx - 4) / 6;
  if (phoneView == 0) {
    printFit("1. Scan to join its Wi-Fi:", tx, 32, 1, C_MUTED, chars);
    printFit(wifiApSsid, tx, 44, 1, C_GREEN, chars);
    printFit(wifiApPassword.length() ? "Password: " + wifiApPassword : String("(open, no password)"), tx, 56, 1, C_DIM, chars);
    printFit("2. The page opens by itself,", tx, 74, 1, C_MUTED, chars);
    printFit("or open in the browser:", tx, 86, 1, C_MUTED, chars);
    printFit(ip, tx, 98, 1, C_GREEN, chars);
  } else {
    printFit("On its Wi-Fi already?", tx, 32, 1, C_MUTED, chars);
    printFit("Scan to open the page:", tx, 44, 1, C_MUTED, chars);
    printFit(ip, tx, 60, 1, C_GREEN, chars);
    printFit("Wi-Fi page: save the", tx, 78, 1, C_DIM, chars);
    printFit("network, then reboot", tx, 90, 1, C_DIM, chars);
  }
  printFit(status, tx, 118, 1, phones ? C_GREEN : C_DIM, chars);
  centerText(hint, g->height() - 24, 1, C_DIM);
  flush();
}

// ---- Firmware update: same online update as the web Firmware page, confirmed with the knob ----------
// Versions are dates ("20261207_ESP32"), and several builds can share one, so "same version" may still
// be a newer build: reinstalling is allowed, the page only says what it found.
static bool fwConfirm = false;                            // "Install ...?" question on screen

static String fwBaseVersion(const String &v) {           // without _BETA / _RTOS, compares as a date
  String b = v;
  b.replace("_BETA", "");
  b.replace("_RTOS", "");
  return b;
}

static bool fwLatestKnown(const RemoteFirmwareInfo &r) {
  return r.checked && !r.running && r.latestVersion != "N/A" && r.latestVersion.length();
}

// Same test as the web Firmware page: the running firmware is "up to date" when its size equals the
// size of this board's update file on GitHub (so a new build with the same date still counts as an
// update). Only when GitHub gave no size does it fall back to comparing the version names.
static size_t fwSketchSize() {
  static size_t size = 0;                                 // ESP.getSketchSize() reads the whole image: once
  if (size == 0) size = ESP.getSketchSize();
  return size;
}

static bool fwSameBuild(const RemoteFirmwareInfo &r) {
  if (r.otaSize > 0) return fwSketchSize() == r.otaSize;
  return fwBaseVersion(firmwareVersion) == fwBaseVersion(r.latestVersion);
}

static void drawFirmwarePage() {
  RemoteFirmwareInfo r = getRemoteFirmwareInfo();
  DeviceFwState st = deviceFwState();
  bool beta = firmwareVersion.indexOf("_BETA") != -1;
  g->fillScreen(C_BG);
  drawHeader("UPDATE");
  auto row = [&](int y, const char *k, const String &v, uint16_t c) {
    g->setTextSize(1); g->setTextColor(C_MUTED); g->setCursor(8, y); g->print(k);
    printFit(v, 90, y, 1, c, 37);
  };
  String latest = (!r.checked || r.running) ? String("checking...") : r.latestVersion == "N/A" ? String("not reachable") : r.latestVersion;
  row(28, "Installed", firmwareVersion, RGB565_WHITE);
  row(40, beta ? "Latest beta" : "Latest", latest, fwLatestKnown(r) ? C_GREEN : C_DIM);
  row(52, "Size", String((unsigned long)fwSketchSize()) + " / " +
                  (r.otaSize > 0 ? String((unsigned long)r.otaSize) : String("?")) + " (here / GitHub)", C_MUTED);
  row(64, "Board", String(BOARD.name), C_MUTED);

  String status, hint;
  uint16_t sc = C_MUTED;
  if (st == DeviceFwState::Failed) {
    status = "Failed: " + deviceFwError(); sc = RGB565_RED;
    hint = "Push=try again  Hold=back";
  } else if (espFirmwareReadyToFlash) {
    status = "New firmware installs on next reboot"; sc = C_ORANGE;
    hint = "Push=reboot now  Hold=back";
  } else if (st == DeviceFwState::Pending || st == DeviceFwState::Running) {
    status = "Starting download..."; sc = C_ORANGE;
    hint = "";
  } else if (!r.checked || r.running) {
    status = "Asking GitHub for the latest version";
    hint = "Hold=back";
  } else if (!fwLatestKnown(r)) {
    status = "No answer from GitHub (no internet?)"; sc = RGB565_RED;
    hint = "Push=check again  Hold=back";
  } else {
    String cur = fwBaseVersion(firmwareVersion), lat = fwBaseVersion(r.latestVersion);
    if (fwSameBuild(r)) { status = "Up to date (reinstall possible)";       sc = C_GREEN; }
    else if (cur <= lat) { status = cur == lat ? "Update available (new build)" : "Update available"; sc = C_ORANGE; }
    else                 { status = "This build is newer (dev build)";      sc = C_DIM; }
    hint = "Push=install  Hold=back";
  }

  if (fwConfirm) {
    g->fillRoundRect(6, 76, g->width() - 12, 50, 4, C_BAR);
    centerText((fwSameBuild(r) ? "Reinstall " : "Install ") + r.latestVersion + "?",
               84, 1, RGB565_WHITE);
    centerText("Downloads, then asks to reboot", 98, 1, C_MUTED);
    centerText("Push=yes  Hold=cancel", 112, 1, C_ORANGE);
  } else {
    printFit(status, 8, 82, 1, sc, 52);
    centerText("Keep the power on during the update", 100, 1, C_DIM);
    if (hint.length()) centerText(hint, g->height() - 24, 1, C_DIM);
  }
  flush();
}

// Rebooting into the downloaded firmware (same as "Flash" on the web Firmware page)
static void fwRebootNow() {
  addLogMessage("[OTA] Rebooting into the new firmware (device menu)");
  espFirmwareReadyToFlash = false;
  firmwareReadyMessageActive = false;
  drawMessageScreen("SYSTEM", "Rebooting...", "Installing the new firmware");
  delay(800);
  ESP.restart();
}

// ---- Multi-mode: choose the active mode, YSF reflectors (src/mmdvm/MODES.md) -------------------
// Mode screen: the modes this firmware runs and "Off"; push switches at once (no reboot).
static int modeSel = 0;
static int modeTop = 0;                                   // first row shown (scrolls, like the menu)
static const int MODE_ROWS = 5;
static const uint8_t MODE_BACK = 0xFE;                    // the last row: back to the menu
static const uint8_t MODE_PAGES = 0xFD;                  // POCSAG on / off: runs next to the voice mode
static uint8_t modeChoices[MMDVM_MODE_COUNT + 3];
static int modeChoiceCount = 0;

// Shown in this fixed order, implemented or not - "coming soon" modes stay visible (greyed, not
// selectable) so people know more is on the way, instead of just disappearing from the list.
static const uint8_t MODE_ORDER[] = {MMDVM_MODE_DMR, MMDVM_MODE_YSF, MMDVM_MODE_DSTAR, MMDVM_MODE_P25, MMDVM_MODE_NXDN, MMDVM_MODE_M17,
                                     MMDVM_MODE_YSF2DMR, MMDVM_MODE_DMR2YSF, MMDVM_MODE_NXDN2DMR,
                                     MMDVM_MODE_DMR2NXDN, MMDVM_MODE_YSF2NXDN, MMDVM_MODE_NXDN2YSF,
                                     MMDVM_MODE_YSF2P25, MMDVM_MODE_P252YSF};

static void modeBuild() {
  modeChoiceCount = 0;
  for (uint8_t m : MODE_ORDER) modeChoices[modeChoiceCount++] = m;
  modeChoices[modeChoiceCount++] = MMDVM_MODE_NONE;
  modeChoices[modeChoiceCount++] = MODE_PAGES;
  modeChoices[modeChoiceCount++] = MODE_BACK;
}

// Connected state of the currently active mode (for the active row's colour); modes without their
// own "connected" concept yet (future P25/NXDN/D-Star) just count as connected once active.
static bool modeActiveConnected() {
  if (mmdvmActiveMode == MMDVM_MODE_DMR) return dmrLoggedIn || dmrServerEspNow;
  if (mmdvmActiveMode == MMDVM_MODE_YSF) return ysfLinked();
  if (mmdvmActiveMode == MMDVM_MODE_YSF2DMR || mmdvmActiveMode == MMDVM_MODE_NXDN2DMR) return dmrLoggedIn;
  if (mmdvmActiveMode == MMDVM_MODE_DMR2YSF) return ysfLinked();
  if (mmdvmActiveMode == MMDVM_MODE_DMR2NXDN || mmdvmActiveMode == MMDVM_MODE_YSF2NXDN) return nxdnLink.linked();
  if (mmdvmActiveMode == MMDVM_MODE_NXDN2YSF || mmdvmActiveMode == MMDVM_MODE_P252YSF) return ysfLinked();
  if (mmdvmActiveMode == MMDVM_MODE_YSF2P25) return p25Link.linked();
  return true;
}

// Wheel style: the tile has the mode's name. Green = the active mode, blue = a mode, purple = a cross mode
static WheelIcon modeIcon(uint8_t m) {
  if (m == MODE_BACK) return {80, WC_BACK, 0, nullptr};
  if (m == MODE_PAGES) return {0, modePocsagEnabled ? WC_TG : WC_PAGER, 0, "POCSAG"};
  uint16_t c = m == mmdvmActiveMode ? WC_TG : m == MMDVM_MODE_NONE ? WC_BACK : WC_MODE;
  switch (m) {
    case MMDVM_MODE_NONE:  return {235, c, 0, nullptr};   // power
    case MMDVM_MODE_DMR:   return {0, c, 0, "DMR"};
    case MMDVM_MODE_YSF:   return {0, c, 0, "YSF"};
    case MMDVM_MODE_DSTAR: return {0, c, 0, "D-STAR"};
    case MMDVM_MODE_P25:   return {0, c, 0, "P25"};
    case MMDVM_MODE_NXDN:  return {0, c, 0, "NXDN"};
    case MMDVM_MODE_M17:   return {0, c, 0, "M17"};
  }
  if (m != mmdvmActiveMode) c = WC_SET;
  switch (m) {
    case MMDVM_MODE_YSF2DMR:  return {0, c, 0, "C4FM>DMR"};
    case MMDVM_MODE_DMR2YSF:  return {0, c, 0, "DMR>YSF"};
    case MMDVM_MODE_NXDN2DMR: return {0, c, 0, "NXDN>DMR"};
    case MMDVM_MODE_DMR2NXDN: return {0, c, 0, "DMR>NXDN"};
    case MMDVM_MODE_YSF2NXDN: return {0, c, 0, "C4FM>NXDN"};
    case MMDVM_MODE_NXDN2YSF: return {0, c, 0, "NXDN>YSF"};
    case MMDVM_MODE_YSF2P25:  return {0, c, 0, "C4FM>P25"};
    case MMDVM_MODE_P252YSF:  return {0, c, 0, "P25>YSF"};
    default:                  return {WHEEL_HT, c, 0, nullptr};   // walkie-talkie
  }
}

static String modeLabel(uint8_t m) {
  if (m == MODE_BACK) return "Back";
  if (m == MODE_PAGES) return String("POCSAG: ") + (modePocsagEnabled ? "on" : "off");
  return m == MMDVM_MODE_NONE ? "Off" : mmdvmModeName(m);
}

static String modeWhat(uint8_t m) {
  if (mmdvmModeSwitching()) return "Switching...";
  if (mmdvmCoreStats.lastSwitchError[0]) return mmdvmCoreStats.lastSwitchError;
  if (m == MODE_BACK) return "Back to the menu";
  if (m == MODE_PAGES) return modePocsagEnabled ? "On, next to the voice mode. Push: off" : "Pages, next to the voice mode. Push: on";
  if (m == mmdvmActiveMode) return m == MMDVM_MODE_NONE ? "On now: no voice mode" : modeActiveConnected() ? "On now, connected" : "On now, not connected yet";
  if (m != MMDVM_MODE_NONE && !mmdvmModeImplemented(m)) return "Not in this version yet";
  switch (m) {
    case MMDVM_MODE_NONE:     return "No voice mode. Push to switch off";
    case MMDVM_MODE_YSF2DMR:  return "Talk with a C4FM radio on DMR";
    case MMDVM_MODE_DMR2YSF:  return "Talk with a DMR radio on YSF";
    case MMDVM_MODE_NXDN2DMR: return "Talk with an NXDN radio on DMR";
    case MMDVM_MODE_DMR2NXDN: return "Talk with a DMR radio on NXDN";
    case MMDVM_MODE_YSF2NXDN: return "Talk with a C4FM radio on NXDN";
    case MMDVM_MODE_NXDN2YSF: return "Talk with an NXDN radio on YSF";
    case MMDVM_MODE_YSF2P25:  return "Talk with a C4FM radio on P25";
    case MMDVM_MODE_P252YSF:  return "Talk with a P25 radio on YSF";
    default:                  return "Push to switch to this mode";
  }
}

static void drawModePage() {
  modeBuild();
  g->fillScreen(C_BG);
  drawHeader("MODE");
  if (tftMenuWheel) {
    WheelIcon icons[MMDVM_MODE_COUNT + 3];
    for (int i = 0; i < modeChoiceCount; i++) icons[i] = modeIcon(modeChoices[i]);
    uint8_t m = modeChoices[modeSel];
    wheelDraw(g, icons, modeChoiceCount, modeSel, wheelShift(), modeLabel(m), modeWhat(m));
    centerText("Turn=choose  Push=select  Hold=back", g->height() - 11, 1, C_DIM);
    flush();
    return;
  }
  if (modeSel < modeTop) modeTop = modeSel;                 // keep the selection in view
  if (modeSel >= modeTop + MODE_ROWS) modeTop = modeSel - MODE_ROWS + 1;
  const int16_t ROW_H = 26, Y0 = 28, BAR_X = g->width() - 6;
  static const uint16_t C_GREEN_DIM = RGB565(55, 110, 80);
  static const uint16_t C_RED_DIM   = RGB565(150, 65, 65);
  for (int r = 0; r < MODE_ROWS && modeTop + r < modeChoiceCount; r++) {
    int i = modeTop + r;
    int16_t y = Y0 + r * ROW_H;
    bool sel = i == modeSel;
    uint8_t m = modeChoices[i];
    bool implemented = m == MMDVM_MODE_NONE || m == MODE_BACK || m == MODE_PAGES || mmdvmModeImplemented(m);
    bool active = m == mmdvmActiveMode;
    if (sel) g->fillRoundRect(4, y - 4, BAR_X - 10, ROW_H - 2, 3, C_BAR);
    String label = modeLabel(m);
    uint16_t c;
    if (!implemented) { label += " (soon)"; c = C_DIM; }
    else if (m == MODE_PAGES) c = modePocsagEnabled ? C_GREEN : C_RED_DIM;
    else if (active)  { c = modeActiveConnected() ? C_GREEN : C_GREEN_DIM; }
    else              { c = m == MODE_BACK ? C_MUTED : C_RED_DIM; }
    printFit(label, 12, y, 2, sel ? RGB565_WHITE : c, 23);
  }
  if (modeChoiceCount > MODE_ROWS) {                        // scrollbar
    int16_t trackY = Y0 - 4, trackH = MODE_ROWS * ROW_H - 2;
    int16_t thumbH = max(8, trackH * MODE_ROWS / modeChoiceCount);
    int16_t thumbY = trackY + (trackH - thumbH) * modeTop / (modeChoiceCount - MODE_ROWS);
    g->fillRoundRect(BAR_X, trackY, 3, trackH, 1, C_BAR);
    g->fillRoundRect(BAR_X, thumbY, 3, thumbH, 1, C_MUTED);
  }
  if (mmdvmModeSwitching()) printFit("switching...", 12, g->height() - 11, 1, C_ORANGE, 50);
  else if (mmdvmCoreStats.lastSwitchError[0]) printFit(mmdvmCoreStats.lastSwitchError, 12, g->height() - 11, 1, C_ORANGE, 50);
  else centerText("Turn=choose  Push=select  Hold=back", g->height() - 11, 1, C_DIM);
  flush();
}

// YSF screen: chooser (favourites, by country, all, favourite on/off, unlink) and the lists
enum YsfView : uint8_t { YV_CHOOSER, YV_GROUPS, YV_LIST, YV_SEARCH };
static uint8_t ysfView = YV_CHOOSER;
static int ysfChooseSel = 0, ysfGroupSel = 0, ysfListSel = 0;
static char ysfListCc[3] = "";
static int8_t ysfListKind = 0;                 // 0 = all, 1 = favourites, 2 = one country, 3 = found with Search
static const int YSF_LIST_CAP = 700;           // entries of one country / the favourites / found
static uint16_t *ysfListIdx = nullptr;         // PSRAM, made the first time a list opens
static int ysfListCount = 0;
static const YsfDirData *ysfListFor = nullptr;
static const int YSF_CHOICES = 6;
static char ysfSearch[sizeof(kbName)] = "";    // the last search text
static unsigned long searchInputMs = 0;        // last input on a search keyboard (YSF and the other pickers)

// Search: every word of the text is somewhere in one of the fields (capitals do not matter)
static bool searchMatches(const char *text, const char *a, const char *b, const char *c = "") {
  char words[sizeof(ysfSearch)], *save = nullptr;
  strlcpy(words, text, sizeof(words));
  for (char *w = strtok_r(words, " ", &save); w; w = strtok_r(nullptr, " ", &save))
    if (!strcasestr(a, w) && !strcasestr(b, w) && !strcasestr(c, w)) return false;
  return true;
}
static bool ysfMatches(const YsfReflector &r, const char *text) {
  char num[12];
  snprintf(num, sizeof(num), "%05lu", (unsigned long)r.id);
  return searchMatches(text, num, r.name, r.desc);
}

static void ysfBuildList() {
  const YsfDirData *d = ysfDirData();
  ysfListFor = d;
  ysfListCount = 0;
  if (!d) return;
  if (ysfListKind == 0) { ysfListCount = d->count; return; }   // all: the directory itself, by name
  if (!ysfListIdx) ysfListIdx = (uint16_t *)ps_malloc(YSF_LIST_CAP * sizeof(uint16_t));
  if (!ysfListIdx) ysfListIdx = (uint16_t *)malloc(YSF_LIST_CAP * sizeof(uint16_t));
  if (!ysfListIdx) return;
  for (int i = 0; i < d->count && ysfListCount < YSF_LIST_CAP; i++)
    if (ysfListKind == 1 ? ysfIsFavorite(d->entries[i].id) : ysfListKind == 3 ? ysfMatches(d->entries[i], ysfSearch)
                                                           : ysfDirInGroup(d->entries[i], ysfListCc))
      ysfListIdx[ysfListCount++] = (uint16_t)i;
}

static const YsfReflector *ysfItem(int i) {
  const YsfDirData *d = ysfListFor;
  if (!d || i < 0 || i >= ysfListCount) return nullptr;
  return &d->entries[ysfListKind == 0 ? i : ysfListIdx[i]];
}

static void ysfOpenList(int kind, const char *cc) {
  ysfListKind = kind;
  strlcpy(ysfListCc, cc ? cc : "", sizeof(ysfListCc));
  ysfBuildList();
  ysfListSel = 0;
  for (int i = 0; i < ysfListCount; i++) if (ysfItem(i)->id == ysfListId()) ysfListSel = i;
  ysfView = YV_LIST;
}

static String ysfDirStateText() {
  return ysfDirState() == YSD_FAILED ? "List download failed, push to retry" : "Loading the list...";
}

static void ysfSearchOpen() {                  // the keyboard, with the last text
  strlcpy(kbName, ysfSearch, sizeof(kbName));
  kbNameLen = strlen(kbName);
  kbSel = 0; kbMode = 0; kbTarget = 3;
  searchInputMs = millis();
  ysfView = YV_SEARCH;
}

static int ysfSearchCount() {                  // how many match what is typed now (-1 = no list yet)
  static const YsfDirData *forDir = nullptr;
  static char forText[sizeof(ysfSearch)];
  static int found = 0;
  const YsfDirData *d = ysfDirData();
  if (!d) return -1;
  if (d == forDir && !strcmp(forText, kbName)) return found;
  forDir = d;
  strlcpy(forText, kbName, sizeof(forText));
  found = 0;
  for (int i = 0; i < d->count; i++) if (ysfMatches(d->entries[i], kbName)) found++;
  return found;
}

static String ysfSearchLine() {                // the line above the keyboard
  String t = kbName;
  t.trim();
  if (!t.length()) return "Part of the name, number or place";
  int n = ysfSearchCount();
  if (n < 0) return "Loading the list...";
  if (n > YSF_LIST_CAP) return String(n) + " found, OK = the first " + String(YSF_LIST_CAP) + " (or type more)";
  return n ? String(n) + " found, OK = show" : String("Nothing found");
}

// The lists and choosers of the pickers (YSF, D-Star, M17, P25 / NXDN, DMR, static talkgroups), in the size
// of the main menu: text size 2, PICK_ROWS rows, a scrollbar. A row holds LIST_CHARS characters; the footer
// shows the whole text of the selected row when it is longer.
static const int PICK_ROWS = 5, CHOOSER_ROWS = 4, CHOOSER_MAX = 6, LIST_CHARS = 24;
static const int16_t LIST_ROW_H = 26, LIST_Y0 = 28;

static int listFirst(int sel, int total, int rows = PICK_ROWS) { return max(0, min(sel - rows / 2, total - rows)); }

static String listText(String t) { t.replace("  ", " "); return t; }

static void listRow(const String &text, int16_t y, bool sel, uint16_t colour) {
  if (sel) g->fillRoundRect(4, y - 4, g->width() - 16, LIST_ROW_H - 2, 3, C_BAR);
  printFit(listText(text), 12, y, 2, sel ? RGB565_WHITE : colour, LIST_CHARS);
}

static void listScrollbar(int first, int total, int rows, int16_t y0) {
  if (total <= rows) return;
  int16_t x = g->width() - 6, trackY = y0 - 4, trackH = rows * LIST_ROW_H - 2;
  int16_t thumbH = max(8, trackH * rows / total);
  int16_t thumbY = trackY + (int32_t)(trackH - thumbH) * first / (total - rows);
  g->fillRoundRect(x, trackY, 3, trackH, 1, C_BAR);
  g->fillRoundRect(x, thumbY, 3, thumbH, 1, C_MUTED);
}

// rows[0..PICK_ROWS): the texts from item `first` on
static void drawListRows(const String *rows, int first, int total, int sel, const bool *green) {
  for (int i = 0; i < PICK_ROWS && first + i < total; i++)
    listRow(rows[i], LIST_Y0 + i * LIST_ROW_H, first + i == sel, green && green[i] ? C_GREEN : C_MUTED);
  listScrollbar(first, total, PICK_ROWS, LIST_Y0);
}

static void listFooter(const String &selected, const String &hint) {
  String full = selected;
  full.trim();
  bool cut = (int)listText(selected).length() > LIST_CHARS;
  centerText(cut ? full.substring(0, 53) : hint, g->height() - 11, 1, cut ? C_MUTED : C_DIM);
}

// A message instead of a list: large, a longer one on two lines (split at the comma)
static void listMessage(const String &text, uint16_t colour = C_MUTED) {
  int comma = text.indexOf(", ");
  if (text.length() <= 26) centerText(text, 70, 2, colour);
  else if (comma > 0 && comma <= 26 && text.length() - comma - 2 <= 26) {
    centerText(text.substring(0, comma), 60, 2, colour);
    centerText(text.substring(comma + 2), 86, 2, colour);
  } else centerText(text, 74, 1, colour);
}

// The first screen of a picker: the link state, then the choices. icons and offWhat are for the wheel style:
// the tiles (see tft_menu_wheel.h), and what to say when the selected choice cannot be used now.
// A row "Back" is added after the n choices: sel == n.
static void drawChooser(const String &state, bool linked, const String *items, const bool *off, int n, int sel, bool lastOrange,
                        const WheelIcon *icons, const char *offWhat) {
  if (tftMenuWheel) {
    WheelIcon w[CHOOSER_MAX + 1];
    for (int i = 0; i < n; i++) { w[i] = icons[i]; if (off[i]) w[i].colour = WC_OFF; }
    w[n] = {80, WC_BACK, 0, nullptr};
    if (sel == n) wheelDraw(g, w, n + 1, sel, wheelShift(), "Back", "Back to the menu");
    else wheelDraw(g, w, n + 1, sel, wheelShift(), items[sel], off[sel] ? String(offWhat) : listText(state),
                   off[sel] ? C_MUTED : linked ? C_GREEN : C_ORANGE);
    centerText("Turn=choose  Push=select  Hold=back", g->height() - 11, 1, C_DIM);
    return;
  }
  String st = listText(state);
  if (st.length() <= 25) printFit(st, 12, LIST_Y0, 2, linked ? C_GREEN : C_ORANGE, 25);
  else printFit(state, 12, LIST_Y0 + 4, 1, linked ? C_GREEN : C_ORANGE, 50);
  const int16_t y0 = LIST_Y0 + LIST_ROW_H;
  int first = listFirst(sel, n + 1, CHOOSER_ROWS);
  for (int r = 0; r < CHOOSER_ROWS && first + r <= n; r++) {
    int i = first + r;
    if (i == n) listRow("Back", y0 + r * LIST_ROW_H, i == sel, C_MUTED);
    else listRow(items[i], y0 + r * LIST_ROW_H, i == sel, off[i] ? C_DIM : lastOrange && i == n - 1 ? C_ORANGE : C_MUTED);
  }
  listScrollbar(first, n + 1, CHOOSER_ROWS, y0);
  centerText("Push=select  Hold=back", g->height() - 11, 1, C_DIM);
}

static WheelIcon wheelFavIcon(bool fav) { return {(uint16_t)(fav ? 221 : 234), WC_FAV, 0, nullptr}; }   // minus / plus

static void drawYsfPage() {
  if (ysfView == YV_SEARCH) { drawWifiKeys(); return; }
  g->fillScreen(C_BG);
  const YsfDirData *d = ysfDirData();
  switch (ysfView) {
    case YV_GROUPS: {
      drawHeader("COUNTRY");
      if (!d) { listMessage(ysfDirStateText()); break; }
      int n = d->groupCount;
      int first = listFirst(ysfGroupSel, n);
      String rows[PICK_ROWS];
      for (int i = 0; i < PICK_ROWS && first + i < n; i++)
        rows[i] = String(d->groups[first + i].cc[0] ? d->groups[first + i].cc : "Other") + "  (" + String(d->groups[first + i].count) + ")";
      drawListRows(rows, first, n, ysfGroupSel, nullptr);
      centerText("Push=select  Hold=back", g->height() - 11, 1, C_DIM);
      break;
    }
    case YV_LIST: {
      drawHeader(ysfListKind == 1 ? String("YSF FAVS") : ysfListKind == 2 ? String("YSF ") + ysfListCc
                 : String(ysfListKind == 3 ? "FOUND" : "YSF ALL"));
      if (!d) { listMessage(ysfDirStateText()); break; }
      if (d != ysfListFor) ysfBuildList();
      if (!ysfListCount) { listMessage(ysfListKind == 1 ? "No favourites yet" : "Nothing here"); break; }
      String rows[PICK_ROWS];
      bool green[PICK_ROWS];
      int first = listFirst(ysfListSel, ysfListCount);
      for (int i = 0; i < PICK_ROWS && first + i < ysfListCount; i++) {
        const YsfReflector *r = ysfItem(first + i);
        char num[8];
        snprintf(num, sizeof(num), "%05lu", (unsigned long)r->id);
        rows[i] = String(ysfIsFavorite(r->id) ? "* " : "  ") + num + "  " + r->name + "  " + r->desc;
        green[i] = r->id == ysfListId() && ysfLinked();
      }
      drawListRows(rows, first, ysfListCount, ysfListSel, green);
      listFooter(rows[ysfListSel - first], String(ysfListSel + 1) + "/" + String(ysfListCount) + "   Push=link  Hold=back");
      break;
    }
    default: {
      drawHeader("YSF");
      String state = ysfSettings.reflName[0] ? String(ysfSettings.reflName) + "  -  " + ysfLinkStateName(ysfLinkState())
                                             : String("No reflector linked");
      if (mmdvmActiveMode != MMDVM_MODE_YSF) state += "  (YSF not active)";
      bool fav = ysfListId() && ysfIsFavorite(ysfListId());
      String items[YSF_CHOICES] = {String("Favourites (") + String(ysfFavoriteCount) + ")", "By country",
                                   "All (by name)", "Search", fav ? "Remove from favourites" : "Add to favourites", "Unlink"};
      bool off[YSF_CHOICES] = {false, false, false, false, !ysfListId(), !ysfSettings.reflName[0]};
      const WheelIcon icons[YSF_CHOICES] = {{258, WC_FAV, 0, nullptr}, {175, WC_TG, 0, nullptr}, {199, WC_TG, 0, nullptr},   // star, globe, list
                                            {207, WC_TG, 0, nullptr},                                              // magnifying glass
                                            wheelFavIcon(fav), {121, WC_RED, 0, nullptr}};
      drawChooser(state, ysfLinked(), items, off, YSF_CHOICES, ysfChooseSel, true, icons, "Link a reflector first");
      break;
    }
  }
  flush();
}

// Small dot row at the very bottom of the screen, showing which of the PAGE_COUNT rotation pages
// (call/last-heard, Recent Calls, Conditions, Today, Status) is currently shown - a carousel-style indicator.
static void drawPageDots(bool low) {
  const int16_t r = 2, gap = 9;
  int count = 0;
  for (int i = 0; i < PAGE_COUNT; i++) count += pageShown(i);
  int16_t x = (g->width() - (count - 1) * gap) / 2;
  int16_t y = low ? g->height() - 4   // big text call screen during a call: no footer text there
                  : g->height() - 20;   // its own clear row, above the footer text (height-11) - at
                                    // height-4 they sat right inside the footer's text row, same
                                    // horizontal centre as the hint text, effectively camouflaged
  for (int i = 0; i < PAGE_COUNT; i++) {
    if (!pageShown(i)) continue;
    if (i == page) g->fillCircle(x, y, r, RGB565_WHITE);
    else g->drawCircle(x, y, r - 1, C_DIM);
    x += gap;
  }
}

// ---- Battery page (menu): status + calibration ("the battery is full now" / back to default) ----
// Same calibration as the button on the web System Info page - see batteryCalibrationStep().
static int batSel = 0;                                    // 0 = "Battery is full", 1 = "Reset to default", 2 = Back
static void drawBatteryPage() {
  g->fillScreen(C_BG);
  drawHeader("BATTERY");
  auto row = [&](int y, const char *k, const String &v, uint16_t c) {
    g->setTextSize(1); g->setTextColor(C_MUTED); g->setCursor(8, y); g->print(k);
    printFit(v, 90, y, 1, c, 37);
  };
  float v = 0, factor = 1, lastRaw = 0; int pct = 0, left = 0; bool usb = false;
  bool have = tftBatteryStatus(v, pct, usb);
  int st = tftBatteryCalState(factor, lastRaw, left);
  if (!BOARD.hasBattery) {
    centerText("This board has no battery", 70, 1, C_MUTED);
    centerText("Hold=back", g->height() - 24, 1, C_DIM);
    flush();
    return;
  }
  uint16_t pc = usb || pct > 30 ? C_GREEN : (pct > 10 ? C_ORANGE : RGB565_RED);
  row(28, "Charge", !have ? String("measuring...") : usb ? String("on USB / charging") : String(pct) + " %", pc);
  row(40, "Voltage", have ? String(v, 2) + " V" : String("-"), RGB565_WHITE);
  row(52, "Calibration", fabsf(factor - 1.0f) < 0.0005f ? String("none (default)")
                                                         : "x" + String(factor, 4) + " (" + tftBatteryCalSource() + ")",
      fabsf(factor - 1.0f) < 0.0005f ? C_DIM : C_GREEN);

  String status; uint16_t sc = C_MUTED;
  switch (st) {
    case TFT_BATCAL_RUNNING: status = String(tftBatteryCalAuto() ? "Learning full charge... " : "Calibrating... ") +
                                      String(left) + " s (keep USB out)"; sc = C_ORANGE; break;
    case TFT_BATCAL_DONE:    status = "Calibrated"; sc = C_GREEN; break;
    case TFT_BATCAL_REFUSED: status = "Refused: read " + String(lastRaw, 2) + " V - not full / too far off"; sc = RGB565_RED; break;
    case TFT_BATCAL_USB:     status = "Unplug USB first, then try again"; sc = RGB565_RED; break;
    default:                 status = "Learns 100 % by itself after a 3 h charge."; break;
  }
  printFit(status, 8, 66, 1, sc, 52);
  if (st == TFT_BATCAL_IDLE) printFit("Or now: charged full, USB out, choose below.", 8, 78, 1, C_MUTED, 52);

  if (st != TFT_BATCAL_RUNNING) {                         // the choices
    static const char *const OPT[] = {"Battery is full", "Reset to default", "Back"};
    for (int i = 0; i < 3; i++) {
      int16_t y = 93 + i * 21;
      bool sel = i == batSel;
      if (sel) g->fillRoundRect(6, y - 4, g->width() - 12, 20, 4, C_BAR);
      g->setTextSize(1);
      g->setTextColor(sel ? RGB565_WHITE : C_MUTED);
      g->setCursor(16, y + 2);
      g->print(OPT[i]);
    }
    centerText("Turn=choose  Push=do it  Hold=back", g->height() - 12, 1, C_DIM);
  }
  flush();
}

// ---- Calibrate: RX offset by BER, like Pi-Star's MMDVMCal, on the knob ---------------------------
// Ported from fernandofatech's CE fork (his Calibrate screen: idea, layout and flow).
// The user keys up on the radio; the hotspot measures the BER of each transmission. Turning moves the
// RX offset 25 Hz (a quick spin: 100 Hz); the modem gets it between transmissions. TX moves by the
// same amount (same crystal on the MMDVM_HS boards; a difference set on purpose stays).
// Push = save, hold = leave with the old values. While open, RF calls are not sent to the network.
extern int32_t mmdvmRxOffset, mmdvmTxOffset;    // Hz, NVS rx_offset / tx_offset (.ino)
static const int32_t CALIB_STEP_FINE = 25, CALIB_STEP_FAST = 100, CALIB_LIMIT = 100000;   // limit = web page range
static int32_t calibClamp(int64_t hz) { return hz > CALIB_LIMIT ? CALIB_LIMIT : hz < -CALIB_LIMIT ? -CALIB_LIMIT : (int32_t)hz; }
static int berLevel(float ber) { return ber < 0 ? -1 : ber < 1.0f ? 0 : ber < 3.0f ? 1 : 2; }   // good / fair / bad

struct CalHist { int32_t off; float ber; };
static CalHist calHist[6];
static int calHistN = 0;
static int32_t calRxStart = 0, calTxStart = 0;
static int32_t calPending = 0, calApplied = 0, calCallOff = 0;
static bool calDirty = false, calWaitApply = false, calOnAir = false;
static unsigned long calChangedMs = 0, calLastInputMs = 0, calTurnMs[3] = {0, 0, 0};
static uint32_t calSeq = 0;

static void calibOpen() {
  calRxStart = calApplied = calPending = calCallOff = mmdvmRxOffset;
  calTxStart = mmdvmTxOffset;
  calHistN = 0; calDirty = calWaitApply = calOnAir = false;
  calSeq = dmrRfBerSeq();
  calLastInputMs = millis();
  memset(calTurnMs, 0, sizeof(calTurnMs));
  dmrCalibActive = true;
  addLogMessage("[TFT Task] Calibrate: RX offset " + String(mmdvmRxOffset) + " Hz, TX " + String(mmdvmTxOffset) + " Hz");
}

static void calibClose(bool save) {
  dmrCalibActive = false;
  if (save) {
    extern void saveSettings();
    saveSettings();
    if (calDirty) modemRetuneRequested = true;
    addLogMessage("[TFT Task] Calibrate: saved RX " + String(mmdvmRxOffset) + " Hz, TX " + String(mmdvmTxOffset) + " Hz");
    tftNotify("CALIBRATE", "Offset saved", (String(mmdvmRxOffset) + " Hz").c_str(), 2000);
  } else {
    bool changed = mmdvmRxOffset != calRxStart || mmdvmTxOffset != calTxStart;
    mmdvmRxOffset = calRxStart;
    mmdvmTxOffset = calTxStart;
    if (changed || calApplied != calRxStart || calWaitApply) modemRetuneRequested = true;   // back to what the modem had
    addLogMessage("[TFT Task] Calibrate: cancelled, offsets unchanged");
  }
  calDirty = false;
}

static void calibTurn(int dir) {
  unsigned long now = millis();
  calTurnMs[0] = calTurnMs[1]; calTurnMs[1] = calTurnMs[2]; calTurnMs[2] = now;
  uint8_t recent = 0;
  for (int i = 0; i < 3; i++) if (calTurnMs[i] && now - calTurnMs[i] < 400) recent++;
  mmdvmRxOffset = calibClamp((int64_t)mmdvmRxOffset + dir * (recent >= 3 ? CALIB_STEP_FAST : CALIB_STEP_FINE));
  mmdvmTxOffset = calibClamp((int64_t)calTxStart + ((int64_t)mmdvmRxOffset - calRxStart));   // TX follows RX
  calDirty = true;
  calChangedMs = now;
}

// Called by the task loop while the screen is open: applies a new offset after the knob rests,
// and adds each finished transmission to the history. True = redraw.
static bool calibPoll() {
  bool redraw = false;
  if (calDirty && millis() - calChangedMs > 400 && calPending != mmdvmRxOffset) {
    calPending = mmdvmRxOffset;
    calWaitApply = true;
    modemRetuneRequested = true;
    redraw = true;
  }
  if (calWaitApply && !modemRetuneRequested) { calWaitApply = false; calApplied = calPending; redraw = true; }
  bool onAir;
  dmrRfBer(onAir);
  if (onAir && !calOnAir) calCallOff = calApplied;    // this transmission is measured with that offset
  calOnAir = onAir;
  uint32_t seq = dmrRfBerSeq();
  if (seq != calSeq) {
    calSeq = seq;
    float ber = dmrRfLastBer();
    if (ber >= 0) {
      if (calHistN == 6) { memmove(calHist, calHist + 1, sizeof(CalHist) * 5); calHistN = 5; }
      calHist[calHistN++] = {calCallOff, ber};
    }
    redraw = true;
  }
  return redraw;
}

static uint16_t berColour(float ber) {
  int l = berLevel(ber);
  return l < 0 ? C_DIM : l == 0 ? C_GREEN : l == 1 ? C_ORANGE : RGB565_RED;
}

static String hzText(int32_t hz) { return (hz > 0 ? "+" : "") + String(hz) + " Hz"; }

static void drawCalibPage() {
  g->fillScreen(C_BG);
  drawHeader("CALIBRATE");
  g->setTextSize(1);
  g->setTextColor(C_DIM);
  g->setCursor(8, 27); g->print("RX offset");
  g->setCursor(186, 27); g->print("BER");
  bool applying = calWaitApply || (calDirty && calPending != mmdvmRxOffset);
  printFit(hzText(mmdvmRxOffset), 8, 39, 3, applying ? C_ORANGE : RGB565_WHITE, 9);
  bool onAir;
  float ber = dmrRfBer(onAir);
  printFit(ber < 0 ? String("--") : String(ber, 1) + "%", 186, 39, 3, berColour(ber), 7);
  printFit(onAir ? "on the air" : ber < 0 ? "no call yet" : "last call", 186, 66, 1, onAir ? C_GREEN : C_MUTED, 22);
  printFit("TX offset: " + hzText(mmdvmTxOffset) + " (follows RX)", 8, 78, 1, C_MUTED, 50);
  printFit(applying ? String("applying after this call...") : String("step 25 Hz, spin fast: 100"), 8, 89, 1, C_DIM, 50);
  for (int i = 0; i < calHistN; i++) {                 // newest first, 3 per row
    const CalHist &h = calHist[calHistN - 1 - i];
    int x = 8 + (i % 3) * 102, y = 103 + (i / 3) * 12;
    printFit(hzText(h.off), x, y, 1, C_MUTED, 9);
    printFit(String(h.ber, 1) + "%", x + 60, y, 1, berColour(h.ber), 6);
  }
  centerText("key up the radio, turn to adjust", g->height() - 24, 1, C_MUTED);
  centerText("Push=save  Hold=cancel", g->height() - 12, 1, C_DIM);
  flush();
}

// ---- TX level: the modem's modulation (deviation), as on the Modem Settings web page -----------------
// Turn = change (steps of 5, always past 128 = normal), push = save and send it to the running modem
// (after the current transmission), so you can listen on the radio and try the next step; hold = back.
// A value that was not pushed is dropped. A mode with its own TX level does not use this one: say so.
static int txlValue = 128;                      // on the screen, not sent yet when it differs from mmdvmTxLevel
static bool txlSent = false;                    // pushed since the screen opened: show what the modem says
static unsigned long txlLastInputMs = 0;

static void txlOpen() {
  txlValue = mmdvmTxLevel;
  txlSent = false;
  txlLastInputMs = millis();
}

static int txlStep(int v, int dir) {            // the next multiple of 5 away from 128
  int d = v - 128, n = d / 5, rest = d % 5;     // rest has the sign of d
  if (dir > 0) n += rest < 0 ? 0 : 1;
  else         n -= rest > 0 ? 0 : 1;
  return constrain(128 + n * 5, 1, 255);
}

static void drawTxLevelPage() {
  g->fillScreen(C_BG);
  drawHeader("TX LEVEL");
  bool changed = txlValue != mmdvmTxLevel, own, live, fromRf;
  centerText(String(txlValue), 32, 5, changed ? C_ORANGE : RGB565_WHITE);
  const int16_t X = 30, W = g->width() - 2 * X, Y = 84;          // scale 0-255, with a mark at 128
  g->fillRoundRect(X, Y, W, 6, 3, C_BAR);
  g->fillRoundRect(X, Y, max(6, W * txlValue / 255), 6, 3, changed ? C_ORANGE : C_GREEN);
  g->fillRect(X + W * 128 / 255 - 1, Y - 4, 2, 14, C_MUTED);
  currentAirState(live, fromRf);
  uint8_t active = mmdvmActiveTxLevel(own);
  if (!modemPresent)             centerText("The modem does not answer", 100, 1, RGB565(255, 90, 80));
  else if (changed)              centerText("In use: " + String(mmdvmTxLevel) + ". Push to use " + String(txlValue), 100, 1, C_ORANGE);
  else if (modemRetunePending()) centerText(live ? "Waiting for the end of the call..." : "Sending...", 100, 1, C_ORANGE);
  else if (!txlSent)             centerText(own ? "Saved, not used in this mode" : "In use now", 100, 1, C_MUTED);
  else if (modemRetuneAck)       centerText("Applied, the modem has confirmed it", 100, 1, C_GREEN);
  else                           centerText("No answer from the modem, push to try again", 100, 1, RGB565(255, 90, 80));
  if (own) {
    centerText(String(mmdvmModeName(mmdvmActiveMode)) + " uses its own TX level: " + String(active), 118, 1, C_ORANGE);
    centerText("Change that one on the web page, under Modes", 130, 1, C_MUTED);
  } else {
    centerText("128 is normal. Higher = stronger modulation", 118, 1, C_MUTED);
    centerText("Listen on your radio after each step", 130, 1, C_MUTED);
  }
  centerText("Turn=change  Push=apply  Hold=back", g->height() - 11, 1, C_DIM);
  flush();
}

// ---- Frequency, colour code, RF power: change them with the knob, without a restart -------------------
// modemSetRadio() sends them after the current transmission and saves them when the modem took them; a
// frequency the modem refuses changes nothing. Only the amateur band in use now, and not the satellite parts (the modem
// firmware refuses those too). The rules of the country are up to the user: the screen says so.
static unsigned long rfLastInputMs = 0;
static bool rfSent = false;                     // pushed since the screen opened: show what the modem says
static unsigned long rfArmedMs = 0;             // Apply pushed once
static bool rfArmed() { return rfArmedMs && millis() - rfArmedMs < 5000; }

static const int FREQ_DIGITS = 8;               // 434.01250: MHz and 5 decimals
static const uint32_t FREQ_STEP[FREQ_DIGITS] = {100000000, 10000000, 1000000, 100000, 10000, 1000, 100, 10};
static uint32_t freqVal[2];                     // simplex: one; duplex: what the radio receives, what it sends
static int freqRows = 1, freqSel = 0;           // freqSel: digit (row by row), then Apply, Back
static bool freqEdit = false;                   // turning changes the digit

static void freqOpen() {
  freqRows = dmrRxFreq == dmrTxFreq ? 1 : 2;
  freqVal[0] = dmrTxFreq; freqVal[1] = dmrRxFreq;
  freqSel = 2; freqEdit = false; rfSent = false; rfArmedMs = 0;
  rfLastInputMs = millis();
}

static bool freqChanged() { return freqVal[0] != dmrTxFreq || freqVal[freqRows - 1] != dmrRxFreq; }

static int freqBand(uint32_t hz) {              // -1 = not an amateur band the modem can do
  static const uint32_t BANDS[][2] = {{144000000, 148000000}, {220000000, 225000000}, {420000000, 450000000}, {902000000, 928000000}};
  for (int i = 0; i < 4; i++) if (hz > BANDS[i][0] && hz < BANDS[i][1]) return i;
  return -1;
}

static const char *freqCheck(uint32_t hz) {     // nullptr = fine
  if ((hz >= 145800000 && hz <= 146000000) || (hz >= 435000000 && hz <= 438000000)) return "For satellites only, choose another one";
  if (freqBand(hz) < 0) return "Outside the amateur bands";
  // a hotspot is built for one band (its filter and antenna): from the knob it stays in the one in use
  if (freqBand(dmrTxFreq) >= 0 && freqBand(hz) != freqBand(dmrTxFreq)) return "Another band: only on the web page";
  return nullptr;
}

static const char *freqProblem() {
  for (int i = 0; i < freqRows; i++) if (const char *p = freqCheck(freqVal[i])) return p;
  return freqRows == 2 && freqVal[0] == freqVal[1] ? "RX and TX can not be the same" : nullptr;
}

// What the modem did with it, at y. False = nothing to tell
static bool drawRadioState(int16_t y) {
  bool live, fromRf;
  currentAirState(live, fromRf);
  const uint16_t red = RGB565(255, 90, 80);
  if (!rfSent) return false;
  switch (modemRadioState()) {
    case MRS_WAITING:   centerText(live ? "Waiting for the end of the call..." : "Sending...", y, 1, C_ORANGE); break;
    case MRS_OK:        centerText("Applied, the modem has confirmed it", y, 1, C_GREEN); break;
    case MRS_REFUSED:   centerText("The modem refused it, nothing is changed", y, 1, red); break;
    case MRS_NO_ANSWER: centerText("Saved, but the modem does not answer", y, 1, red); break;
    default: return false;
  }
  return true;
}

static void drawFreqPage() {
  g->fillScreen(C_BG);
  drawHeader("FREQ");
  const bool one = freqRows == 1;
  const int size = one ? 4 : 3, cw = 6 * size;
  const int16_t x0 = one ? (g->width() - 9 * cw - 30) / 2 : 78;
  for (int r = 0; r < freqRows; r++) {
    const int16_t y = one ? 40 : 30 + r * 34;
    char b[12];
    snprintf(b, sizeof(b), "%03lu.%05lu", (unsigned long)(freqVal[r] / 1000000UL), (unsigned long)(freqVal[r] % 1000000UL / 10));
    bool changed = freqVal[r] != (r == 0 ? dmrTxFreq : dmrRxFreq);
    if (!one) printFit(r == 0 ? "Radio RX" : "Radio TX", 8, y + 8, 1, C_MUTED, 10);
    for (int i = 0; i < 9; i++) {
      int d = r * FREQ_DIGITS + (i < 3 ? i : i - 1);
      bool sel = i != 3 && d == freqSel;
      int16_t x = x0 + i * cw;
      if (sel) g->fillRoundRect(x - 2, y - 5, cw + 1, 8 * size + 8, 3, freqEdit ? C_ORANGE : C_ICON_OFF);
      g->setTextSize(size);
      g->setTextColor(sel && freqEdit ? C_BG : changed ? C_ORANGE : RGB565_WHITE);
      g->setCursor(x, y); g->print(b[i]);
    }
    printFit("MHz", x0 + 9 * cw + 6, y + 8 * size - 9, 1, C_MUTED, 3);
  }
  const char *problem = freqProblem();
  bool ready = freqChanged() && !problem && modemRadioState() != MRS_WAITING;
  const int n = freqRows * FREQ_DIGITS;
  auto button = [&](int16_t x, int16_t w, const char *t, bool sel, uint16_t face, uint16_t ink) {
    g->fillRoundRect(x, 96, w, 20, 4, sel ? face : C_BAR);
    g->setTextSize(1); g->setTextColor(sel ? C_BG : ink);
    g->setCursor(x + (w - (int)strlen(t) * 6) / 2, 102); g->print(t);
  };
  bool armed = freqSel == n && rfArmed();
  button(40, 150, armed ? "Push again to apply" : "Apply", freqSel == n, armed ? C_ORANGE : ready ? C_GREEN : C_MUTED, ready ? RGB565_WHITE : C_DIM);
  button(200, 80, "Back", freqSel == n + 1, RGB565_WHITE, C_MUTED);
  if (drawRadioState(124)) {
    if (modemRadioState() == MRS_OK) centerText("Set your radio to it too", 138, 1, C_MUTED);
  } else if (problem) {
    centerText(problem, 124, 1, RGB565(255, 90, 80));
  } else if (freqChanged()) {
    centerText("Not in use yet. Check the rules of your country", 124, 1, C_ORANGE);
    centerText("and set your radio to it too", 138, 1, C_ORANGE);
  } else {
    centerText("In use now", 124, 1, C_MUTED);
  }
  centerText(freqEdit ? "Turn=change the digit  Push=ready" : freqSel < n ? "Turn=choose  Push=change digit  Hold=back"
                      : "Turn=choose  Push=select  Hold=back", g->height() - 11, 1, C_DIM);
  flush();
}

static bool rvPower = false;                    // the value screen: RF power, else the colour code
static int rvValue = 0;
static int rvInUse() { return rvPower ? dmrRfPower : dmrColorCode; }

static void rvOpen(bool power) {
  rvPower = power; rvValue = rvInUse();
  rfSent = false; rfLastInputMs = millis();
}

static void drawRadioValPage() {
  g->fillScreen(C_BG);
  drawHeader(rvPower ? "RF POWER" : "COLOR");
  bool changed = rvValue != rvInUse();
  centerText(String(rvValue), 32, 5, changed ? C_ORANGE : RGB565_WHITE);
  const int16_t X = 30, W = g->width() - 2 * X, Y = 84;
  g->fillRoundRect(X, Y, W, 6, 3, C_BAR);
  g->fillRoundRect(X, Y, max(6, W * rvValue / (rvPower ? 255 : 15)), 6, 3, changed ? C_ORANGE : C_GREEN);
  if (!drawRadioState(100)) {
    if (changed) centerText("In use: " + String(rvInUse()) + ". Push to use " + String(rvValue), 100, 1, C_ORANGE);
    else         centerText("In use now", 100, 1, C_MUTED);
  }
  if (rvPower) {
    centerText("100 is the default, 255 is the most", 118, 1, C_MUTED);
    centerText("Lower = less range, less power use", 130, 1, C_MUTED);
  } else {
    centerText("Set the same color code in your radio,", 118, 1, C_MUTED);
    centerText("or it will not hear the hotspot", 130, 1, C_MUTED);
  }
  centerText("Turn=change  Push=apply  Hold=back", g->height() - 11, 1, C_DIM);
  flush();
}

// ---- Time zone: the list of the web page (Network > Time) --------------------------------------------
// Turn = choose, push = use it (saved, the clock changes at once), hold or Back = back.
extern String ntpTimezone;                      // POSIX rule, "" = offsets in seconds (web page)
extern bool ntpEnabled;
void applyTimeConfig();                         // system_ntp.cpp
static int tzSel = 0;                           // row in TIME_ZONES, TIME_ZONE_COUNT = Back

static int tzInUse() {                          // several places can have the same rule: the first, as on the web page
  for (int i = 0; i < TIME_ZONE_COUNT; i++) if (ntpTimezone == TIME_ZONES[i].posix) return i;
  return -1;
}
static void tzOpen() { tzSel = max(0, tzInUse()); }

static void tzUse(int i) {
  extern void saveSettings();
  ntpTimezone = TIME_ZONES[i].posix;
  saveSettings();
  if (ntpEnabled) applyTimeConfig();
  addLogMessage(String("[TFT Task] Time zone: ") + TIME_ZONES[i].label + " (menu)");
}

static void drawTimeZonePage() {
  g->fillScreen(C_BG);
  drawHeader("TIME ZONE");
  const int rows = TIME_ZONE_COUNT + 1, used = tzInUse(), top = listTop(tzSel, rows);
  for (int i = top; i < rows && i < top + LIST_ROWS; i++) {
    int16_t y = 28 + (i - top) * 18;
    bool sel = i == tzSel, on = i == used;
    if (sel) g->fillRoundRect(2, y - 5, g->width() - 8, 18, 3, C_BAR);
    if (on) g->fillCircle(8, y + 3, 3, C_GREEN);
    printFit(i == TIME_ZONE_COUNT ? "Back" : TIME_ZONES[i].label, 15, y, 1, on ? C_GREEN : sel ? RGB565_WHITE : C_MUTED, 50);
  }
  int h = 18 * LIST_ROWS - 6, bar = max(8, h * LIST_ROWS / rows);
  g->fillRect(g->width() - 3, 23, 2, h, C_BAR);
  g->fillRect(g->width() - 3, 23 + (h - bar) * top / (rows - LIST_ROWS), 2, bar, C_MUTED);
  time_t now = time(nullptr);
  char b[40] = "The clock is not set yet";
  if (!ntpEnabled) strlcpy(b, "Internet time is off (web page)", sizeof(b));
  else if (now > 1700000000) { struct tm t; localtime_r(&now, &t); strftime(b, sizeof(b), "Time here: %H:%M", &t); }
  centerText(b, g->height() - 24, 1, C_MUTED);
  centerText("Turn=choose  Push=use it  Hold=back", g->height() - 11, 1, C_DIM);
  flush();
}

// ---- Snapshots: load a saved configuration from the knob, or save this one --------------------------------------------
// The snapshots saved on the web page (System Backup > Flash Configurations, /config/<name>.txt on
// LittleFS). Loading one from here applies only its radio / network / mode settings: Wi-Fi, web login,
// MQTT, the board's pins and the screen stay as they are (configKeyIsDevice()). Then a restart.
// Turn = choose, push = a small page for that snapshot: Load, Delete (push twice) or Back; hold = back. "Save this setup" asks
// for a name (the Wi-Fi keyboard) and saves the settings in use, as Save to Flash on the web page does.
static const int SNAP_MAX = 30, SNAP_ROWS = 5;
static String snapNames[SNAP_MAX];
static int snapCount = 0, snapSel = 0, snapTop = 0;
static bool snapPick = false;                   // the Load / Delete / Back page of the chosen snapshot is open
enum { SP_LOAD, SP_DELETE, SP_BACK, SP_COUNT };
static int snapPickSel = SP_LOAD;
static unsigned long snapArmedMs = 0;           // Delete was pushed once
static bool snapNaming = false;                 // the name keyboard is open
static unsigned long snapInputMs = 0;
static String snapReplace;                      // OK was pushed for this name, but it exists: OK again replaces it
static bool snapArmed() { return snapArmedMs && millis() - snapArmedMs < 5000; }

static void snapOpen() {
  snapCount = 0; snapSel = 0; snapTop = 0; snapArmedMs = 0; snapNaming = false; snapPick = false;
  File dir = LittleFS.open("/config");
  if (dir && dir.isDirectory()) {
    for (File f = dir.openNextFile(); f && snapCount < SNAP_MAX; f = dir.openNextFile()) {
      String n = f.name();
      int slash = n.lastIndexOf('/');
      if (slash >= 0) n = n.substring(slash + 1);
      if (f.isDirectory() || n.startsWith(".") || !n.endsWith(".txt")) continue;
      snapNames[snapCount++] = n.substring(0, n.length() - 4);
    }
  }
  for (int i = 1; i < snapCount; i++)                    // alphabetical, as on the web page
    for (int j = i; j > 0 && snapNames[j].compareTo(snapNames[j - 1]) < 0; j--) { String t = snapNames[j]; snapNames[j] = snapNames[j - 1]; snapNames[j - 1] = t; }
}

static void snapLoad(const String &name) {
  File f = LittleFS.open("/config/" + name + ".txt", "r");
  if (!f) { tftNotify("SNAPSHOTS", "Could not read", name.c_str(), 2500); return; }
  String body = f.readString();
  f.close();
  int n = applyConfigString(body, true);
  addLogMessage("[TFT Task] Snapshot '" + name + "' loaded from the menu: " + String(n) +
                " radio / network settings applied (device settings kept) - restarting");
  drawMessageScreen("SNAPSHOT", ("Loaded " + name).c_str(), "Restarting...");
  delay(1200);
  ESP.restart();
}

static void snapDelete(const String &name) {
  int at = snapSel, top = snapTop;
  bool ok = LittleFS.remove("/config/" + name + ".txt");
  addLogMessage("[TFT Task] Snapshot '" + name + (ok ? "' deleted from the menu" : "' could not be deleted"));
  snapOpen();                                   // the list again, on the one that was below it
  snapSel = min(at, snapCount);
  snapTop = max(0, min(top, snapCount + 2 - SNAP_ROWS));
  tftNotify("SNAPSHOTS", ok ? "Deleted" : "Could not delete", name.c_str(), 2000);
}

static bool snapExists(const String &name) { return LittleFS.exists("/config/" + name + ".txt"); }

static void snapNameOpen() {                    // pre-filled with a free name, the cursor on OK
  String n;
  for (int i = 1; i < 100; i++) { n = "Setup " + String(i); if (!snapExists(n)) break; }
  strlcpy(kbName, n.c_str(), sizeof(kbName));
  kbNameLen = strlen(kbName);
  kbMode = 0; kbTarget = 2; kbSel = kbKeyCount() - 1;
  snapNote = ""; snapReplace = "";
  snapNaming = true;
}

static void snapSave() {                        // OK on the keyboard
  String name = kbName;
  name.trim();
  snapNote = "";
  if (!name.length()) { snapNote = "Type a name first"; return; }
  if (!snapshotNameValid(name)) { snapNote = "Only letters, digits, space, - and _"; return; }
  if (modemRadioState() == MRS_WAITING) { snapNote = "The modem is still busy, try again"; return; }
  if (snapExists(name) && snapReplace != name) { snapReplace = name; snapNote = "This name exists. OK again = replace it"; return; }
  if (!snapExists(name) && snapCount >= SNAP_MAX) { snapNote = "The list is full, delete one first"; return; }
  size_t bytes;
  if (!snapshotSaveFlash(name, bytes)) { snapNote = "Not saved: no room on the flash?"; return; }
  addLogMessage("[TFT Task] Snapshot '" + name + "' saved from the menu (" + String((unsigned)bytes) + " bytes)");
  snapOpen();
  for (int i = 0; i < snapCount; i++) if (snapNames[i] == name) snapSel = i;
  snapTop = max(0, min(snapSel, snapCount + 2 - SNAP_ROWS));
  tftNotify("SNAPSHOTS", "Saved", name.c_str(), 2000);
}

static void drawSnapPick() {                    // what to do with the chosen snapshot
  static const char *const LABEL[SP_COUNT] = { "Load", "Delete", "Back" };
  static const char *const HINT[SP_COUNT] = { "Wi-Fi, login, screen stay. Restarts.", "Removes it from the hotspot", "" };
  g->fillScreen(C_BG);
  drawHeader("SNAPSHOT");
  const String &name = snapNames[snapSel];               // a long name in small letters, so it is clear which one
  if ((int)name.length() <= (g->width() - 28) / 12) printFit(name, 14, 32, 2, C_ORANGE, (g->width() - 28) / 12);
  else printFit(name, 14, 36, 1, C_ORANGE, (g->width() - 28) / 6);
  for (int i = 0; i < SP_COUNT; i++) {
    int16_t y = 60 + i * 22;
    bool sel = i == snapPickSel, armed = sel && i == SP_DELETE && snapArmed();
    if (sel) g->fillRoundRect(6, y - 2, g->width() - 12, 20, 4, armed ? RGB565(140, 20, 20) : C_BAR);
    printFit(armed ? "Push again to delete" : LABEL[i], 14, y + 1, 2, sel ? RGB565_WHITE : C_MUTED, (g->width() - 28) / 12);
  }
  centerText(HINT[snapPickSel], g->height() - 24, 1, C_DIM);
  centerText(snapPickSel == SP_DELETE ? "Turn=choose  Push twice=delete  Hold=back" : "Turn=choose  Push=select  Hold=back", g->height() - 12, 1, C_DIM);
  flush();
}

static void drawSnapPage() {
  if (snapNaming) { drawWifiKeys(); return; }
  if (snapPick) { drawSnapPick(); return; }
  g->fillScreen(C_BG);
  drawHeader("SNAPSHOTS");
  const int rows = snapCount + 2;                        // the last ones are Save this setup and Back
  if (!snapCount) centerText("Nothing saved yet", 84, 1, C_MUTED);
  for (int r = 0; r < SNAP_ROWS && snapTop + r < rows; r++) {
    int i = snapTop + r;
    int16_t y = 26 + r * 22;
    bool sel = i == snapSel;
    if (sel) g->fillRoundRect(6, y - 2, g->width() - 18, 20, 4, C_BAR);
    String label = i > snapCount ? String("Back") : i == snapCount ? String("Save this setup") : snapNames[i];
    printFit(label, 14, y + 1, 2, sel ? RGB565_WHITE : i == snapCount ? C_ORANGE : C_MUTED, (g->width() - 34) / 12);
  }
  if (rows > SNAP_ROWS) {                                // scroll bar
    int16_t h = 5 * 22, bh = max(8, h * SNAP_ROWS / rows), by = 24 + (h - bh) * snapTop / (rows - SNAP_ROWS);
    g->fillRect(g->width() - 6, 24, 3, h, C_BAR);
    g->fillRect(g->width() - 6, by, 3, bh, C_MUTED);
  }
  if (snapSel < snapCount) centerText("Push: load or delete it", g->height() - 24, 1, C_DIM);
  centerText("Turn=choose  Push=select  Hold=back", g->height() - 12, 1, C_DIM);
  flush();
}

// ---- Boot logo: choose the colour logo shown at start-up, with a full-screen preview ------------------
// The logos of the pack in /bootlogos_tft on LittleFS (installed from the web page, or from here: when
// there are none, push downloads the pack from GitHub, like System Extras > Bootlogos). Row 0 is
// "Default logo" (no /bootlogo_tft.bin: the built-in text boot screen). Turning shows each logo full
// screen with its name in a strip at the bottom; push arms, a second push within 5 s sets it (copied to
// /bootlogo_tft.bin, as the file browser does), hold = back.
static const char *LOGO_DIR = "/bootlogos_tft";
static const int LOGO_MAX = 40;
static String logoNames[LOGO_MAX];                       // file names without the directory
static int logoCount = 0, logoSel = 0, logoShown = -1, logoInUse = 0;   // logoInUse: row, 0 = default
static uint8_t *logoBuf = nullptr;                       // preview of logoShown (RLE body), PSRAM
static size_t logoBufLen = 0;
static unsigned long logoArmedMs = 0, logoMsgMs = 0;
static String logoMsg;
static bool logoDownloading = false;
static bool logoArmed() { return logoArmedMs && millis() - logoArmedMs < 5000; }

static String logoTitle(const String &file) {            // "bootlogo_tft_dmr_brandmeister.bin" -> "dmr brandmeister"
  String n = file;
  if (n.startsWith("bootlogo_tft_")) n = n.substring(13);
  if (n.endsWith(".bin")) n = n.substring(0, n.length() - 4);
  n.replace('_', ' ');
  return n;
}

static uint32_t logoFileSum(const String &path, size_t &len) {   // size + simple checksum: which one is in use
  len = 0;
  File f = LittleFS.open(path, "r");
  if (!f) return 0;
  len = f.size();
  uint32_t sum = 0;
  uint8_t buf[512];
  size_t n;
  while ((n = f.read(buf, sizeof(buf))) > 0) for (size_t i = 0; i < n; i++) sum = sum * 31 + buf[i];
  f.close();
  return sum;
}

static void logoFreePreview() { free(logoBuf); logoBuf = nullptr; logoBufLen = 0; logoShown = -1; }

static void logoScan() {
  logoCount = 0;
  File dir = LittleFS.open(LOGO_DIR);
  if (dir && dir.isDirectory()) {
    for (File f = dir.openNextFile(); f && logoCount < LOGO_MAX; f = dir.openNextFile()) {
      String n = f.name();
      int slash = n.lastIndexOf('/');
      if (slash >= 0) n = n.substring(slash + 1);
      if (!f.isDirectory() && !n.startsWith(".") && n.endsWith(".bin")) logoNames[logoCount++] = n;
    }
  }
  for (int i = 1; i < logoCount; i++)
    for (int j = i; j > 0 && logoNames[j].compareTo(logoNames[j - 1]) < 0; j--) { String t = logoNames[j]; logoNames[j] = logoNames[j - 1]; logoNames[j - 1] = t; }
  logoInUse = 0;                                          // which row is /bootlogo_tft.bin now
  size_t curLen;
  uint32_t cur = logoFileSum("/bootlogo_tft.bin", curLen);
  if (curLen) {
    logoInUse = -1;                                       // a logo set from elsewhere (file browser)
    for (int i = 0; i < logoCount; i++) {
      File f = LittleFS.open(String(LOGO_DIR) + "/" + logoNames[i], "r");
      size_t len = f ? f.size() : 0;
      if (f) f.close();
      if (len != curLen) continue;
      size_t l2;
      if (logoFileSum(String(LOGO_DIR) + "/" + logoNames[i], l2) == cur) { logoInUse = i + 1; break; }
    }
  }
}

static void logoOpen() {
  logoFreePreview();
  logoArmedMs = 0; logoMsg = ""; logoDownloading = false;
  logoScan();
  logoSel = logoInUse > 0 ? logoInUse : 0;
}

static void logoClose() { logoFreePreview(); }

// Loads the selected logo for the preview (once per selection). False = not a logo for this screen.
static bool logoLoadPreview() {
  if (logoSel == logoShown) return logoBuf != nullptr;
  logoFreePreview();
  logoShown = logoSel;
  if (logoSel == 0) return false;
  File f = LittleFS.open(String(LOGO_DIR) + "/" + logoNames[logoSel - 1], "r");
  if (!f) return false;
  size_t len = f.size();
  uint8_t hdr[8];
  if (len > 8 && len < 120000 && f.read(hdr, 8) == 8 && memcmp(hdr, "TL01", 4) == 0 &&
      (hdr[4] | (hdr[5] << 8)) == g->width() && (hdr[6] | (hdr[7] << 8)) == g->height()) {
    logoBuf = (uint8_t *)ps_malloc(len - 8);
    if (logoBuf && f.read(logoBuf, len - 8) == len - 8) logoBufLen = len - 8;
    else { free(logoBuf); logoBuf = nullptr; }
  }
  f.close();
  return logoBuf != nullptr;
}

static void logoSet() {
  bool ok;
  String what;
  if (logoSel == 0) {
    ok = !LittleFS.exists("/bootlogo_tft.bin") || LittleFS.remove("/bootlogo_tft.bin");
    what = "default";
  } else {
    what = logoTitle(logoNames[logoSel - 1]);
    File src = LittleFS.open(String(LOGO_DIR) + "/" + logoNames[logoSel - 1], "r");
    ok = false;
    if (src) {
      if (LittleFS.exists("/bootlogo_tft.bin")) LittleFS.remove("/bootlogo_tft.bin");
      File dst = LittleFS.open("/bootlogo_tft.bin", "w");
      if (dst) {
        uint8_t chunk[512];
        size_t total = 0, n;
        while ((n = src.read(chunk, sizeof(chunk))) > 0) total += dst.write(chunk, n);
        ok = total == src.size();
        dst.close();
      }
      src.close();
      if (!ok) LittleFS.remove("/bootlogo_tft.bin");
    }
  }
  if (ok) logoInUse = logoSel;
  logoMsg = ok ? "Set: " + what + " (shown at the next start)" : String("Could not write (flash full?)");
  logoMsgMs = millis();
  addLogMessage("[TFT Task] Boot logo " + (ok ? "set to " + what : "not set (write failed): " + what) + " from the menu");
}

static void logoDownload() {
  if (bootlogosInstallRequested || bootlogosInstallActive) return;
  if (WiFi.status() != WL_CONNECTED) { logoMsg = "No network: connect Wi-Fi first"; logoMsgMs = millis(); return; }
  bootlogosInstallTarget = "littlefs";
  bootlogosInstallStatus = "Connecting...";
  bootlogosInstallRequested = true;
  logoDownloading = true;
  addLogMessage("[TFT Task] Boot logo pack download from the menu");
}

// Task loop while the screen is open: follows the download, true = redraw
static bool logoPoll() {
  if (!logoDownloading) return logoMsg.length() && millis() - logoMsgMs > 4000 ? (logoMsg = "", true) : false;
  if (bootlogosInstallRequested || bootlogosInstallActive) return true;   // progress
  logoDownloading = false;                                                // done or failed
  logoScan();
  logoSel = logoCount ? 1 : 0;
  logoFreePreview();
  logoMsg = bootlogosInstallStatus;
  logoMsgMs = millis();
  return true;
}

static void drawLogoPage() {
  bool busy = logoDownloading;
  if (!busy && logoCount && logoLoadPreview()) {          // full-screen preview, strip at the bottom
    drawRleLogo(logoBuf, logoBufLen);
    g->fillRect(0, g->height() - 22, g->width(), 22, C_BG);
    String name = logoTitle(logoNames[logoSel - 1]);
    if (logoSel == logoInUse) name += " (in use)";
    uint16_t c = logoSel == logoInUse ? C_GREEN : RGB565_WHITE;
    if (logoArmed()) { name = "Push again: set " + logoTitle(logoNames[logoSel - 1]); c = C_ORANGE; }
    if (logoMsg.length()) { name = logoMsg; c = C_GREEN; }
    printFit(String(logoSel) + "/" + String(logoCount) + "  " + name, 6, g->height() - 20, 1, c, 52);
    printFit("Turn=next  Push twice=set  Hold=back", 6, g->height() - 9, 1, C_DIM, 52);
    flush();
    return;
  }
  g->fillScreen(C_BG);
  drawHeader("BOOT LOGO");
  if (busy) {
    int pct = bootlogosInstallProgress;
    centerText("Downloading the logo pack...", 50, 1, C_MUTED);
    g->drawRoundRect(30, 70, g->width() - 60, 14, 3, C_MUTED);
    g->fillRoundRect(32, 72, (g->width() - 64) * constrain(pct, 0, 100) / 100, 10, 2, C_GREEN);
    centerText(bootlogosInstallStatus, 96, 1, C_DIM);
  } else if (logoSel == 0) {                               // Default logo row
    centerText("Default logo", 44, 2, logoInUse == 0 ? C_GREEN : RGB565_WHITE);
    centerText(logoInUse == 0 ? "(in use)" : "no colour logo at start-up", 66, 1, logoInUse == 0 ? C_GREEN : C_MUTED);
    if (!logoCount) {
      size_t freeKB = (LittleFS.totalBytes() - LittleFS.usedBytes()) / 1024;
      centerText("No logos on flash yet.", 88, 1, C_MUTED);
      centerText("Turn: download the pack (~1.6 MB, " + String(freeKB) + " KB free)", 100, 1, C_DIM);
    } else {
      centerText("Turn to see the " + String(logoCount) + " logos", 90, 1, C_MUTED);
    }
    if (logoArmed()) centerText("Push again: use the default", 116, 1, C_ORANGE);
    if (logoMsg.length()) centerText(logoMsg, 116, 1, logoMsg.startsWith("Set") ? C_GREEN : RGB565_RED);
    centerText("Push twice=set  Hold=back", g->height() - 12, 1, C_DIM);
  } else if (logoSel > logoCount) {                       // the download row (no logos yet)
    centerText("Download the logo pack", 44, 2, RGB565_WHITE);
    centerText("from GitHub (~1.6 MB on flash)", 66, 1, C_MUTED);
    if (logoMsg.length()) centerText(logoMsg, 90, 1, logoMsg.startsWith("Done") ? C_GREEN : RGB565_RED);
    centerText("Push=download  Hold=back", g->height() - 12, 1, C_DIM);
  } else {
    centerText(logoTitle(logoNames[logoSel - 1]), 60, 2, RGB565_WHITE);
    centerText("not a logo for this screen", 90, 1, RGB565_RED);
    centerText("Turn=next  Hold=back", g->height() - 12, 1, C_DIM);
  }
  flush();
}

// ---- UniversalMesh: the chat / 112 inbox and the mesh state ------------------------------------------
// Top list: Inbox, Send ..., Mesh info, Coordinator (automatic or one of the list), Back. Inbox: newest first (112 red, Ch 1 green); push = read the message,
// turn there = older / newer. Mesh info: coordinator, Wijk, counters and the known Wijks (turn scrolls).
// Hold = one level back. Opening the inbox marks its messages as read (web page too).
enum MeshView : uint8_t { MV_TOP, MV_INBOX, MV_MSG, MV_INFO, MV_PICK, MV_KEYS, MV_CONFIRM, MV_MSGMENU, MV_COORD };
// Open message, push: Back / Delete / Delete all (Delete all asks for a second push)
enum : uint8_t { MM_BACK, MM_DELETE, MM_DELALL, MM_COUNT };
static int meshMenuSel = 0;
static uint32_t meshMenuId = 0;                  // MeshInboxMsg.id of the message the menu is for
// Top list rows
enum : uint8_t { MT_INBOX, MT_SEND1, MT_SENDHOME, MT_SEND112, MT_INFO, MT_COORD, MT_CH1NTF, MT_HOMENTF, MT_BACK, MT_COUNT };
static uint8_t meshView = MV_TOP;
static int meshSel = 0, meshTop = 0, meshMsg = 0, meshInfoTop = 0;
static int meshNewAtOpen = 0;                    // unread when the inbox was opened: those rows get a dot
static unsigned long meshLastInputMs = 0;
static int meshInfoMaxTop = 0;                   // last scroll position of Mesh info (set when drawn)

// Sending: Send Ch 1 / Send Home (only with a Home channel) / Send 112 -> pick a ready-made text or type one (keyboard of the Wi-Fi screen) ->
// confirm (112: push twice) -> the mesh task sends it, the result shows on the confirm screen.
static bool meshIs112 = false;                   // what is being sent
static bool meshHome = false;                    // on the Home channel (always the own Wijk)
static bool meshAll = false;                     // Ch 1: to all Wijks (else own Wijk)
static char meshText[MESH_SEND_MAX + 1];
static int  meshTextLen = 0;
static int  meshPickSel = 0, meshPickTop = 0;
static unsigned long meshArmedMs = 0;            // 112: first push of two
static int  meshReq = 0;                         // request sent (0 = not yet)
static bool meshArmed() { return meshArmedMs && millis() - meshArmedMs < 5000; }

// Ready-made texts, with the callsign so the other side knows who it is (they only see a MAC)
static const char *const MESH_QUICK_1[]   = {"CQ de ", "QRV de ", "Test de ", "73 de "};
static const char *const MESH_QUICK_112[] = {"Need help - ", "Medical emergency - ", "Fire - ", "Power outage - ",
                                             "Test 112, please ignore - "};
static const char *const MESH_QUICK_HOME[] = {"OK - ", "On my way - ", "Call me - ", "Test - "};
static int meshQuickCount() { return meshIs112 ? 5 : 4; }
static String meshQuick(int i) { return String(meshIs112 ? MESH_QUICK_112[i] : meshHome ? MESH_QUICK_HOME[i] : MESH_QUICK_1[i]) + userCallsign; }
static const char *meshSendName() { return meshIs112 ? "112" : meshHome ? "Home" : "Ch 1"; }
// Pick list rows: Ch 1 = [To: ...] [Type...] quick texts [Back]; Home, 112 = [Type...] quick texts [Back]
static int meshPickHead() { return meshIs112 || meshHome ? 1 : 2; }
static int meshPickRows() { return meshPickHead() + meshQuickCount() + 1; }

static void meshSendOpen(bool is112, bool home = false) {
  meshIs112 = is112;
  meshHome = home;
  meshPickSel = meshPickTop = 0;
  meshReq = 0;
  meshArmedMs = 0;
  meshView = MV_PICK;
}

static void meshOpen() { meshView = MV_TOP; meshSel = 0; meshLastInputMs = millis(); }

static String meshWhen(const MeshInboxMsg &m) {  // "15:22" (today), "24/12 15:22", else "3 min ago"
  if (m.epoch) {
    time_t t = m.epoch, now = time(nullptr);
    struct tm a, b;
    localtime_r(&t, &a);
    localtime_r(&now, &b);
    char buf[16];
    if (a.tm_yday == b.tm_yday && a.tm_year == b.tm_year) snprintf(buf, sizeof(buf), "%02d:%02d", a.tm_hour, a.tm_min);
    else snprintf(buf, sizeof(buf), "%02d/%02d %02d:%02d", a.tm_mday, a.tm_mon + 1, a.tm_hour, a.tm_min);
    return buf;
  }
  if (m.restored) return "before reboot";
  uint32_t ago = (millis() - m.ms) / 1000;
  return ago < 60 ? String(ago) + " s ago" : ago < 3600 ? String(ago / 60) + " min ago" : String(ago / 3600) + " h ago";
}

static String meshMac3(const uint8_t *mac) {
  char b[9];
  snprintf(b, sizeof(b), "%02X:%02X:%02X", mac[3], mac[4], mac[5]);
  return b;
}

static String meshFrom(const MeshInboxMsg &m) {
  return meshMac3(m.src) + " @ " + (m.wijkName[0] ? String(m.wijkName) : meshMac3(m.wijk));
}

static void meshScrollbar(int top, int rows, int count, int16_t y0, int16_t rowH) {
  if (count <= rows) return;
  const int16_t BAR_X = g->width() - 6, trackY = y0 - 4, trackH = rows * rowH - 2;
  int16_t thumbH = max(8, trackH * rows / count);
  int16_t thumbY = trackY + (trackH - thumbH) * top / (count - rows);
  g->fillRoundRect(BAR_X, trackY, 3, trackH, 1, C_BAR);
  g->fillRoundRect(BAR_X, thumbY, 3, thumbH, 1, C_MUTED);
}

static double meshDistanceKm(float lat, float lon) {   // from this hotspot (settings), -1 = unknown
  float myLat = hotspotLatitude.toFloat(), myLon = hotspotLongitude.toFloat();
  if ((myLat == 0 && myLon == 0) || (lat == 0 && lon == 0)) return -1;
  const double R = 6371.0, d2r = M_PI / 180.0;
  double dLat = (lat - myLat) * d2r, dLon = (lon - myLon) * d2r;
  double a = sin(dLat / 2) * sin(dLat / 2) + cos(myLat * d2r) * cos(lat * d2r) * sin(dLon / 2) * sin(dLon / 2);
  return 2 * R * atan2(sqrt(a), sqrt(1 - a));
}

// The rows of the top list that are there now (the Home ones only with a Home channel); turning skips the others
static bool meshTopShown(int i) { return (i != MT_SENDHOME && i != MT_HOMENTF) || espnowHomeReady(); }
static int meshTopStep(int sel, int dir) {
  do sel = (sel + dir + MT_COUNT) % MT_COUNT; while (!meshTopShown(sel));
  return sel;
}

// Coordinator page. Rows: Automatic, the coordinators, Back. A push means the rows that were on the screen, also when
// the list has changed since: it is only read again when drawn, and the selection stays on its coordinator.
static MeshCoordInfo meshCoords[MESH_COORD_MAX];
static int meshCoordN = 0, meshCoordSel = 0, meshCoordTop = 0;

static void meshCoordRead() {
  bool onOne = meshCoordSel > 0 && meshCoordSel <= meshCoordN, onBack = meshCoordSel > meshCoordN;
  uint8_t mac[6];
  if (onOne) memcpy(mac, meshCoords[meshCoordSel - 1].mac, 6);
  meshCoordN = espnowMeshCoordinators(meshCoords, MESH_COORD_MAX);
  if (!onOne && !onBack) return;                 // Automatic
  meshCoordSel = meshCoordN + 1;                 // Back, also when the selected one has left the list
  if (onOne) for (int i = 0; i < meshCoordN; i++) if (!memcmp(meshCoords[i].mac, mac, 6)) meshCoordSel = i + 1;
}
static int meshCoordChosen() {                   // row of the choice, 0 = Automatic
  for (int i = 0; i < meshCoordN; i++) if (meshCoords[i].chosen) return i + 1;
  return 0;
}
static String meshCoordName(const MeshCoordInfo &c) {
  if (c.name[0]) return c.name;
  char b[18];
  snprintf(b, sizeof(b), "%02X:%02X:%02X:%02X:%02X:%02X", c.mac[0], c.mac[1], c.mac[2], c.mac[3], c.mac[4], c.mac[5]);
  return b;
}
static String meshCoordState() {                 // "Automatic, now Wijk-3"
  MeshCoordInfo list[MESH_COORD_MAX];
  int n = espnowMeshCoordinators(list, MESH_COORD_MAX);
  String used;
  for (int i = 0; i < n; i++) {
    if (list[i].chosen) return "Only " + meshCoordName(list[i]) + (list[i].used ? "" : ", no answer");
    if (list[i].used) used = meshCoordName(list[i]);
  }
  return used.length() ? "Automatic, now " + used : String("Automatic, searching");
}

static void drawMeshCoord() {
  g->fillScreen(C_BG);
  drawHeader("COORDINATOR");
  if (!espnowMeshReady()) {
    centerText("UniversalMesh is off", 70, 2, C_MUTED);
    centerText("Push / Hold=back", g->height() - 11, 1, C_DIM);
    flush();
    return;
  }
  meshCoordRead();
  const int ROWS = 4, n = meshCoordN + 2;
  const int16_t ROW_H = 26, Y0 = 28;
  if (meshCoordSel < meshCoordTop) meshCoordTop = meshCoordSel;
  if (meshCoordSel >= meshCoordTop + ROWS) meshCoordTop = meshCoordSel - ROWS + 1;
  meshCoordTop = constrain(meshCoordTop, 0, max(0, n - ROWS));
  const int chosen = meshCoordChosen();
  bool answer = false;                           // the choice works: something is in use, and it is the chosen one
  for (int i = 0; i < meshCoordN; i++) if (meshCoords[i].used && (!chosen || chosen == i + 1)) answer = true;
  for (int r = 0; r < ROWS && meshCoordTop + r < n; r++) {
    int i = meshCoordTop + r;
    int16_t y = Y0 + r * ROW_H;
    bool sel = i == meshCoordSel;
    if (sel) g->fillRoundRect(4, y - 4, g->width() - 14, ROW_H - 2, 3, C_BAR);
    uint16_t ink = sel ? RGB565_WHITE : C_MUTED;
    if (i == n - 1) { printFit("Back", 26, y, 2, ink, 22); break; }
    if (i == chosen) g->fillCircle(15, y + 7, 4, answer ? C_GREEN : C_ORANGE);
    if (i == 0) { printFit("Automatic", 26, y, 2, ink, 22); continue; }
    const MeshCoordInfo &c = meshCoords[i - 1];
    printFit(meshCoordName(c), 26, y, 2, c.used ? C_GREEN : ink, 18);
    String at = !c.heard ? String("not heard") : c.ageS > 200 ? "silent " + String(c.ageS / 60) + "m"
                : c.rssi ? String(c.rssi) + " dBm" : String("");
    printFit(at, g->width() - 14 - (int)at.length() * 6, y + 4, 1, c.heard && c.ageS <= 200 ? C_MUTED : C_ORANGE, 11);
  }
  meshScrollbar(meshCoordTop, ROWS, n, Y0, ROW_H);
  String what;                                   // about the selected row
  if (meshCoordSel == 0) what = "The first one that answers, another one when it is silent";
  else if (meshCoordSel <= meshCoordN) {
    const MeshCoordInfo &c = meshCoords[meshCoordSel - 1];
    char mac[18];
    snprintf(mac, sizeof(mac), "%02X:%02X:%02X:%02X:%02X:%02X", c.mac[0], c.mac[1], c.mac[2], c.mac[3], c.mac[4], c.mac[5]);
    what = String(mac) + (c.used ? (c.chosen ? "  in use, only this one" : "  in use") : c.chosen ? "  waiting for it" : "");
  }
  centerText(what, g->height() - 28, 1, C_MUTED);
  centerText(meshCoordSel == n - 1 ? "Push=back" : meshCoordSel == chosen ? "Hold=back" : "Push=use  Hold=back",
             g->height() - 11, 1, C_DIM);
  flush();
}

static void drawMeshTop() {
  if (!meshTopShown(meshSel)) meshSel--;                   // the row above it: the Home channel was removed meanwhile
  g->fillScreen(C_BG);
  drawHeader("MESH");
  int n = espnowInboxCount(), u = espnowInboxUnread();
  String rows[MT_COUNT] = { "Inbox (" + String(n) + (u ? ", " + String(u) + " new" : String("")) + ")",
                            "Send Ch 1", "Send Home", "Send 112", "Mesh info", "Coordinator",
                            String("Ch 1 on screen: ") + (meshCh1Notice ? "on" : "off"),
                            String("Home on screen: ") + (meshHomeNotice ? "on" : "off"), "Back" };
  if (tftMenuWheel) {
    static const char *const WHAT[MT_COUNT] = {"Read the messages you got", "Send a message to your neighbourhood",
                                               "Encrypted, to your own Home channel",
                                               "Emergency: a red alarm on every screen", "Who is in the mesh, and how far away",
                                               "",          // Coordinator: its state, below
                                               "Push to change: show new Ch 1 messages",
                                               "Push to change: show new Home messages", "Back to the menu"};
    const uint16_t HOME = RGB565(35, 100, 200);            // the blue of the envelope
    const WheelIcon icons[MT_COUNT] = {{156, WC_MESH, u, nullptr}, {114, WC_MESH, 0, nullptr},
                                       {184, HOME, 0, nullptr}, {280, WC_RED, 0, nullptr},
                                       {WHEEL_MESH, WC_MESH, 0, nullptr}, {WHEEL_TOWER, WC_MESH, 0, nullptr}, {222, WC_MESH, 0, nullptr},
                                       {222, HOME, 0, nullptr}, {80, WC_BACK, 0, nullptr}};
    WheelIcon shown[MT_COUNT];
    int k = 0, at = 0;
    for (int i = 0; i < MT_COUNT; i++) {
      if (!meshTopShown(i)) continue;
      if (i == meshSel) at = k;
      shown[k++] = icons[i];
    }
    wheelDraw(g, shown, k, at, wheelShift(), rows[meshSel], meshSel == MT_COORD ? meshCoordState() : String(WHAT[meshSel]));
    centerText("Turn=choose  Push=select  Hold=back", g->height() - 11, 1, C_DIM);
    flush();
    return;
  }
  // six rows fit; with the Home ones it scrolls
  const int ROWS = 6;
  static int top = 0;
  int list[MT_COUNT], count = 0, at = 0;
  for (int i = 0; i < MT_COUNT; i++) {
    if (!meshTopShown(i)) continue;
    if (i == meshSel) at = count;
    list[count++] = i;
  }
  if (at < top) top = at;
  if (at >= top + ROWS) top = at - ROWS + 1;
  top = constrain(top, 0, max(0, count - ROWS));
  for (int k = 0; k < ROWS && top + k < count; k++) {
    int r = list[top + k];
    int16_t y = 28 + k * 22;
    bool sel = r == meshSel;
    if (sel) g->fillRoundRect(4, y - 3, g->width() - (count > ROWS ? 14 : 8), 21, 3, r == MT_SEND112 ? RGB565(120, 20, 25) : C_BAR);
    printFit(rows[r], 12, y, 2, sel ? RGB565_WHITE : (r == MT_SEND112 ? RGB565(230, 90, 90) : C_MUTED), 24);
  }
  meshScrollbar(top, ROWS, count, 28, 22);
  centerText("Push=open  Hold=back", g->height() - 11, 1, C_DIM);
  flush();
}

static void drawMeshInbox() {
  g->fillScreen(C_BG);
  int n = espnowInboxCount();
  drawHeader("INBOX " + String(n));
  const int ROWS = 5;
  const int16_t ROW_H = 26, Y0 = 28;
  if (!n) {
    centerText("No messages yet", 60, 2, C_MUTED);
    centerText("Ch 1, Home and 112 messages show here", 90, 1, C_DIM);
  } else {
    if (meshSel > n) meshSel = n;                          // n = the last row, Back
    if (meshSel < meshTop) meshTop = meshSel;
    if (meshSel >= meshTop + ROWS) meshTop = meshSel - ROWS + 1;
    for (int r = 0; r < ROWS && meshTop + r <= n; r++) {
      int i = meshTop + r;
      int16_t y = Y0 + r * ROW_H;
      bool sel = i == meshSel;
      if (sel) g->fillRoundRect(4, y - 4, g->width() - 14, ROW_H - 2, 3, C_BAR);
      if (i == n) { printFit("Back", 12, y, 2, sel ? RGB565_WHITE : C_MUTED, 24); break; }
      MeshInboxMsg m;
      if (!espnowInboxGet(i, m)) break;
      // tag: 112 red, channel green; a dot for messages that were new when the inbox opened
      String tag = meshChannelName(m);
      g->fillRoundRect(8, y - 1, 28, 16, 3, m.is112 ? RGB565(170, 30, 35) : m.out ? RGB565(25, 60, 110) : RGB565(20, 70, 45));
      g->setTextSize(1);
      g->setTextColor(RGB565_WHITE);
      g->setCursor(22 - (int16_t)tag.length() * 3, y + 3);
      g->print(tag);
      if (i < meshNewAtOpen) g->fillCircle(42, y + 7, 3, C_ORANGE);
      printFit(m.out ? String("> ") + m.text : String(m.text), 50, y, 2, sel ? RGB565_WHITE : C_MUTED, 21);
    }
    meshScrollbar(meshTop, ROWS, n + 1, Y0, ROW_H);
  }
  centerText(!n ? "Push / Hold=back" : meshSel == n ? "Push=back" : "Push=read  Hold=back", g->height() - 11, 1, C_DIM);
  flush();
}

static void drawMeshMessage() {
  MeshInboxMsg m;
  int n = espnowInboxCount();
  if (meshMsg >= n) meshMsg = n - 1;
  if (meshMsg < 0 || !espnowInboxGet(meshMsg, m)) { meshView = MV_INBOX; drawMeshInbox(); return; }
  g->fillScreen(m.is112 ? RGB565(90, 0, 0) : C_BG);
  drawHeader(m.is112 || m.slot == MESH_SLOT_HOME ? meshChannelName(m) : "Ch " + meshChannelName(m));
  if (strlen(m.text) <= 110) drawWrapped(m.text, 32, 2, RGB565_WHITE, 25, 5, 18);
  else                       drawWrapped(m.text, 28, 1, RGB565_WHITE, 50, 10, 10);
  String who = m.out ? String("sent by this hotspot to ") + (m.allWijks ? "all Wijks" : "own Wijk") : meshFrom(m);
  centerText(who + "  " + meshWhen(m), g->height() - 26, 1, m.is112 ? C_ORANGE : C_MUTED);
  centerText(String(meshMsg + 1) + "/" + String(n) + "  Turn=older/newer  Push=options", g->height() - 11, 1, C_DIM);
  flush();
}

static void drawMeshMsgMenu() {
  MeshInboxMsg m;
  int n = espnowInboxCount();
  if (meshMsg >= n || !espnowInboxGet(meshMsg, m)) { meshView = MV_INBOX; drawMeshInbox(); return; }
  g->fillScreen(C_BG);
  drawHeader("MSG " + String(meshMsg + 1) + "/" + String(n));
  if (tftMenuWheel) {
    static const WheelIcon ICONS[MM_COUNT] = {{80, WC_BACK, 0, nullptr}, {271, WC_MESH, 0, nullptr}, {271, WC_RED, 0, nullptr}};   // bins
    String name = meshMenuSel == MM_BACK ? String("Back") : meshMenuSel == MM_DELETE ? String("Delete")
                  : meshArmed() ? "Push again: delete all " + String(n) : "Delete all " + String(n);
    wheelDraw(g, ICONS, MM_COUNT, meshMenuSel, wheelShift(), name,
              meshMenuSel == MM_DELALL ? (meshArmed() ? String("Turn to cancel") : String("Every message in the inbox")) : String(m.text));
    centerText("Turn=choose  Push=select  Hold=back", g->height() - 11, 1, C_DIM);
    flush();
    return;
  }
  printFit(m.out ? String("> ") + m.text : String(m.text), 8, 30, 1, C_MUTED, 50);
  const int16_t ROW_H = 26, Y0 = 52;
  for (int i = 0; i < MM_COUNT; i++) {
    int16_t y = Y0 + i * ROW_H;
    bool sel = i == meshMenuSel;
    if (sel) g->fillRoundRect(4, y - 4, g->width() - 8, ROW_H - 2, 3, C_BAR);
    String label = i == MM_BACK ? "Back" : i == MM_DELETE ? "Delete" : "Delete all";
    uint16_t c = sel ? RGB565_WHITE : C_MUTED;
    if (i == MM_DELALL && meshArmed()) { label = "Push again: delete all " + String(n); c = RGB565(230, 60, 60); }
    printFit(label, 12, y, 2, c, 24);
  }
  centerText("Push=choose  Hold=back", g->height() - 11, 1, C_DIM);
  flush();
}

static void drawMeshInfo() {
  g->fillScreen(C_BG);
  drawHeader("MESH INFO");
  MeshInfo mi;
  if (!espnowMeshInfo(mi)) {
    centerText("UniversalMesh is off", 70, 2, C_MUTED);
    flush();
    return;
  }
  // fixed lines, then one line per known Wijk; turn scrolls the whole list
  static MeshWijkInfo wk[12];
  int nw = espnowMeshWijks(wk, 12);
  struct Line { String label, value; uint16_t colour; };
  Line lines[5 + 12];
  int nl = 0;
  char mac[18];
  snprintf(mac, sizeof(mac), "%02X:%02X:%02X:%02X:%02X:%02X", mi.coordMac[0], mi.coordMac[1], mi.coordMac[2],
           mi.coordMac[3], mi.coordMac[4], mi.coordMac[5]);
  lines[nl++] = {"Coordinator", mi.coordFound ? String(mac) : String("searching..."), (uint16_t)(mi.coordFound ? C_GREEN : C_ORANGE)};
  lines[nl++] = {"Wijk", mi.registered ? (mi.wijkName[0] ? String(mi.wijkName) : String("(no name)")) + " as " + mi.nodeName
                                       : String("not registered yet"), (uint16_t)(mi.registered ? C_GREEN : C_ORANGE)};
  lines[nl++] = {"Packets", "TX " + String(mi.tx) + "  RX " + String(mi.rx) + "  relayed " + String(mi.relayed), RGB565_WHITE};
  lines[nl++] = {"112 seen", String(mi.e112) + "   inbox " + String(espnowInboxCount()), RGB565_WHITE};
  lines[nl++] = {"Wijks", nw ? String(mi.wijks) + " known" : String("none heard yet"), RGB565_WHITE};
  for (int i = 0; i < nw; i++) {
    const MeshWijkInfo &w = wk[i];
    String hops = w.hops == 0 ? "local" : w.hops == 1 ? "direct" : String(w.hops) + " hops";
    double km = meshDistanceKm(w.lat, w.lon);
    String dist = km < 0 ? String("") : km < 1 ? "  " + String((int)(km * 1000)) + " m" : "  " + String(km, 1) + " km";
    String age = w.ageS < 60 ? String(w.ageS) + "s" : String(w.ageS / 60) + "m";
    String v = hops + (w.hops ? "  " + String(w.rssi) + " dBm" : String("")) + dist + "  " + String(w.clients) + " cl  " + age;
    lines[nl++] = {String("  ") + (w.name[0] ? String(w.name) : meshMac3(w.mac)), v, C_MUTED};
  }
  const int ROWS = 8;
  meshInfoMaxTop = max(0, nl - ROWS);
  if (meshInfoTop > meshInfoMaxTop) meshInfoTop = meshInfoMaxTop;
  int16_t y = 28;
  for (int r = 0; r < ROWS && meshInfoTop + r < nl; r++) {
    const Line &l = lines[meshInfoTop + r];
    printFit(l.label, 6, y, 1, C_MUTED, 14);
    printFit(l.value, 92, y, 1, l.colour, 36);
    y += 15;
  }
  meshScrollbar(meshInfoTop, ROWS, nl, 32, 15);
  centerText(nl > ROWS ? "Turn=scroll  Hold=back" : "Hold=back", g->height() - 11, 1, C_DIM);
  flush();
}

static void drawMeshPick() {
  g->fillScreen(C_BG);
  drawHeader(String("SEND ") + meshSendName());
  const int ROWS = 5, n = meshPickRows();
  const int16_t ROW_H = 26, Y0 = 28;
  if (meshPickSel < meshPickTop) meshPickTop = meshPickSel;
  if (meshPickSel >= meshPickTop + ROWS) meshPickTop = meshPickSel - ROWS + 1;
  for (int r = 0; r < ROWS && meshPickTop + r < n; r++) {
    int i = meshPickTop + r;
    int16_t y = Y0 + r * ROW_H;
    bool sel = i == meshPickSel;
    if (sel) g->fillRoundRect(4, y - 4, g->width() - 14, ROW_H - 2, 3, C_BAR);
    String label;
    uint16_t c = sel ? RGB565_WHITE : C_MUTED;
    int q = i - meshPickHead();
    if (meshPickHead() == 2 && i == 0) { label = String("To: ") + (meshAll ? "all Wijks" : "own Wijk"); c = sel ? RGB565_WHITE : C_GREEN; }
    else if (i == n - 1) label = "Back";
    else if (q < 0) label = "Type a message...";
    else label = meshQuick(q);
    printFit(label, 12, y, 2, c, 24);
  }
  meshScrollbar(meshPickTop, ROWS, n, Y0, ROW_H);
  centerText(meshIs112 ? "112 goes to every Wijk   Push=choose  Hold=back" : "Push=choose  Hold=back", g->height() - 11, 1,
             meshIs112 ? RGB565(230, 90, 90) : C_DIM);
  flush();
}

// Typing a message (UniversalMesh, Pager): the keyboard of the Wi-Fi password (kbMode / kbSel)
static void drawTextKeys(const char *title, const String &line, const char *text) {
  g->fillScreen(C_BG);
  drawHeader(title);
  printFit(line, 6, 24, 1, C_MUTED, 52);
  g->drawRoundRect(2, 34, g->width() - 4, 20, 3, C_DIM);
  const int fit = (g->width() - 16) / 12;
  String shown = text;
  if ((int)shown.length() > fit) shown = shown.substring(shown.length() - fit);
  printFit(shown, 7, 37, 2, RGB565_WHITE, fit);
  if ((millis() / 500) % 2) g->fillRect(7 + shown.length() * 12, 37, 2, 15, C_GREEN);   // cursor
  static const char *const ACT[] = {"aA", "#+=", "space", "del", "clear", "OK"};
  int n = kbKeyCount();
  for (int k = 0; k < n; k++) {
    int act; int16_t x, y, w;
    char c = kbKey(k, act, x, y, w);
    bool sel = k == kbSel;
    uint16_t face = sel ? C_GREEN : act == KA_OK ? RGB565(25, 80, 50) : C_BAR;
    g->fillRoundRect(x, y, w, KB_KEY_H, 3, face);
    uint16_t ink = sel ? C_BG : RGB565_WHITE;
    if (act < 0) {
      g->setTextSize(2); g->setTextColor(ink);
      g->setCursor(x + (w - 12) / 2, y + 2); g->print(c);
    } else {
      String t = act == KA_CASE ? (kbMode == 1 ? "abc" : "ABC") : act == KA_SYM ? (kbMode == 2 ? "abc" : "#+=") : String(ACT[act]);
      g->setTextSize(1); g->setTextColor(ink);
      g->setCursor(x + (w - (int)t.length() * 6) / 2, y + 6); g->print(t);
    }
  }
  flush();
}

static void drawMeshKeys() {
  drawTextKeys((String(meshSendName()) + " TEXT").c_str(),
               String(meshTextLen) + "/" + String(MESH_SEND_MAX) + "   OK = next, hold = back", meshText);
}

static void drawMeshConfirm() {
  bool e = meshIs112;
  g->fillScreen(e ? RGB565(110, 0, 0) : C_BG);
  drawHeader(String("SEND ") + meshSendName());
  if (meshTextLen <= 110) drawWrapped(meshText, 30, 2, RGB565_WHITE, 25, 4, 18);
  else                    drawWrapped(meshText, 28, 1, RGB565_WHITE, 50, 8, 10);
  String to = e ? "to ALL Wijks - every screen gets a red alarm" : meshHome ? "encrypted, to own Wijk" : meshAll ? "to all Wijks" : "to own Wijk";
  centerText(to, g->height() - 40, 1, e ? C_ORANGE : C_MUTED);
  String hint;
  uint16_t hc = C_DIM;
  if (meshReq) {
    int res = espnowMeshSendResult(meshReq);
    if (res == 0)      { hint = "Sending...";                                   hc = C_ORANGE; }
    else if (res > 0)  { hint = e ? "112 sent   Push=done" : "Sent   Push=done"; hc = C_GREEN; }
    else               { hint = String(espnowMeshSendError()) + "   Push=done";    hc = RGB565_RED; }
    printFit(hint, 6, g->height() - 26, 1, hc, 52);
    hint = "";
  } else if (e) {
    hint = meshArmed() ? "PUSH AGAIN TO SEND 112   Hold=back" : "Push twice to send   Hold=back";
    hc = meshArmed() ? RGB565_WHITE : C_ORANGE;
  } else {
    hint = "Push=send   Hold=back";
  }
  if (hint.length()) centerText(hint, g->height() - 22, 1, hc);
  flush();
}

static void drawMeshPage() {
  switch (meshView) {
    case MV_PICK:    drawMeshPick();    break;
    case MV_KEYS:    drawMeshKeys();    break;
    case MV_CONFIRM: drawMeshConfirm(); break;
    case MV_INBOX: drawMeshInbox();   break;
    case MV_MSG:   drawMeshMessage(); break;
    case MV_MSGMENU: drawMeshMsgMenu(); break;
    case MV_INFO:  drawMeshInfo();    break;
    case MV_COORD: drawMeshCoord();   break;
    default:       drawMeshTop();     break;
  }
}

// ---- Pager (only while POCSAG is on): send a page, the pages from DAPNET, the pages that went out -------
// The modem only transmits POCSAG, so "Received" is what DAPNET (or the mesh) handed to this hotspot.
extern uint32_t dapnetRic, userDmrId;
extern bool pocsagServerEspNow;
enum PagerView : uint8_t { PGV_TOP, PGV_NUM, PGV_NUMKEYS, PGV_TEXT, PGV_TEXTKEYS, PGV_CONFIRM, PGV_RECV, PGV_SENT, PGV_MSG };
enum : uint8_t { PT_SEND, PT_RECV, PT_SENT, PT_BACK, PT_COUNT };
enum PagerState : uint8_t { PGS_ASK, PGS_WAITING, PGS_SENDING, PGS_SENT, PGS_REFUSED };
static uint8_t pagerView = PGV_TOP;
static int pagerSel = 0, pagerTop = 0;           // chosen row and first row shown, of the page on the screen
static bool pagerSentList = false;               // the list and the open page are "Sent" (else "Received")
static uint32_t pagerSeen = 0;                   // Received: dapnetRxTotal() of the last look; Sent: id of the chosen page
static unsigned long pagerInputMs = 0;
static uint32_t pagerRic = 0;                    // where the page goes
static char pagerDigits[8] = "";                 // number being typed
static int  pagerDigitsLen = 0;
static bool pagerBadNumber = false;
static char pagerText[POCSAG_MSG_MAX_LEN + 1] = "";
static int  pagerTextLen = 0;
static char pagerTyped[POCSAG_MSG_MAX_LEN + 1] = "";   // own text, kept until it is sent
static int  pagerTypedLen = 0;
static uint8_t  pagerState = PGS_ASK;
static uint32_t pagerJob = 0;                    // our page, id of queuePocsagMessage()
static const char *pagerWhy = "";                // PGS_REFUSED: the reason

// The last numbers used, newest first (NVS "pager")
static const int PAGER_RECENT = 5;
static uint32_t pagerRecent[PAGER_RECENT];
static void pagerLoadRecent() {
  static bool loaded = false;
  if (loaded) return;
  loaded = true;
  Preferences p;
  if (p.begin("pager", true)) { p.getBytes("recent", pagerRecent, sizeof(pagerRecent)); p.end(); }
  for (uint32_t &r : pagerRecent) if (r > POCSAG_RIC_MAX) r = 0;
}
static uint32_t pagerOwn() {                     // the number on the POCSAG page, else the DMR ID (when a pager can have it)
  uint32_t r = dapnetRic ? dapnetRic : userDmrId;
  return r <= POCSAG_RIC_MAX ? r : 0;
}
static void pagerRemember(uint32_t ric) {
  if (ric == pagerOwn() || ric == pagerRecent[0]) return;
  int i = 0;
  while (i < PAGER_RECENT - 1 && pagerRecent[i] != ric) i++;
  for (; i > 0; i--) pagerRecent[i] = pagerRecent[i - 1];
  pagerRecent[0] = ric;
  Preferences p;
  if (p.begin("pager", false)) { p.putBytes("recent", pagerRecent, sizeof(pagerRecent)); p.end(); }
}
// Numbers to choose from: your own, then the last ones used. After them: Type a number, Back
static int pagerNumbers(uint32_t *out) {
  int n = 0;
  uint32_t own = pagerOwn();
  if (own) out[n++] = own;
  for (uint32_t r : pagerRecent) if (r && r != own) out[n++] = r;
  return n;
}

static const char *const PAGER_QUICK[] = {"Test de ", "QRV de ", "Call me de ", "73 de "};
static const int PAGER_QUICKS = sizeof(PAGER_QUICK) / sizeof(PAGER_QUICK[0]);

static void pagerShow(uint8_t view, int sel = 0) {
  pagerView = view; pagerSel = sel; pagerTop = 0;
  if (view == PGV_NUMKEYS || view == PGV_TEXTKEYS) { kbSel = 0; kbMode = 0; pagerBadNumber = false; }
}
static void pagerOpen() { pagerLoadRecent(); pagerShow(PGV_TOP); pagerInputMs = millis(); }

struct PagerRow { uint32_t ric; String text, time; bool waiting; };
static int pagerRows(bool sent) {
  return sent ? min<int>(pocsagTxTotal(), 15) + pocsagWaitingCount() : min<int>(dapnetRxTotal(), 15);
}
static bool pagerGet(int i, PagerRow &r) {       // i = 0 is the newest; Sent starts with what still waits, the next one first
  r.waiting = false;
  if (!pagerSentList) return dapnetRxGet(i, r.ric, r.text, r.time);
  PocsagQueueItem q;
  int w = pocsagWaitingCount();
  if (i < w && pocsagWaitingGet(i, q)) { r.ric = q.ric; r.text = q.message; r.time = ""; r.waiting = true; return true; }
  String ric;
  if (!pocsagTxGet(i - w, ric, r.text, r.time)) return false;
  r.ric = strtoul(ric.c_str(), nullptr, 10);
  return true;
}
// New pages push the rows down: the chosen one stays chosen (on the first row of the list: the newest)
static uint32_t pagerSentId(int i) {             // Sent: the id of row i
  PocsagQueueItem q;
  int w = pocsagWaitingCount();
  return i < w ? (pocsagWaitingGet(i, q) ? q.id : 0) : pocsagTxId(i - w);
}
static void pagerNote() { pagerSeen = pagerSentList ? pagerSentId(pagerSel) : dapnetRxTotal(); }   // after a turn
static void pagerFollow() {
  int n = pagerRows(pagerSentList);
  if (pagerSel > 0 || pagerView == PGV_MSG) {
    if (!pagerSentList) pagerSel += (int)(dapnetRxTotal() - pagerSeen);
    else if (!pagerSeen) pagerSel = n;             // was on Back
    else for (int i = 0; i < n; i++) if (pagerSentId(i) == pagerSeen) { pagerSel = i; break; }
  }
  pagerSel = max(0, min(pagerSel, pagerView == PGV_MSG ? n - 1 : n));   // a list has Back after the pages
  pagerNote();
}
static void pagerOpenList(bool sent) {
  pagerSentList = sent;
  pagerShow(sent ? PGV_SENT : PGV_RECV);
  pagerNote();
}

static void drawPagerTop() {
  g->fillScreen(C_BG);
  drawHeader("PAGER");
  int waiting = pocsagWaitingCount(), sent = min<int>(pocsagTxTotal(), 15);
  String rows[PT_COUNT] = {"Send page", "Received (" + String(pagerRows(false)) + ")",
                           "Sent (" + String(sent) + (waiting ? ", " + String(waiting) + " waiting" : String("")) + ")", "Back"};
  if (tftMenuWheel) {
    static const char *const WHAT[PT_COUNT] = {"To a pager near this hotspot", "The last pages from DAPNET",
                                               "What went out, and what still waits", "Back to the menu"};
    const WheelIcon icons[PT_COUNT] = {{114, WC_PAGER, 0, nullptr}, {156, WC_PAGER, 0, nullptr}, {199, WC_PAGER, waiting, nullptr}, {80, WC_BACK, 0, nullptr}};
    wheelDraw(g, icons, PT_COUNT, pagerSel, wheelShift(), rows[pagerSel], WHAT[pagerSel]);
  } else {
    for (int r = 0; r < PT_COUNT; r++) {
      int16_t y = 28 + r * 26;
      bool sel = r == pagerSel;
      if (sel) g->fillRoundRect(4, y - 4, g->width() - 8, 24, 3, C_BAR);
      printFit(rows[r], 12, y, 2, sel ? RGB565_WHITE : C_MUTED, 24);
    }
  }
  centerText("Turn=choose  Push=select  Hold=back", g->height() - 11, 1, C_DIM);
  flush();
}

// Rows in big letters (choose a number, choose a text)
static void drawPagerRows(const char *title, const String *rows, int n) {
  const int ROWS = 5;
  const int16_t ROW_H = 26, Y0 = 28;
  g->fillScreen(C_BG);
  drawHeader(title);
  if (pagerSel < pagerTop) pagerTop = pagerSel;
  if (pagerSel >= pagerTop + ROWS) pagerTop = pagerSel - ROWS + 1;
  for (int r = 0; r < ROWS && pagerTop + r < n; r++) {
    int i = pagerTop + r;
    int16_t y = Y0 + r * ROW_H;
    if (i == pagerSel) g->fillRoundRect(4, y - 4, g->width() - 14, ROW_H - 2, 3, C_BAR);
    printFit(rows[i], 12, y, 2, i == pagerSel ? RGB565_WHITE : C_MUTED, 24);
  }
  meshScrollbar(pagerTop, ROWS, n, Y0, ROW_H);
  centerText("Turn=choose  Push=select  Hold=back", g->height() - 11, 1, C_DIM);
  flush();
}

static void drawPagerNumbers() {
  uint32_t nums[PAGER_RECENT + 1];
  int n = pagerNumbers(nums);
  String rows[PAGER_RECENT + 3];
  for (int i = 0; i < n; i++) rows[i] = String(nums[i]) + (nums[i] == pagerOwn() ? " (yours)" : "");
  rows[n] = "Type a number...";
  rows[n + 1] = "Back";
  drawPagerRows("SEND TO", rows, n + 2);
}

static void drawPagerTexts() {
  String rows[PAGER_QUICKS + 2];
  rows[0] = "Type a message...";
  for (int i = 0; i < PAGER_QUICKS; i++) rows[i + 1] = PAGER_QUICK[i] + userCallsign;
  rows[PAGER_QUICKS + 1] = "Back";
  drawPagerRows("TEXT", rows, PAGER_QUICKS + 2);
}

static void drawPagerList() {
  pagerFollow();
  int n = pagerRows(pagerSentList);
  const int ROWS = 5;
  const int16_t ROW_H = 26, Y0 = 28;
  g->fillScreen(C_BG);
  drawHeader(pagerSentList ? "SENT" : "RECEIVED");
  if (!n) {
    centerText("No pages yet", 60, 2, C_MUTED);
    centerText(pagerSentList ? "Send one with Send page" : dapnetEnabled ? "Pages from DAPNET show here"
               : "DAPNET is off: switch it on on the web page", 90, 1, C_DIM);
  } else {
    if (pagerSel < pagerTop) pagerTop = pagerSel;
    if (pagerSel >= pagerTop + ROWS) pagerTop = pagerSel - ROWS + 1;
    if (pagerTop > max(0, n + 1 - ROWS)) pagerTop = max(0, n + 1 - ROWS);
    uint32_t own = pagerOwn();
    for (int r = 0; r < ROWS && pagerTop + r <= n; r++) {
      int i = pagerTop + r;
      int16_t y = Y0 + r * ROW_H;
      bool sel = i == pagerSel;
      if (sel) g->fillRoundRect(4, y - 4, g->width() - 14, ROW_H - 2, 3, C_BAR);
      if (i == n) { printFit("Back", 12, y, 2, sel ? RGB565_WHITE : C_MUTED, 24); break; }
      PagerRow p;
      if (!pagerGet(i, p)) break;
      bool mine = p.ric == own;
      printFit(p.waiting ? String("waiting") : p.time.substring(0, 5), 8, y - 2, 1, p.waiting ? C_ORANGE : C_DIM, 7);
      printFit(String(p.ric), 8, y + 8, 1, mine ? C_GREEN : C_MUTED, 7);
      printFit(p.text, 58, y, 2, sel ? RGB565_WHITE : mine ? C_GREEN : C_MUTED, 20);
    }
    meshScrollbar(pagerTop, ROWS, n + 1, Y0, ROW_H);
  }
  centerText(!n ? "Push / Hold=back" : pagerSel == n ? "Push=back" : "Push=read  Hold=back", g->height() - 11, 1, C_DIM);
  flush();
}

static void drawPagerMessage() {
  pagerFollow();
  PagerRow p;
  if (!pagerGet(pagerSel, p)) { pagerShow(pagerSentList ? PGV_SENT : PGV_RECV); drawPagerList(); return; }
  g->fillScreen(C_BG);
  drawHeader(pagerSentList ? "SENT" : "RECEIVED");
  if (p.text.length() <= 125) drawWrapped(p.text.c_str(), 32, 2, RGB565_WHITE, 25, 5, 18);
  else                        drawWrapped(p.text.c_str(), 28, 1, RGB565_WHITE, 50, 10, 10);
  bool mine = p.ric == pagerOwn();
  centerText("to pager " + String(p.ric) + (mine ? " (yours)  " : "  ") + (p.waiting ? String("waiting") : p.time),
             g->height() - 26, 1, p.waiting ? C_ORANGE : mine ? C_GREEN : C_MUTED);
  centerText(String(pagerSel + 1) + "/" + String(pagerRows(pagerSentList)) + "  Turn=older/newer  Push=back", g->height() - 11, 1, C_DIM);
  flush();
}

// Where our page is: pages go out in the order they were queued, so it is out when the counter passes it
static void pagerFollowJob() {
  if (pagerState != PGS_WAITING && pagerState != PGS_SENDING) return;
  PocsagPageState st = pocsagPageState(pagerJob);
  pagerState = st == POCSAG_PAGE_WAITS ? PGS_WAITING : st == POCSAG_PAGE_SENDING ? PGS_SENDING : PGS_SENT;
}

static void drawPagerConfirm() {
  pagerFollowJob();
  g->fillScreen(C_BG);
  drawHeader("SEND PAGE");
  drawWrapped(pagerText, 30, 2, RGB565_WHITE, 25, 4, 18);
  centerText("to pager " + String(pagerRic) + (pagerRic == pagerOwn() ? " (yours)" : ""), g->height() - 56, 1, C_MUTED);
  String line, hint = "Push=done";
  uint16_t c = C_ORANGE;
  switch (pagerState) {
    case PGS_ASK:     hint = "Push=send   Hold=back"; break;
    case PGS_SENDING: line = "Sending..."; break;
    case PGS_SENT:    line = "Sent"; c = C_GREEN; break;
    case PGS_REFUSED: line = "Not sent"; c = RGB565_RED; hint = String(pagerWhy) + "   Push=done"; break;
    default:
      line = pocsagWaitReason == POCSAG_WAIT_CALL ? "Queued: call on the air" : pocsagWaitReason == POCSAG_WAIT_RF ? "Queued: your radio"
           : "Queued: other pages first";
      hint = "It goes out by itself   Push=done";
  }
  if (line.length()) centerText(line, g->height() - 40, 2, c);
  centerText(hint, g->height() - 11, 1, pagerState == PGS_REFUSED ? C_ORANGE : C_DIM);
  flush();
}

static void drawPagerPage() {
  switch (pagerView) {
    case PGV_NUM:      drawPagerNumbers(); break;
    case PGV_NUMKEYS:
      drawTextKeys("NUMBER", pagerBadNumber ? "A pager number is 1 to " + String(POCSAG_RIC_MAX)
                                            : String("The number set in the pager   OK = next, hold = back"), pagerDigits);
      break;
    case PGV_TEXT:     drawPagerTexts(); break;
    case PGV_TEXTKEYS:
      drawTextKeys("TEXT", String(pagerTypedLen) + "/" + String(POCSAG_MSG_MAX_LEN) + "   OK = next, hold = back", pagerTyped);
      break;
    case PGV_CONFIRM:  drawPagerConfirm(); break;
    case PGV_RECV: case PGV_SENT: drawPagerList(); break;
    case PGV_MSG:      drawPagerMessage(); break;
    default:           drawPagerTop(); break;
  }
}

// ---- Services (Network > Services): DAPNET, Telegram, MQTT, WireGuard, UniversalMesh --------------
// Every service has a page: on / off, what can be chosen with the knob, and its state. Servers, passwords
// and keys are typed on the web page; a service without them cannot be switched on here.
// WireGuard and UniversalMesh start only at boot: push twice, the hotspot restarts.
extern void saveSettings();
extern bool wgEnabled, espnowSenderEnabled, espnowDmrEnabled, espnowPocsagEnabled;
extern volatile bool dapnetLoggedIn;
extern bool wireguardConnected;
extern String dapnetServer, dapnetAuthKey, dapnetNodeCs, mqttBroker, mqttStatusTopic;
extern String wgLocalIp, wgPrivateKey, wgPublicKey, wgEndpoint, wgAllowedIps;
extern uint16_t mqttPort, wgEndpointPort, mqttSendHardwareInfo;

enum : uint8_t { SV_DAPNET, SV_TELEGRAM, SV_MQTT, SV_WG, SV_MESH, SV_BACK, SV_COUNT };
enum : uint8_t { SI_SWITCH, SI_TEST, SI_PAGES, SI_112, SI_MESHDMR, SI_MESHPOCSAG, SI_INFO, SI_BACK, SI_COUNT };
enum : uint8_t { SVV_TOP, SVV_SERVICE, SVV_INFO };
static const char *const SV_NAME[SV_COUNT] = {"DAPNET", "Telegram", "MQTT", "WireGuard", "UniversalMesh", "Back"};
static uint8_t svView = SVV_TOP, svService = SV_DAPNET;
static int svSel = 0, svTop = 0;
static uint8_t svItems[SI_COUNT];                // of the service on the screen
static int svCount = 0;
static unsigned long svInputMs = 0;
static unsigned long svArmedMs = 0;              // the switch was pushed once: the second push restarts
static const char *svNote = "";                  // why a push did nothing, for a few seconds
static unsigned long svNoteMs = 0;

static bool svArmed() { return svArmedMs && millis() - svArmedMs < 5000; }
static void svSay(const char *t) { svNote = t; svNoteMs = millis(); }
static bool svMeshNeeded() { return dmrServerEspNow || pocsagServerEspNow; }   // the mesh starts for that anyway
static bool svRestarts(int s) { return s == SV_WG || s == SV_MESH; }

static bool svOn(int s) {
  switch (s) {
    case SV_DAPNET:   return dapnetEnabled;
    case SV_TELEGRAM: return telegramEnabled;
    case SV_MQTT:     return mqttEnabled;
    case SV_WG:       return wgEnabled;
    case SV_MESH:     return espnowSenderEnabled || svMeshNeeded();
  }
  return false;
}
static bool svSetUp(int s) {                     // is there enough to start it?
  switch (s) {
    case SV_DAPNET:   return pocsagServerEspNow || (dapnetServer.length() && dapnetAuthKey.length());
    case SV_TELEGRAM: return telegramBotToken.length() && telegramChatId.length();
    case SV_MQTT:     return mqttBroker.length();
    case SV_WG:       return wgPrivateKey.length() && wgPublicKey.length() && wgEndpoint.length() && wgLocalIp.length();
  }
  return true;
}
static bool svUp(int s) {                        // it is on: does it work?
  switch (s) {
    case SV_DAPNET:   return modePocsagEnabled && dapnetLoggedIn;
    case SV_TELEGRAM: return svSetUp(s) && !telegramLastFailed;
    case SV_MQTT:     return mqttConnected;
    case SV_WG:       return wireguardConnected;
    case SV_MESH:     return espnowMeshReady();
  }
  return false;
}
static String svLogin() { String c = dapnetNodeCs.length() ? dapnetNodeCs : userCallsign; c.toUpperCase(); return c; }
static String svState(int s) {                   // in one line, "" = nothing more than on or off
  if (!svOn(s)) return svSetUp(s) ? "" : "Not set up yet: do that on the web page";
  bool up = svUp(s);
  switch (s) {
    case SV_DAPNET:
      if (!modePocsagEnabled) return "Waits for POCSAG: switch it on under Mode";
      if (pocsagServerEspNow) return "On, pages come from UniversalMesh";
      return up ? "Logged in as " + svLogin() : String("On, not logged in yet");
    case SV_TELEGRAM: return up ? "" : svSetUp(s) ? "On, the last message did not arrive" : "On, but not set up: use the web page";
    case SV_MQTT:     return up ? "Connected to " + mqttBroker.substring(0, 34) : String("On, no connection yet");
    case SV_WG:       return up ? "On, own address " + wgLocalIp : String("On, not started yet");
    case SV_MESH:     return svMeshNeeded() ? "On, DMR or DAPNET takes its traffic from it" : up ? "" : "On, starting";
  }
  return "";
}
static WheelIcon svIcon(int s) {                 // green = works, orange = on but no connection, grey = off
  static const uint16_t ICON[SV_COUNT] = {WHEEL_PAGER, 250, 270, 252, WHEEL_MESH, 80};   // share, arrows, shield
  return {ICON[s], s == SV_BACK ? WC_BACK : !svOn(s) ? WC_OFF : svUp(s) ? WC_TG : WC_RADIO, 0, nullptr};
}

static void svBuild() {                          // the items of the service on the screen
  uint8_t had = svCount && svSel < svCount ? svItems[svSel] : (uint8_t)SI_SWITCH;
  svCount = 0;
  svItems[svCount++] = SI_SWITCH;
  bool on = svOn(svService);
  if (svService == SV_TELEGRAM && on) svItems[svCount++] = SI_TEST;
  if (svService == SV_TELEGRAM) svItems[svCount++] = SI_PAGES;
  if (svService == SV_TELEGRAM || svService == SV_MQTT) svItems[svCount++] = SI_112;
  if (svService == SV_MESH) { svItems[svCount++] = SI_MESHDMR; svItems[svCount++] = SI_MESHPOCSAG; }
  if (svService != SV_MESH) svItems[svCount++] = SI_INFO;    // the mesh has its own page: UniversalMesh > Mesh info
  svItems[svCount++] = SI_BACK;
  svSel = 0;
  for (int i = 0; i < svCount; i++) if (svItems[i] == had) svSel = i;
}
static String svLabel(int item) {
  auto onOff = [](const char *name, bool on) { return String(name) + (on ? ": on" : ": off"); };
  switch (item) {
    case SI_SWITCH:     return svArmed() ? String("Push again to restart") : onOff(SV_NAME[svService], svOn(svService));
    case SI_TEST:       return "Send a test message";
    case SI_PAGES:      return onOff("Forward pages", telegramRicForwardEnabled);
    case SI_112:        return svService == SV_MQTT ? onOff("Publish 112", mqtt112Forward) : onOff("Forward 112", telegram112Forward);
    case SI_MESHDMR:    return onOff("Share DMR", espnowDmrEnabled);
    case SI_MESHPOCSAG: return onOff("Share pages", espnowPocsagEnabled);
    case SI_INFO:       return "Details";
  }
  return "Back";
}
static String svWhat(int item) {
  if (svNoteMs && millis() - svNoteMs < 4000) return svNote;
  switch (item) {
    case SI_SWITCH:
      if (svArmed()) return String("It will be ") + (svOn(svService) ? "off" : "on") + " after the restart, turn to cancel";
      {
        String st = svState(svService);
        const char *off = svOn(svService) ? "off" : "on";      // what a push makes it
        if (svRestarts(svService) && svSetUp(svService) && !(svService == SV_MESH && svMeshNeeded()))
          return st.length() ? st + ". Push twice: restarts" : String("Push twice to switch it ") + off + ", restarts";
        return st.length() ? st : String("Push to switch it ") + off;
      }
    case SI_TEST:
      switch (telegramTestState) {
        case TG_TEST_RUNS:   return "Sending...";
        case TG_TEST_OK:     return "Sent, look in Telegram";
        case TG_TEST_FAILED: return "Not sent: " + String(telegramTestError);
      }
      return "To see if it works";
    case SI_PAGES:      return telegramRicList.length() ? "Numbers: " + telegramRicList.substring(0, 36) : String("Fill in the pager numbers on the web page");
    case SI_112:        return "Emergency messages from UniversalMesh";
    case SI_MESHDMR:    return "Calls from the network, for hotspots nearby";
    case SI_MESHPOCSAG: return "Pages, for hotspots nearby";
    case SI_INFO:       return "Server, login and state";
  }
  return "Back to the services";
}
static uint16_t svWhatColour(int item) {
  if (svNoteMs && millis() - svNoteMs < 4000) return C_ORANGE;
  if (item == SI_SWITCH && svArmed()) return C_ORANGE;
  if (item == SI_TEST && telegramTestState == TG_TEST_FAILED) return C_ORANGE;
  if (item == SI_TEST && telegramTestState == TG_TEST_OK) return C_GREEN;
  return C_MUTED;
}
static WheelIcon svItemIcon(int item) {
  switch (item) {
    case SI_SWITCH:     return svIcon(svService);
    case SI_TEST:       return {114, WC_NET, 0, nullptr};                                         // speech balloon
    case SI_PAGES:      return {WHEEL_PAGER, telegramRicForwardEnabled ? WC_TG : WC_OFF, 0, nullptr};
    case SI_112:        return {0, (svService == SV_MQTT ? mqtt112Forward : telegram112Forward) ? WC_TG : WC_OFF, 0, "112"};
    case SI_MESHDMR:    return {0, espnowDmrEnabled ? WC_TG : WC_OFF, 0, "DMR"};
    case SI_MESHPOCSAG: return {WHEEL_PAGER, espnowPocsagEnabled ? WC_TG : WC_OFF, 0, nullptr};
    case SI_INFO:       return {188, WC_NET, 0, nullptr};                                         // i
  }
  return {80, WC_BACK, 0, nullptr};
}

static void svOpen() { svView = SVV_TOP; svSel = svTop = 0; svArmedMs = svNoteMs = 0; svInputMs = millis(); }

static void drawServicesList(const String *rows, int n, const String &what, uint16_t colour) {   // simple style
  const int ROWS = 5;
  const int16_t ROW_H = 25, Y0 = 26;
  if (svSel < svTop) svTop = svSel;
  if (svSel >= svTop + ROWS) svTop = svSel - ROWS + 1;
  svTop = max(0, min(svTop, n - ROWS));
  for (int r = 0; r < ROWS && svTop + r < n; r++) {
    int i = svTop + r;
    int16_t y = Y0 + r * ROW_H;
    if (i == svSel) g->fillRoundRect(4, y - 4, g->width() - 14, ROW_H - 2, 3, C_BAR);
    printFit(rows[i], 12, y, 2, i == svSel ? RGB565_WHITE : C_MUTED, 24);
  }
  meshScrollbar(svTop, ROWS, n, Y0, ROW_H);
  centerText(what, g->height() - 11, 1, colour);
}

static void drawServicesInfo() {
  struct Line { const char *name; String value; } l[4];
  int n = 0;
  l[n++] = {"State", svOn(svService) ? (!svUp(svService) ? "No connection" : svService == SV_WG ? "Started" : "Connected") : "Off"};
  switch (svService) {
    case SV_DAPNET: {
      if (dapnetEnabled && !modePocsagEnabled) l[0].value = "Waits for POCSAG";
      l[n++] = {"Server", pocsagServerEspNow ? String("UniversalMesh") : dapnetServer};
      l[n++] = {"Login", svLogin()};
      uint32_t ric; String text, time;
      l[n++] = {"Last page", dapnetRxGet(0, ric, text, time) ? time + " to " + String(ric) : String("none yet")};
      break;
    }
    case SV_TELEGRAM:
      l[0].value = !telegramEnabled ? "Off" : !svSetUp(SV_TELEGRAM) ? "Not set up" : telegramLastFailed ? "Last message failed" : "On";
      l[n++] = {"Chat ID", telegramChatId.length() ? telegramChatId : String("not set")};
      l[n++] = {"Pager numbers to forward", telegramRicList.length() ? telegramRicList : String("none")};
      break;
    case SV_MQTT:
      l[n++] = {"Broker", mqttBroker + ":" + String(mqttPort)};
      l[n++] = {"Status topic", mqttStatusTopic};
      l[n++] = {"Hardware info", "every " + String(mqttSendHardwareInfo) + " seconds"};
      break;
    case SV_WG:
      l[n++] = {"Own address", wgLocalIp};
      l[n++] = {"Server", wgEndpoint.length() ? wgEndpoint + ":" + String(wgEndpointPort) : String("not set")};
      l[n++] = {"Through the tunnel", wgAllowedIps};
      break;
  }
  for (int i = 0; i < n; i++) {
    printFit(l[i].name, 8, 26 + i * 32, 1, C_MUTED, 50);
    printFit(l[i].value, 8, 36 + i * 32, 2, i ? RGB565_WHITE : !svOn(svService) ? C_MUTED : svUp(svService) ? C_GREEN : C_ORANGE, 25);
  }
  centerText("Push / Hold=back", g->height() - 11, 1, C_DIM);
}

static void drawServicesPage() {
  g->fillScreen(C_BG);
  static const char *const TITLE[] = {"DAPNET", "TELEGRAM", "MQTT", "WIREGUARD", "MESH"};
  drawHeader(svView == SVV_TOP ? "SERVICES" : TITLE[svService]);
  if (svView == SVV_INFO) { drawServicesInfo(); flush(); return; }
  const bool top = svView == SVV_TOP;
  if (!top) svBuild();
  const int n = top ? (int)SV_COUNT : svCount;
  auto label = [&](int i) { return !top ? svLabel(svItems[i]) : i == SV_BACK ? String("Back") : String(SV_NAME[i]) + (svOn(i) ? ": on" : ": off"); };
  String what = !top ? svWhat(svItems[svSel]) : svSel == SV_BACK ? String("Back to Network") : svState(svSel).length() ? svState(svSel) : String("Push to open");
  uint16_t colour = top ? C_MUTED : svWhatColour(svItems[svSel]);
  if (tftMenuWheel) {
    WheelIcon icons[SI_COUNT];
    for (int i = 0; i < n; i++) icons[i] = top ? svIcon(i) : svItemIcon(svItems[i]);
    wheelDraw(g, icons, n, svSel, wheelShift(), label(svSel), what, colour);
    centerText("Turn=choose  Push=select  Hold=back", g->height() - 11, 1, C_DIM);
  } else {
    String rows[SI_COUNT];
    for (int i = 0; i < n; i++) rows[i] = label(i);
    drawServicesList(rows, n, what, colour);
  }
  flush();
}

static void drawPage() {
  // display off: no need to draw, unless the web interface asks for a frame (live view keeps working)
  if (BRIGHTNESS_STEPS[brightnessStep] == 0 && !snapshotRequested) return;
  switch (mode) {
    case ScreenMode::Menu:        drawMenuPage();   return;
    case ScreenMode::System:     drawSystemPage(); return;
    case ScreenMode::RadioSetup: drawRadioPage();  return;
    case ScreenMode::Wifi:        drawWifiPage();   return;
    case ScreenMode::Qr:          drawQrPage();     return;
    case ScreenMode::Phone:       drawPhonePage();  return;
    case ScreenMode::Firmware:    drawFirmwarePage(); return;
    case ScreenMode::About:       drawAboutPage();  return;
    case ScreenMode::Mode:        drawModePage();   return;
    case ScreenMode::Ysf:         drawYsfPage();    return;
    case ScreenMode::Pick:        drawPickPage();   return;
    case ScreenMode::Battery:     drawBatteryPage(); return;
    case ScreenMode::Calib:       drawCalibPage();  return;
    case ScreenMode::TxLevel:     drawTxLevelPage(); return;
    case ScreenMode::Freq:        drawFreqPage();    return;
    case ScreenMode::TimeZone:    drawTimeZonePage(); return;
    case ScreenMode::RadioVal:    drawRadioValPage(); return;
    case ScreenMode::Snap:        drawSnapPage();   return;
    case ScreenMode::Logo:        drawLogoPage();   return;
    case ScreenMode::Static:      drawStaticPage(); return;
    case ScreenMode::Mesh:        drawMeshPage();   return;
    case ScreenMode::Pager:       drawPagerPage();  return;
    case ScreenMode::Services:    drawServicesPage(); return;
    case ScreenMode::Watch:       drawWatchPage();  return;
    case ScreenMode::Quiet:       drawQuietPage();  return;
    default: break;   // Normal: the page rotation below
  }
  if (!pageShown(page)) page = PG_TODAY;                  // just switched off on the web page
  switch (page) {
    case PG_CALL: {                                             // main: live call, or last heard
      // drawCallScreen()/drawLastHeardPage() already draw the dots themselves (see drawCallView()),
      // since this same page is also reached directly from drawVoiceActivityScreen()
      DmrCallInfo call = getDmrCallInfo();
      if (call.active) drawCallScreen(call, pulsePhase);
      else drawLastHeardPage();
      return;
    }
    case PG_RECENT: drawRecentCallsPage(); break;
    case PG_BANDS:  drawBandsPage(); break;
    case PG_TODAY:  drawTodayPage(); break;
    default:        drawStatusPage(); break;
  }
  drawPageDots();
  flush();   // each page above already flushed; harmless to flush again with the dots included
}

// ---- Battery calibration: learned by itself after a long charge, or "the battery is full now" ----
// The ESP32-S3 ADC and the 1:2 divider's resistors read a few % off per unit, mostly low: a full
// battery under the hotspot's ~150 mA load (~4.12-4.15 V) can read ~4.02 V = 85 %. Without opening
// the case there is no multimeter, so the known voltage of a full cell is the reference: once the
// cell is full and USB is unplugged, wait for the voltage to settle, average a minute of raw readings
// and store factor = BAT_FULL_V / average. One gain factor, applied to every reading, so it corrects
// the whole range (the 10 % warning too), not just the top.
//  - By itself (from fernandofatech's CE fork, commit 2801ac4 "each unit learns its own 100 %"):
//    unplugged after BAT_LEARN_USB_MS or more on USB = the charger has finished, so learn from that.
//    Averaged with the factor already in use, so one charge that wasn't quite full only moves it
//    half-way, and it follows the cell as it ages. (Watching the charge level off on USB isn't
//    possible here: on USB the battery pin reads the charger, ~4.4 V, not the cell.)
//  - By hand: "Battery is full" on the TFT menu's Battery page or the web System Info page: taken
//    as it is, not averaged - the user says it is full now.
//  - Measured (web only, for DIY boards where the cell can be reached): the voltage a multimeter
//    reads on the cell right now, on battery = factor meter / reading, at any charge level. The most
//    exact one, so the automatic learning leaves it alone (until "Battery is full" or a reset).
// From a full charge only a factor of 0.97..1.06 is accepted (else: not full, or USB was still in);
// a multimeter value 0.90..1.10. Kept in its own NVS namespace "hwcal" (bat_cal =
// factor, bat_src = 0 none / 1 by hand / 2 learned / 3 measured), so a factory reset (which clears
// "mmdvm") keeps it - it belongs to the hardware.
static const float BAT_FULL_V = 4.15f;                    // = the 100 % point of batteryPercent()
static const float BAT_CAL_MIN = 0.97f, BAT_CAL_MAX = 1.06f;     // from a full charge
static const float BAT_METER_MIN = 0.90f, BAT_METER_MAX = 1.10f; // from a multimeter (and any stored factor)
static const unsigned long BAT_CAL_SETTLE_MS = 120000, BAT_CAL_SAMPLE_MS = 60000;   // 2 min settle, as the CE fork
static const int BAT_CAL_SAMPLES = BAT_CAL_SAMPLE_MS / 2000;   // one per 2 s report; not counted while transmitting
static const unsigned long BAT_LEARN_USB_MS = 3UL * 3600000UL;                       // 3 h on USB = charged
static volatile uint8_t batCalRequest = 0;                // set by the web task: 1 = start, 2 = reset, 3 = meter
static volatile float   batCalMeterV = 0;                 // request 3: the multimeter reading (V)
static volatile uint8_t batCalState = 0;                  // TFT_BATCAL_* (tft_display.h)
static volatile uint8_t batCalSource = 0;                 // 0 none, 1 by hand, 2 learned, 3 measured
static volatile float   batCalLastAvg = 0;                // raw average of the last attempt
static bool batCalAuto = false;                           // the running measurement is the automatic one
static unsigned long batCalSince = 0;
static float batCalSum = 0;
static int   batCalN = 0;

static void batCalSave(float f, uint8_t source) {
  Preferences p;
  if (p.begin("hwcal", false)) { p.putFloat("bat_cal", f); p.putUChar("bat_src", source); p.end(); }
  batteryCalFactor = f;
  batCalSource = source;
  batteryAvg = 0;                                         // restart the smoothing at the new scale
}

static void batCalBegin(bool automatic) {
  batCalState = TFT_BATCAL_RUNNING;
  batCalAuto = automatic;
  batCalSince = millis(); batCalSum = 0; batCalN = 0;
}

static void batteryCalibrationStep() {
  static bool loaded = false;
  static bool lastUsb = false;
  static unsigned long usbSince = 0;
  if (!loaded) {
    loaded = true;
    Preferences p;
    if (p.begin("hwcal", true)) {
      float f = p.getFloat("bat_cal", 1.0f);
      uint8_t src = p.getUChar("bat_src", 0);
      p.end();
      if (f >= BAT_METER_MIN && f <= BAT_METER_MAX) { batteryCalFactor = f; batCalSource = src; }
    }
    lastUsb = onUsb;
    if (onUsb) usbSince = millis();                       // booted on USB: counts from boot
  }

  // USB plugged in / out: after a long charge, start learning the full point by itself
  if (onUsb != lastUsb) {
    lastUsb = onUsb;
    if (onUsb) {
      usbSince = millis();
    } else {
      bool longCharge = usbSince && millis() - usbSince >= BAT_LEARN_USB_MS;
      usbSince = 0;
      if (longCharge && batCalState != TFT_BATCAL_RUNNING && batCalSource != 3) {   // measured: keep it
        batCalBegin(true);
        addLogMessage("[Battery] Unplugged after a full charge: learning this unit's 100 % (3 min)");
      }
    }
  }

  uint8_t req = batCalRequest;
  if (req) {
    batCalRequest = 0;
    if (req == 2) {
      batCalSave(1.0f, 0);
      batCalState = TFT_BATCAL_IDLE;
      addLogMessage("[Battery] Calibration reset to default (1.000)");
    } else if (onUsb) {
      batCalState = TFT_BATCAL_USB;
    } else if (req == 3) {                                // multimeter: compare with a reading right now
      float meter = batCalMeterV, sum = 0;
      for (int i = 0; i < 8; i++) sum += batteryVoltsRaw();   // 8 x 16 ADC samples
      float raw = sum / 8;
      batCalLastAvg = raw;
      float f = raw > 0 ? meter / raw : 0;
      if (f >= BAT_METER_MIN && f <= BAT_METER_MAX) {
        batCalSave(f, 3);
        batCalState = TFT_BATCAL_DONE;
        addLogMessage("[Battery] Calibrated from a multimeter: " + String(meter, 3) + " V, read " +
                      String(raw, 3) + " V, factor " + String(f, 4));
      } else {
        batCalState = TFT_BATCAL_REFUSED;
        addLogMessage("[Battery] Multimeter calibration refused: " + String(meter, 3) + " V vs " +
                      String(raw, 3) + " V read, factor " + String(f, 4) + " outside " +
                      String(BAT_METER_MIN, 2) + ".." + String(BAT_METER_MAX, 2));
      }
    } else {
      batCalBegin(false);                                 // by hand: replaces an automatic one in progress
      addLogMessage("[Battery] Calibration started (battery full, on battery power)");
    }
  }
  if (batCalState != TFT_BATCAL_RUNNING) return;
  if (onUsb) {                                            // plugged in again: the reading is no good
    batCalState = batCalAuto ? TFT_BATCAL_IDLE : TFT_BATCAL_USB;
    addLogMessage("[Battery] Calibration stopped: USB power detected");
    return;
  }
  unsigned long t = millis() - batCalSince;
  if (t < BAT_CAL_SETTLE_MS) return;
  if (batCalN < BAT_CAL_SAMPLES) {                       // a minute of readings, calls on the air skipped
    if (!batteryTxBusy()) { batCalSum += batteryVoltsRaw(); batCalN++; }
    return;
  }
  float avg = batCalN ? batCalSum / batCalN : 0;
  batCalLastAvg = avg;
  float f = avg > 0 ? BAT_FULL_V / avg : 0;
  if (f >= BAT_CAL_MIN && f <= BAT_CAL_MAX) {
    float use = f;
    if (batCalAuto && batCalSource != 0) use = (batteryCalFactor + f) / 2;   // learned: move half-way
    batCalSave(use, batCalAuto ? 2 : 1);
    batCalState = TFT_BATCAL_DONE;
    addLogMessage(String("[Battery] ") + (batCalAuto ? "Full charge learned" : "Calibrated") + ": read " +
                  String(avg, 3) + " V as full (" + String(BAT_FULL_V, 2) + " V), factor " + String(use, 4));
  } else {
    batCalState = batCalAuto ? TFT_BATCAL_IDLE : TFT_BATCAL_REFUSED;   // automatic: just skip it quietly
    addLogMessage("[Battery] " + String(batCalAuto ? "Full charge not learned" : "Calibration refused") + ": read " +
                  String(avg, 3) + " V, factor " + String(f, 4) + " outside " + String(BAT_CAL_MIN, 2) + ".." +
                  String(BAT_CAL_MAX, 2) + " - battery not full?");
  }
}

void tftBatteryCalStart() { batCalRequest = 1; }
void tftBatteryCalReset() { batCalRequest = 2; }
void tftBatteryCalMeter(float volts) { batCalMeterV = volts; batCalRequest = 3; }
int  tftBatteryCalState(float &factor, float &lastRaw, int &secondsLeft) {
  factor = batteryCalFactor;
  lastRaw = batCalLastAvg;
  secondsLeft = 0;
  if (batCalState == TFT_BATCAL_RUNNING) {               // settle left + samples still to take (2 s each)
    long settle = (long)BAT_CAL_SETTLE_MS - (long)(millis() - batCalSince);
    secondsLeft = (settle > 0 ? (int)(settle / 1000) : 0) + (BAT_CAL_SAMPLES - batCalN) * 2 + 2;
  }
  return batCalRequest == 1 ? TFT_BATCAL_RUNNING : batCalState;
}
bool tftBatteryCalAuto() { return batCalState == TFT_BATCAL_RUNNING && batCalAuto; }
const char *tftBatteryCalSource() {
  return batCalSource == 1 ? "by hand" : batCalSource == 2 ? "learned" : batCalSource == 3 ? "measured" : "none";
}

// ---- Battery reporting (web + MQTT) ------------------------------------------------------------
extern String mqttSensorTaskTopic;

// Empty cell: after BAT_LOW_READINGS readings in a row (2 s apart, held during TX) under
// BAT_CUTOFF_V on battery, shut down cleanly instead of running the cell flat into a brownout reboot
// loop. Consecutive only, as Meshtastic's Power.cpp: one good reading, USB or no cell resets the count.
// Screen off, modem held in reset (so it doesn't keep draining the cell), then deep sleep; either
// button wakes it (the ESP32 starts from the beginning).
static const float BAT_CUTOFF_V = 3.30f;                // the curve's 0 % point
static const unsigned BAT_LOW_READINGS = 10;
static void sleepUntilButton();
static void batteryShutdown(float v) {
  setBacklight(BRIGHTNESS_STEPS[lastOnStep]);
  drawMessageScreen("BATTERY", "Empty, shutting down", "Connect USB, press a button");
  addLogMessage("[Battery] EMPTY (" + String(v, 2) + " V) - shutting down, a button wakes it");
  publishMqtt(mqttSensorTaskTopic.c_str(), ("{\"event\":\"battery_shutdown\",\"volts\":" + String(v, 2) + "}").c_str());
  vTaskDelay(pdMS_TO_TICKS(5000));                      // the message stays readable, MQTT goes out
  sleepUntilButton();
}

// Menu > System > Switch off: the same sleep
static void switchOff() {
  setBacklight(BRIGHTNESS_STEPS[lastOnStep]);
  drawMessageScreen("SYSTEM", "Switching off", "Push the knob to start again");
  addLogMessage("[System] Switched off from the device menu, a button wakes it");
  publishMqtt(mqttSensorTaskTopic.c_str(), "{\"event\":\"switched_off\"}");
  vTaskDelay(pdMS_TO_TICKS(2500));
  sleepUntilButton();
}

// Screen off, modem held in reset, deep sleep. The pins stay locked after waking: tftReleaseSleepPins()
static void sleepUntilButton() {
  setBacklight(0);
  for (int i = 0; i < 100; i++) {                       // a button still held down would wake it at once
    bool down = false;
    for (int pin : {BOARD.buttonPin, BOARD.button2Pin}) if (pin >= 0 && digitalRead(pin) == LOW) down = true;
    if (!down) break;
    vTaskDelay(pdMS_TO_TICKS(100));
  }
  if (BOARD.mmdvmResetPin >= 0) {
    pinMode(BOARD.mmdvmResetPin, OUTPUT); digitalWrite(BOARD.mmdvmResetPin, LOW);
    gpio_hold_en((gpio_num_t)BOARD.mmdvmResetPin);
  }
  if (BOARD.tftPowerPin >= 0) {
    pinMode(BOARD.tftPowerPin, OUTPUT); digitalWrite(BOARD.tftPowerPin, LOW);
    gpio_hold_en((gpio_num_t)BOARD.tftPowerPin);
  }
  gpio_deep_sleep_hold_en();
  uint64_t mask = 0;
  for (int pin : {BOARD.buttonPin, BOARD.button2Pin}) {
    if (pin < 0 || !rtc_gpio_is_valid_gpio((gpio_num_t)pin)) continue;
    rtc_gpio_pullup_en((gpio_num_t)pin);                 // an unwired button pin must not float low
    rtc_gpio_pulldown_dis((gpio_num_t)pin);
    mask |= 1ULL << pin;
  }
  if (mask) {
    esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH, ESP_PD_OPTION_ON);   // keeps the pull-ups on
    esp_sleep_enable_ext1_wakeup(mask, ESP_EXT1_WAKEUP_ANY_LOW);
  }
  esp_deep_sleep_start();
}

void tftReleaseSleepPins() {
  gpio_deep_sleep_hold_dis();
  for (int pin : {BOARD.mmdvmResetPin, BOARD.tftPowerPin, BOARD.buttonPin, BOARD.button2Pin}) {
    if (pin < 0) continue;
    gpio_hold_dis((gpio_num_t)pin);
    if (rtc_gpio_is_valid_gpio((gpio_num_t)pin)) rtc_gpio_deinit((gpio_num_t)pin);   // a normal pin again
  }
}

static void batteryReport() {
  static unsigned long lastSample = 0, lastMqtt = 0;
  static bool lowWarned = false;
  if (!BOARD.hasBattery || millis() - lastSample < 2000) return;
  lastSample = millis();
  float v = batterySmoothed();
  batteryCalibrationStep();
  int pct = batteryPercent(v);
  static unsigned lowCount = 0;
  if (!batteryPresent || onUsb || v >= BAT_CUTOFF_V) lowCount = 0;
  else if (++lowCount >= BAT_LOW_READINGS) batteryShutdown(v);
  if (!onUsb && pct <= 10 && !lowWarned) {             // once, until it is charged again
    lowWarned = true;
    addLogMessage("[Battery] LOW: " + String(pct) + " % (" + String(v, 2) + " V) - connect USB");
    publishMqtt(mqttSensorTaskTopic.c_str(), ("{\"event\":\"battery_low\",\"volts\":" + String(v, 2) +
                                              ",\"percent\":" + String(pct) + "}").c_str());
  } else if (onUsb || pct >= 15) {
    lowWarned = false;
  }
  if (lastMqtt == 0 || millis() - lastMqtt >= 60000) {  // every minute
    lastMqtt = millis();
    publishMqtt(mqttSensorTaskTopic.c_str(), ("{\"event\":\"battery\",\"volts\":" + String(v, 2) +
                                              ",\"percent\":" + String(pct) + ",\"usb\":" +
                                              (onUsb ? "true" : "false") + "}").c_str());
  }
}

bool tftBatteryStatus(float &volts, int &percent, bool &usb) {
  if (!BOARD.hasBattery || batteryAvg <= 0) return false;
  volts = batteryAvg;
  percent = batteryPercent(batteryAvg);
  usb = onUsb;
  return true;
}

// ---- Screen timeout: backlight off after N minutes without activity (0 = never) --------------
// Activity = button, web brightness change, call / page / system message on screen. The first button
// press only wakes the screen. The backlight step itself (brightness) is not changed.
static unsigned long lastUserActivity = 0;
static bool screenAsleep = false;
static bool screenOffByMenu = false;     // "Screen off" in the menu: the next input only switches it on again

static bool wakeScreen() {               // returns true when it was asleep
  lastUserActivity = millis();
  if (!screenAsleep) return false;
  screenAsleep = false;
  applyBacklight();
  return true;
}

// Quiet hours: off a minute after the last input, whatever the timeout is; on again when they are over
static void screenTimeoutCheck() {
  static bool wasQuiet = false;
  bool quiet = quietHoursNow();
  if (wasQuiet && !quiet) wakeScreen();
  wasQuiet = quiet;
  if (screenAsleep || BRIGHTNESS_STEPS[brightnessStep] == 0 || (!quiet && tftScreenTimeoutMin == 0)) return;
  if (millis() - lastUserActivity < (quiet ? QUIET_SCREEN_MS : (unsigned long)tftScreenTimeoutMin * 60000UL)) return;
  screenAsleep = true;
  setBacklight(0);
}

// ---- Input events: buttons, rotary encoder and the web buttons all end up here --------------
// One channel, so screens / menus only need to know "left / right / push", not where it came from.
enum InputEvent : uint8_t { EV_LEFT = 1, EV_RIGHT, EV_PUSH, EV_PUSH_LONG };

// Knob on the phone setup screen: 0 = stay, 1 = back to the menu, 2 = to the main screen
static int phoneInput(uint8_t ev) {
  if (ev == EV_PUSH_LONG) return 2;
  if (ev == EV_RIGHT) { phoneView = (phoneView + 1) % 3; return 0; }
  if (ev == EV_LEFT)  { phoneView = (phoneView + 2) % 3; return 0; }
  if (ev == EV_PUSH) {
    if (phoneView == 2 && wifiSetupApOn()) {
      wifiSetupApStop();
      addLogMessage("[TFT Task] Set up with phone: stopped (menu)");
    }
    return 1;
  }
  return 0;
}

// Knob on the keyboard of drawTextKeys(): 0 = goes on, 1 = OK (there is a text), -1 = hold, back
static int textKeys(uint8_t ev, char *buf, int &len, int maxLen, bool digits = false) {
  if (ev == EV_PUSH_LONG) return -1;
  int n = kbKeyCount();
  if (ev == EV_RIGHT) kbSel = (kbSel + 1) % n;
  else if (ev == EV_LEFT) kbSel = (kbSel + n - 1) % n;
  else if (ev == EV_PUSH) {
    int act; int16_t x, y, w;
    char c = kbKey(kbSel, act, x, y, w);
    if (act < 0 || act == KA_SPACE) {
      if (len < maxLen && (!digits || isdigit((uint8_t)c))) { buf[len++] = act < 0 ? c : ' '; buf[len] = 0; }
    } else if (act == KA_DEL) {
      if (len) buf[--len] = 0;
    } else if (act == KA_CASE || act == KA_SYM) {
      int before = n - KA_COUNT;                         // keep the cursor on the same action key
      kbMode = act == KA_CASE ? (kbMode == 1 ? 0 : 1) : (kbMode == 2 ? 0 : 2);
      kbSel = kbKeyCount() - KA_COUNT + (kbSel - before);
    } else if (act == KA_SHOW) {                         // "clear" here
      len = 0; buf[0] = 0;
    } else if (act == KA_OK && len) {
      return 1;
    }
  }
  return 0;
}

// UniversalMesh screen input (screens above, after drawMeshPage)
// true = leave the screen (back to the menu)
static bool meshInput(uint8_t ev) {
  meshLastInputMs = millis();
  int n = espnowInboxCount();
  switch (meshView) {
    case MV_TOP:
      if (ev == EV_RIGHT) { meshSel = meshTopStep(meshSel, 1); wheelTurn(1); }
      else if (ev == EV_LEFT) { meshSel = meshTopStep(meshSel, -1); wheelTurn(-1); }
      else if (ev == EV_PUSH_LONG) return true;
      else if (ev == EV_PUSH) {
        if (meshSel == MT_INBOX) {
          meshNewAtOpen = espnowInboxUnread();
          espnowInboxMarkRead();
          meshView = MV_INBOX; meshSel = 0; meshTop = 0;
        } else if (meshSel == MT_SEND1 || meshSel == MT_SENDHOME || meshSel == MT_SEND112) {
          meshSendOpen(meshSel == MT_SEND112, meshSel == MT_SENDHOME);
        } else if (meshSel == MT_INFO) { meshView = MV_INFO; meshInfoTop = 0; }
        else if (meshSel == MT_COORD) {
          meshCoordSel = meshCoordTop = 0;
          meshCoordRead();
          meshCoordSel = meshCoordChosen();
          meshView = MV_COORD;
        }
        else if (meshSel == MT_CH1NTF) {                   // Ch 1 messages on the screen: on / off
          meshCh1Notice = !meshCh1Notice;
          extern void saveSettings();
          saveSettings();
          addLogMessage(String("[TFT Task] Ch 1 messages on the screen: ") + (meshCh1Notice ? "on" : "off"));
        }
        else if (meshSel == MT_HOMENTF) {                  // Home messages on the screen: on / off
          meshHomeNotice = !meshHomeNotice;
          extern void saveSettings();
          saveSettings();
          addLogMessage(String("[TFT Task] Home messages on the screen: ") + (meshHomeNotice ? "on" : "off"));
        }
        else return true;
      }
      return false;
    case MV_PICK: {
      int n = meshPickRows();
      if (ev == EV_PUSH_LONG || (ev == EV_PUSH && meshPickSel == n - 1)) { meshView = MV_TOP; meshSel = meshIs112 ? MT_SEND112 : meshHome ? MT_SENDHOME : MT_SEND1; }
      else if (ev == EV_RIGHT) meshPickSel = (meshPickSel + 1) % n;
      else if (ev == EV_LEFT) meshPickSel = (meshPickSel + n - 1) % n;
      else if (ev == EV_PUSH) {
        int q = meshPickSel - meshPickHead();
        if (meshPickHead() == 2 && meshPickSel == 0) meshAll = !meshAll;          // To: own Wijk / all Wijks
        else if (q < 0) { kbSel = 0; kbMode = 0; meshView = MV_KEYS; }   // type (keeps what was typed)
        else {
          String t = meshQuick(q);
          strlcpy(meshText, t.c_str(), sizeof(meshText));
          meshTextLen = strlen(meshText);
          meshReq = 0; meshArmedMs = 0;
          meshView = MV_CONFIRM;
        }
      }
      return false;
    }
    case MV_KEYS: {
      int r = textKeys(ev, meshText, meshTextLen, MESH_SEND_MAX);
      if (r < 0) meshView = MV_PICK;
      else if (r > 0) { meshReq = 0; meshArmedMs = 0; meshView = MV_CONFIRM; }
      return false;
    }
    case MV_CONFIRM:
      if (meshReq) {                                     // sent (or failed): any push / hold = done
        if (ev == EV_PUSH || ev == EV_PUSH_LONG) {
          bool ok = espnowMeshSendResult(meshReq) > 0;
          if (ok) { meshTextLen = 0; meshText[0] = 0; }
          meshReq = 0;
          meshView = MV_TOP; meshSel = MT_INBOX;
        }
        return false;
      }
      if (ev == EV_PUSH_LONG) { meshArmedMs = 0; meshView = MV_PICK; }
      else if (ev == EV_PUSH) {
        if (meshIs112 && !meshArmed()) { meshArmedMs = millis(); return false; }   // first of two pushes
        meshArmedMs = 0;
        meshReq = espnowMeshSend(meshIs112, meshAll && !meshHome, meshText, meshHome);
        if (!meshReq) meshReq = -1;                     // refused at once: shows espnowMeshSendError()
        addLogMessage(String("[TFT Task] ") + meshSendName() + " message from the menu" +
                      (meshReq > 0 ? "" : String(" refused: ") + espnowMeshSendError()));
      } else {
        meshArmedMs = 0;                                 // turning cancels the first 112 push
      }
      return false;
    case MV_INBOX:
      if (ev == EV_PUSH_LONG || (ev == EV_PUSH && (!n || meshSel >= n))) { meshView = MV_TOP; meshSel = 0; }   // Back is the last row
      else if (n && ev == EV_RIGHT) meshSel = (meshSel + 1) % (n + 1);
      else if (n && ev == EV_LEFT) meshSel = (meshSel + n) % (n + 1);
      else if (n && ev == EV_PUSH) { meshMsg = meshSel; meshView = MV_MSG; }
      return false;
    case MV_MSG:
      if (ev == EV_PUSH_LONG) { meshSel = meshMsg; meshView = MV_INBOX; }
      else if (n && ev == EV_PUSH) {                     // options: Back / Delete / Delete all
        MeshInboxMsg m;
        if (espnowInboxGet(meshMsg, m)) { meshMenuId = m.id; meshMenuSel = MM_BACK; meshArmedMs = 0; meshView = MV_MSGMENU; }
      }
      else if (n && ev == EV_RIGHT) meshMsg = (meshMsg + 1) % n;          // older
      else if (n && ev == EV_LEFT) meshMsg = (meshMsg + n - 1) % n;        // newer
      return false;
    case MV_MSGMENU:
      if (ev == EV_PUSH_LONG) { meshArmedMs = 0; meshView = MV_MSG; }
      else if (ev == EV_RIGHT) { meshArmedMs = 0; meshMenuSel = (meshMenuSel + 1) % MM_COUNT; wheelTurn(1); }
      else if (ev == EV_LEFT)  { meshArmedMs = 0; meshMenuSel = (meshMenuSel + MM_COUNT - 1) % MM_COUNT; wheelTurn(-1); }
      else if (ev == EV_PUSH) {
        if (meshMenuSel == MM_BACK) { meshView = MV_MSG; }
        else if (meshMenuSel == MM_DELETE) {
          if (espnowInboxDelete(meshMenuId)) {
            if (meshMsg < meshNewAtOpen) meshNewAtOpen--;  // the "new" dots stay on the right rows
            addLogMessage("[TFT Task] Mesh message deleted from the menu");
          }
          meshSel = max(0, min(meshMsg, espnowInboxCount() - 1));   // the next (older) one takes its row
          meshView = MV_INBOX;
        } else if (!meshArmed()) {
          meshArmedMs = millis();                        // Delete all: first of two pushes
        } else {
          meshArmedMs = 0;
          espnowClearInbox();
          meshNewAtOpen = 0;
          addLogMessage("[TFT Task] Mesh inbox cleared from the menu");
          meshSel = 0; meshTop = 0;
          meshView = MV_INBOX;
        }
      }
      return false;
    case MV_COORD: {
      int rows = meshCoordN + 2;                         // Automatic, the coordinators, Back
      if (ev == EV_RIGHT) meshCoordSel = (meshCoordSel + 1) % rows;
      else if (ev == EV_LEFT) meshCoordSel = (meshCoordSel + rows - 1) % rows;
      else if (ev == EV_PUSH_LONG || meshCoordSel == rows - 1 || !espnowMeshReady()) { meshView = MV_TOP; meshSel = MT_COORD; }
      else if (meshCoordSel != meshCoordChosen()) {
        addLogMessage("[TFT Task] Mesh coordinator from the menu: " +
                      (meshCoordSel ? meshCoordName(meshCoords[meshCoordSel - 1]) : String("automatic")));
        espnowMeshCoordinatorSet(meshCoordSel ? meshCoords[meshCoordSel - 1].mac : nullptr);
      }
      return false;
    }
    case MV_INFO:
      if (ev == EV_PUSH_LONG || ev == EV_PUSH) { meshView = MV_TOP; meshSel = MT_INFO; }
      else if (ev == EV_RIGHT) meshInfoTop = meshInfoTop >= meshInfoMaxTop ? 0 : meshInfoTop + 1;   // wraps (2-button boards)
      else if (ev == EV_LEFT && meshInfoTop > 0) meshInfoTop--;
      return false;
  }
  return false;
}


// Pager screens (above, after drawMeshPage). true = back to the menu
static void pagerSend() {
  pagerJob = queuePocsagMessage(pagerRic, pagerText);    // before the pages from DAPNET
  if (pagerJob) {
    pagerState = PGS_WAITING;
    pagerRemember(pagerRic);
    addLogMessage("[TFT Task] Page to " + String(pagerRic) + " from the menu");
    return;
  }
  pagerState = PGS_REFUSED;
  pagerWhy = pocsagWaitingCount() >= POCSAG_QUEUE_SIZE ? "Too many pages wait"
           : "Black or white list on the web page";
}

#include "src/display/tft_quiet_menu.h"      // Quiet hours: on / off, from, to
#include "src/display/tft_watch_menu.h"      // Watch list: the last callers, your list, type one

static bool pagerInput(uint8_t ev) {
  pagerInputMs = millis();
  int dir = ev == EV_RIGHT ? 1 : ev == EV_LEFT ? -1 : 0;
  auto turn = [&](int n) { pagerSel = (pagerSel + dir + n) % n; };
  switch (pagerView) {
    case PGV_TOP:
      if (dir) { turn(PT_COUNT); wheelTurn(dir); }
      else if (ev == EV_PUSH_LONG || pagerSel == PT_BACK) return true;
      else if (pagerSel == PT_SEND) pagerShow(PGV_NUM);
      else pagerOpenList(pagerSel == PT_SENT);
      return false;
    case PGV_NUM: {
      uint32_t nums[PAGER_RECENT + 1];
      int n = pagerNumbers(nums);
      if (dir) turn(n + 2);
      else if (ev == EV_PUSH_LONG || pagerSel > n) pagerShow(PGV_TOP, PT_SEND);
      else if (pagerSel == n) pagerShow(PGV_NUMKEYS);
      else { pagerRic = nums[pagerSel]; pagerShow(PGV_TEXT); }
      return false;
    }
    case PGV_NUMKEYS: {
      uint32_t nums[PAGER_RECENT + 1];
      if (!dir) pagerBadNumber = false;
      int r = textKeys(ev, pagerDigits, pagerDigitsLen, 7, true);
      if (r < 0) pagerShow(PGV_NUM, pagerNumbers(nums));
      else if (r > 0) {
        uint32_t v = strtoul(pagerDigits, nullptr, 10);
        if (v < 1 || v > POCSAG_RIC_MAX) pagerBadNumber = true;
        else { pagerRic = v; pagerShow(PGV_TEXT); }
      }
      return false;
    }
    case PGV_TEXT:
      if (dir) turn(PAGER_QUICKS + 2);
      else if (ev == EV_PUSH_LONG || pagerSel > PAGER_QUICKS) pagerShow(PGV_NUM);
      else if (pagerSel == 0) pagerShow(PGV_TEXTKEYS);
      else {
        strlcpy(pagerText, (PAGER_QUICK[pagerSel - 1] + userCallsign).c_str(), sizeof(pagerText));
        pagerState = PGS_ASK;
        pagerShow(PGV_CONFIRM);
      }
      return false;
    case PGV_TEXTKEYS: {
      int r = textKeys(ev, pagerTyped, pagerTypedLen, POCSAG_MSG_MAX_LEN);
      if (r < 0) pagerShow(PGV_TEXT);
      else if (r > 0) {
        strlcpy(pagerText, pagerTyped, sizeof(pagerText));
        pagerState = PGS_ASK;
        pagerShow(PGV_CONFIRM);
      }
      return false;
    }
    case PGV_CONFIRM:
      if (dir) return false;
      if (pagerState == PGS_ASK) {
        if (ev == EV_PUSH_LONG) pagerShow(PGV_TEXT);
        else pagerSend();
      } else {                                           // sent, waiting (goes on by itself) or refused
        if (pagerState != PGS_REFUSED && !strcmp(pagerText, pagerTyped)) { pagerTypedLen = 0; pagerTyped[0] = 0; }
        pagerShow(PGV_TOP, pagerState == PGS_REFUSED ? PT_SEND : PT_SENT);
      }
      return false;
    case PGV_RECV: case PGV_SENT: {
      pagerFollow();
      int n = pagerRows(pagerSentList);
      if (dir && n) { turn(n + 1); pagerNote(); }
      else if (!dir && (ev == EV_PUSH_LONG || pagerSel >= n)) pagerShow(PGV_TOP, pagerSentList ? PT_SENT : PT_RECV);
      else if (!dir) pagerView = PGV_MSG;
      return false;
    }
    case PGV_MSG: {
      pagerFollow();
      int n = pagerRows(pagerSentList);
      if (dir && n) { turn(n); pagerNote(); }
      else if (!dir) pagerView = pagerSentList ? PGV_SENT : PGV_RECV;
      return false;
    }
  }
  return false;
}

// Services screens (above, before drawPage)
// On / off. DAPNET, Telegram and MQTT at once; WireGuard and UniversalMesh with a restart (push twice)
static void svToggle() {
  const int s = svService;
  const bool on = !svOn(s);
  if (on && !svSetUp(s)) { svSay("Set it up on the web page first"); return; }
  if (s == SV_MESH && svMeshNeeded()) { svSay("DMR or DAPNET needs it: see the web page"); return; }
  if (svRestarts(s) && !svArmed()) { svArmedMs = millis(); return; }
  svArmedMs = 0;
  bool ok = true;
  switch (s) {
    case SV_DAPNET:   dapnetEnabled = on; break;
    case SV_TELEGRAM:
      telegramEnabled = on;
      telegramTestState = TG_TEST_NONE;
      if (on) { initTelegramTask(); ok = telegramTaskHandle != nullptr; if (!ok) telegramEnabled = false; }
      break;
    case SV_MQTT:     mqttEnabled = on; break;
    case SV_WG:       wgEnabled = on; break;
    case SV_MESH:     espnowSenderEnabled = on; break;
  }
  if (!ok) { svSay("Not enough memory, restart the hotspot"); return; }
  saveSettings();
  addLogMessage(String("[TFT Task] ") + SV_NAME[s] + (on ? " on" : " off") + " (menu)");
  if (s == SV_DAPNET) pocsagDapnetApply();
  if (s == SV_MQTT) mqttApply();
  if (svRestarts(s)) {
    drawMessageScreen("SERVICES", "Restarting...", (String(SV_NAME[s]) + (on ? " on" : " off")).c_str());
    delay(800);
    ESP.restart();
  }
}

static bool svInput(uint8_t ev) {                // true = back to the menu
  svInputMs = millis();
  const int dir = ev == EV_RIGHT ? 1 : ev == EV_LEFT ? -1 : 0;
  if (svView == SVV_INFO) {
    if (!dir) svView = SVV_SERVICE;
    return false;
  }
  if (svView == SVV_SERVICE) svBuild();
  const int n = svView == SVV_TOP ? (int)SV_COUNT : svCount;
  if (dir) {
    svSel = (svSel + dir + n) % n;
    svArmedMs = svNoteMs = 0;
    wheelTurn(dir);
    return false;
  }
  wheelTurnMs = 0;
  if (svView == SVV_TOP) {
    if (ev == EV_PUSH_LONG || svSel == SV_BACK) return true;
    svService = svSel;
    svView = SVV_SERVICE;
    svSel = svTop = svCount = 0;
    if (telegramTestState != TG_TEST_RUNS) telegramTestState = TG_TEST_NONE;
    return false;
  }
  const int item = svItems[svSel];
  if (item != SI_SWITCH || ev == EV_PUSH_LONG) svArmedMs = 0;
  svNoteMs = 0;
  if (ev == EV_PUSH_LONG || item == SI_BACK) {
    svView = SVV_TOP;
    svSel = svService;
    svTop = 0;
    return false;
  }
  auto flip = [](bool &v, const char *name) {
    v = !v;
    saveSettings();
    addLogMessage(String("[TFT Task] ") + name + (v ? " on" : " off") + " (menu)");
  };
  switch (item) {
    case SI_SWITCH: svToggle(); break;
    case SI_TEST:   if (telegramTestState != TG_TEST_RUNS && !sendTelegramTest()) svSay("Busy, try again in a moment"); break;
    case SI_PAGES:
      if (!telegramRicForwardEnabled && !telegramRicList.length()) svSay("Fill in the pager numbers on the web page first");
      else flip(telegramRicForwardEnabled, "Telegram: forward pages");
      break;
    case SI_112:
      if (svService == SV_MQTT) flip(mqtt112Forward, "MQTT: publish 112");
      else flip(telegram112Forward, "Telegram: forward 112");
      break;
    case SI_MESHDMR:    flip(espnowDmrEnabled, "UniversalMesh: share DMR"); break;
    case SI_MESHPOCSAG: flip(espnowPocsagEnabled, "UniversalMesh: share pages"); break;
    case SI_INFO:       svView = SVV_INFO; break;
  }
  return false;
}

// ---- Wi-Fi networks: knob input and background results (fernandofatech's CE fork, adapted) ------
static void wifiConnectSlot(int slot) {      // a saved network: connect now (nothing is saved)
  if (!wifiRequestSwitch(slot)) return;      // an earlier switch is still running
  wifiConnecting = slot; wifiConnectMs = millis(); wifiSwitchFailed = false;
  addLogMessage("[TFT Task] Wi-Fi slot " + String(slot) + " chosen on the screen");
}

static void wifiOpenPage() {                 // menu → Wi-Fi networks
  wifiView = WV_SAVED; wifiSel = 0; wifiConnecting = -1; wifiSwitchFailed = false; wifiNote = "";
  wifiLastInputMs = millis();
  wifiStartScan();
}

// Knob on the on-screen keyboard (what is typed: kbTarget). True = OK pushed
static bool kbInput(uint8_t ev) {
  bool name = kbTarget != 0;
  char *buf = name ? kbName : kbText;
  uint8_t &len = name ? kbNameLen : kbLen;
  const int cap = name ? (int)sizeof(kbName) - 1 : (int)sizeof(kbText) - 2;
  int n = kbKeyCount();
  if (ev == EV_RIGHT) kbSel = (kbSel + 1) % n;
  else if (ev == EV_LEFT) kbSel = (kbSel + n - 1) % n;
  else if (ev == EV_PUSH) {
    int act; int16_t x, y, w;
    char c = kbKey(kbSel, act, x, y, w);
    if (act < 0 || act == KA_SPACE) {
      if (len < cap) { buf[len++] = act < 0 ? c : ' '; buf[len] = 0; }
    } else if (act == KA_DEL) {
      if (len) buf[--len] = 0;
    } else if (act == KA_CASE || act == KA_SYM) {
      int before = n - KA_COUNT;                         // keep the cursor on the same action key
      kbMode = act == KA_CASE ? (kbMode == 1 ? 0 : 1) : (kbMode == 2 ? 0 : 2);
      kbSel = kbKeyCount() - KA_COUNT + (kbSel - before);
    } else if (act == KA_SHOW) {
      kbHide = !kbHide;
    } else if (act == KA_OK) {
      return true;
    }
  }
  return false;
}

// Knob on the Wi-Fi page. Returns true when the page closes (hold on the saved list).
static bool wifiInput(uint8_t ev) {
  bool back = ev == EV_PUSH_LONG;
  wifiLastInputMs = millis();
  switch (wifiView) {
    case WV_SAVED: {
      if (back) return true;
      int slots[WIFI_SLOT_COUNT];
      int n = wifiSaved(slots);
      if (ev == EV_RIGHT) wifiSel = min(wifiSel + 1, n + 1);
      else if (ev == EV_LEFT) wifiSel = max(wifiSel - 1, 0);
      else if (ev == EV_PUSH && wifiSel > n) return true;     // Back
      else if (ev == EV_PUSH && wifiSel == n) {
        wifiView = WV_SCAN; scanSel = 0; scanCount = -1;
        wifiStartScan();
      } else if (ev == EV_PUSH && wifiConnecting < 0) {
        wifiConnectSlot(slots[wifiSel]);
      }
      return false;
    }
    case WV_SCAN: {
      if (back) { wifiView = WV_SAVED; return false; }
      if (wifiScanning || scanCount < 0) return false;
      if (ev == EV_RIGHT) scanSel = min(scanSel + 1, scanCount + 1);
      else if (ev == EV_LEFT) scanSel = max(scanSel - 1, 0);
      else if (ev == EV_PUSH && scanSel > scanCount) wifiView = WV_SAVED;   // Back
      else if (ev == EV_PUSH && scanSel == scanCount) {
        scanCount = -1; scanSel = 0;
        wifiStartScan();
      } else if (ev == EV_PUSH) {
        const ScanNet &w = scanNets[scanSel];
        if (w.slot >= 0) {                              // saved already: same as picking it on the list
          int slots[WIFI_SLOT_COUNT];
          int n = wifiSaved(slots);
          for (int i = 0; i < n; i++) if (slots[i] == w.slot) wifiSel = i;
          wifiView = WV_SAVED;
          if (wifiConnecting < 0) wifiConnectSlot(w.slot);
        } else if (w.open) {
          tryWasOpen = true;
          wifiJoin(w.ssid, "");
        } else {
          tryWasOpen = false;
          kbOpen(w.ssid);
        }
      }
      return false;
    }
    case WV_KEYS: {
      bool name = kbTarget == 1;
      if (back) { wifiView = name ? WV_SLOT : WV_SCAN; return false; }
      kbTooShort = false;
      if (ev == EV_PUSH) tryFailed = false;
      if (kbInput(ev)) {
        if (name) {                                      // save the joined network (empty name = keep)
          if (wifiSaveJoined(slotSel, kbName)) {
            wifiNote = "Saved in slot " + String(slotSel) + ": " + String(kbName[0] ? kbName : wifiSlotLabel[slotSel].c_str());
            wifiNoteUntil = millis() + 4000;
            int slots[WIFI_SLOT_COUNT];
            int n2 = wifiSaved(slots);
            for (int i = 0; i < n2; i++) if (slots[i] == slotSel) wifiSel = i;
          }
          wifiView = WV_SAVED;
          wifiStartScan();
        }
        else if (kbLen < 8) kbTooShort = true;
        else wifiJoin(kbSsid, kbText);
      }
      return false;
    }
    case WV_SLOT: {
      if (back) {                                       // don't save: stays connected until a reboot
        wifiForgetJoined();
        wifiNote = String("Connected, not saved: ") + kbSsid; wifiNoteUntil = millis() + 4000;
        wifiView = WV_SAVED;
        return false;
      }
      if (ev == EV_RIGHT) slotSel = (slotSel + 1) % WIFI_SLOT_COUNT;
      else if (ev == EV_LEFT) slotSel = (slotSel + WIFI_SLOT_COUNT - 1) % WIFI_SLOT_COUNT;
      else if (ev == EV_PUSH) nameOpen(slotSel);
      return false;
    }
    default:                                            // trying: it goes on in the background
      if (back) wifiView = WV_SAVED;
      return false;
  }
}

// Knob on the Mode screen. Returns true when it goes back to the menu.
static bool modeSelectable(int i) {
  uint8_t m = modeChoices[i];
  return m == MMDVM_MODE_NONE || m == MODE_BACK || m == MODE_PAGES || mmdvmModeImplemented(m);
}

// Knob on the Boot logo screen (drawn by drawLogoPage() above). Rows: 0 = default, 1..logoCount =
// logos; with no logos a row 1 "Download the logo pack". True = back to the menu.
static bool logoInput(uint8_t ev) {
  if (ev == EV_PUSH_LONG) return true;
  if (logoDownloading) return false;
  int rows = 1 + (logoCount ? logoCount : 1);
  if (ev == EV_RIGHT || ev == EV_LEFT) {
    logoArmedMs = 0;
    logoMsg = "";
    logoSel = (logoSel + (ev == EV_RIGHT ? 1 : rows - 1)) % rows;
  } else if (ev == EV_PUSH) {
    if (!logoCount && logoSel == 1) { logoDownload(); return false; }
    if (!logoArmed()) logoArmedMs = millis();
    else { logoArmedMs = 0; logoSet(); }
  }
  return false;
}

static bool txlInput(uint8_t ev) {              // true = back to the menu
  txlLastInputMs = millis();
  switch (ev) {
    case EV_RIGHT: txlValue = txlStep(txlValue, 1);  break;
    case EV_LEFT:  txlValue = txlStep(txlValue, -1); break;
    case EV_PUSH:  modemSetTxLevel(txlValue); txlSent = true; break;
    case EV_PUSH_LONG: return true;
  }
  return false;
}

static bool tzInput(uint8_t ev) {               // time zone list. True = back to the menu
  if (ev == EV_PUSH_LONG) return true;
  if (ev == EV_RIGHT) tzSel = min(tzSel + 1, TIME_ZONE_COUNT);
  else if (ev == EV_LEFT) tzSel = max(tzSel - 1, 0);
  else if (tzSel == TIME_ZONE_COUNT) return true;
  else tzUse(tzSel);
  return false;
}

// Knob on the Frequency screen: turn = next digit / change it, push = pick it, hold = out. True = back to the menu
static bool freqInput(uint8_t ev) {
  rfLastInputMs = millis();
  const int n = freqRows * FREQ_DIGITS, cells = n + 2;       // the digits, Apply, Back
  bool turn = ev == EV_RIGHT || ev == EV_LEFT;
  int dir = ev == EV_RIGHT ? 1 : -1;
  if (ev == EV_PUSH_LONG) {
    if (!freqEdit) return true;
    freqEdit = false;
  } else if (turn && freqEdit) {
    int64_t v = (int64_t)freqVal[freqSel / FREQ_DIGITS] + dir * (int64_t)FREQ_STEP[freqSel % FREQ_DIGITS];
    if (v >= 100000000 && v <= 999999990) freqVal[freqSel / FREQ_DIGITS] = (uint32_t)v;
    rfSent = false;
  } else if (turn) {
    freqSel = (freqSel + cells + dir) % cells;
    rfArmedMs = 0;
  } else if (freqSel < n) {
    freqEdit = !freqEdit;
  } else if (freqSel == n + 1) {
    return true;
  } else if (freqChanged() && !freqProblem() && modemRadioState() != MRS_WAITING) {
    if (!rfArmed()) { rfArmedMs = millis(); return false; }
    rfArmedMs = 0; rfSent = true;
    modemSetRadio(freqVal[freqRows - 1], freqVal[0], dmrColorCode, dmrRfPower);   // row 0 = what the radio receives
  }
  return false;
}

static bool rvInput(uint8_t ev) {               // colour code / RF power. True = back to the menu
  rfLastInputMs = millis();
  if (ev == EV_PUSH_LONG) return true;
  if (ev == EV_PUSH) {
    if (rvValue != rvInUse() && modemRadioState() != MRS_WAITING) {
      rfSent = true;
      modemSetRadio(dmrRxFreq, dmrTxFreq, rvPower ? dmrColorCode : (uint8_t)rvValue, rvPower ? (uint8_t)rvValue : dmrRfPower);
    }
    return false;
  }
  int dir = ev == EV_RIGHT ? 1 : -1;
  if (rvPower) rvValue = constrain((dir > 0 ? rvValue / 5 + 1 : (rvValue + 4) / 5 - 1) * 5, 5, 255);
  else         rvValue = constrain(rvValue + dir, 1, 15);
  if (rvValue != rvInUse()) rfSent = false;
  return false;
}

// Knob on the Snapshots screen (drawn by drawSnapPage() above). True = back to the menu
static bool snapInput(uint8_t ev) {
  snapInputMs = millis();
  if (snapNaming) {
    if (ev == EV_PUSH_LONG) { snapNaming = false; return false; }   // don't save
    if (kbInput(ev)) snapSave();
    else if (ev == EV_PUSH) { snapNote = ""; snapReplace = ""; }    // typed: another name
    return false;
  }
  if (snapPick) {
    if (ev == EV_PUSH_LONG) { snapPick = false; snapArmedMs = 0; }
    else if (ev == EV_RIGHT || ev == EV_LEFT) {
      snapArmedMs = 0;
      snapPickSel = (snapPickSel + (ev == EV_RIGHT ? 1 : SP_COUNT - 1)) % SP_COUNT;
    } else if (ev == EV_PUSH) {
      String name = snapNames[snapSel];                  // a copy: deleting reads the list again
      if (snapPickSel == SP_BACK) snapPick = false;
      else if (snapPickSel == SP_LOAD) snapLoad(name);
      else if (!snapArmed()) snapArmedMs = millis();
      else snapDelete(name);
    }
    return false;
  }
  if (ev == EV_PUSH_LONG) return true;
  if (ev == EV_RIGHT || ev == EV_LEFT) {
    snapSel = (snapSel + (ev == EV_RIGHT ? 1 : snapCount + 1)) % (snapCount + 2);
    if (snapSel < snapTop) snapTop = snapSel;
    if (snapSel >= snapTop + SNAP_ROWS) snapTop = snapSel - SNAP_ROWS + 1;
  } else if (ev == EV_PUSH) {
    if (snapSel > snapCount) return true;                // Back
    if (snapSel == snapCount) snapNameOpen();
    else { snapPick = true; snapPickSel = SP_LOAD; snapArmedMs = 0; }
  }
  return false;
}

static bool modeInput(uint8_t ev) {
  if (ev == EV_PUSH_LONG) return true;
  modeBuild();
  if (ev == EV_RIGHT || ev == EV_LEFT) {
    int dir = ev == EV_RIGHT ? 1 : -1;
    for (int n = 0; n < modeChoiceCount; n++) {       // skip "coming soon" rows, never gets stuck: Off is always selectable
      modeSel = (modeSel + dir + modeChoiceCount) % modeChoiceCount;
      if (modeSelectable(modeSel)) break;
    }
    wheelTurn(dir);
  } else if (ev == EV_PUSH && modeSel < modeChoiceCount && modeChoices[modeSel] == MODE_BACK) {
    return true;
  } else if (ev == EV_PUSH && modeSel < modeChoiceCount && modeChoices[modeSel] == MODE_PAGES) {   // stays on the screen
    extern void saveSettings();
    modePocsagEnabled = !modePocsagEnabled;
    saveSettings();
    addLogMessage(String("[TFT Task] POCSAG ") + (modePocsagEnabled ? "on" : "off") + " (menu)");
    pocsagDapnetApply();                                // starts the tasks, DAPNET logs in or out; no restart
  } else if (ev == EV_PUSH && modeSel < modeChoiceCount && modeSelectable(modeSel) &&
             modeChoices[modeSel] != mmdvmActiveMode) {
    mmdvmRequestMode(modeChoices[modeSel], "knob menu");   // stays on the screen: it shows the switch
  }
  return false;
}

static int ysfMove(int sel, int count, int dir) {     // the next row of a list
  if (count <= 0) return 0;
  // One at a time; long lists ten at a time while the knob is spun fast: the last 5 clicks the same way
  // within 0.4 s (over 5 clicks, so a slow redraw that hands over two clicks at once does not count as fast)
  static unsigned long at[5];
  static int lastDir = 0, run = 0;
  unsigned long now = millis();
  if (dir != lastDir || now - at[4] > 150) { lastDir = dir; run = 0; }   // the other way, or a slower click: one at a time again
  memmove(at, at + 1, sizeof(at) - sizeof(at[0]));
  at[4] = now;
  if (run < 5) run++;
  if (count > 200 && run == 5 && now - at[0] < 400) return constrain(sel + dir * 10, 0, count - 1);
  return (sel + dir + count) % count;
}

// Knob on the YSF screen. Returns true when it goes back to the menu.
static bool ysfInput(uint8_t ev) {
  const YsfDirData *d = ysfDirData();
  bool back = ev == EV_PUSH_LONG;
  switch (ysfView) {
    case YV_SEARCH:
      searchInputMs = millis();
      if (back) { ysfView = YV_CHOOSER; return false; }
      if (kbInput(ev)) {                                 // OK
        String t = kbName;
        t.trim();
        if (!t.length() || ysfSearchCount() == 0) return false;   // the line above the keys says why
        strlcpy(ysfSearch, t.c_str(), sizeof(ysfSearch));
        ysfOpenList(3, "");
      }
      return false;
    case YV_GROUPS:
      if (back) { ysfView = YV_CHOOSER; return false; }
      if (!d) { if (ev == EV_PUSH && ysfDirState() == YSD_FAILED) ysfDirRequest(); return false; }
      if (ev == EV_RIGHT) ysfGroupSel = ysfMove(ysfGroupSel, d->groupCount, 1);
      else if (ev == EV_LEFT) ysfGroupSel = ysfMove(ysfGroupSel, d->groupCount, -1);
      else if (ev == EV_PUSH && ysfGroupSel < d->groupCount) ysfOpenList(2, d->groups[ysfGroupSel].cc);
      return false;
    case YV_LIST:
      if (back) {
        if (ysfListKind == 3) ysfSearchOpen();           // change the text
        else ysfView = ysfListKind == 2 ? YV_GROUPS : YV_CHOOSER;
        return false;
      }
      if (!d) { if (ev == EV_PUSH && ysfDirState() == YSD_FAILED) ysfDirRequest(); return false; }
      if (d != ysfListFor) ysfBuildList();
      if (ev == EV_RIGHT) ysfListSel = ysfMove(ysfListSel, ysfListCount, 1);
      else if (ev == EV_LEFT) ysfListSel = ysfMove(ysfListSel, ysfListCount, -1);
      else if (ev == EV_PUSH && ysfItem(ysfListSel)) {
        const YsfReflector *r = ysfItem(ysfListSel);
        ysfRequestLink(r->id, r->name, r->host, r->port);
        addLogMessage("[TFT Task] YSF link " + String(r->name) + " from the menu");
        ysfView = YV_CHOOSER;                          // the chooser shows the link state
      }
      return false;
    default:
      if (back) return true;
      if (ev == EV_RIGHT) { ysfChooseSel = (ysfChooseSel + 1) % (YSF_CHOICES + 1); wheelTurn(1); }
      else if (ev == EV_LEFT) { ysfChooseSel = (ysfChooseSel + YSF_CHOICES) % (YSF_CHOICES + 1); wheelTurn(-1); }
      else if (ev == EV_PUSH) {
        if (ysfChooseSel == YSF_CHOICES) return true;    // Back
        ysfDirRequest();
        switch (ysfChooseSel) {
          case 0: ysfOpenList(1, ""); break;
          case 1: ysfView = YV_GROUPS; ysfGroupSel = 0; break;
          case 2: ysfOpenList(0, ""); break;
          case 3: ysfSearchOpen(); break;
          case 4: if (ysfListId()) ysfToggleFavorite(ysfListId()); break;
          default: if (ysfSettings.reflName[0]) ysfRequestUnlink(); break;
        }
      }
      return false;
  }
}

// ---- Reflector / talkgroup pickers for the other modes (knob menu) ---------------------------------
// Idea, layout and flow from fernandofatech's CE fork (his D-Star, M17, P25 / NXDN and C4FM > DMR pages),
// rebuilt on the YSF screen above: a chooser, the lists (from the directories the web pages use) and, for
// D-Star / M17, a module picker (A-Z) that links. The C4FM / NXDN > DMR talkgroup comes from the
// DMR favourites (system_dmrfavs.h, his idea) or the BrandMeister talkgroup list by country.
enum PickKind : uint8_t { PK_DSTAR, PK_M17, PK_TGR, PK_X2D };
enum PickView : uint8_t { PV_CHOOSER, PV_GROUPS, PV_LIST, PV_MODULE, PV_SEARCH };
static uint8_t pkKind = PK_DSTAR, pkView = PV_CHOOSER;
static int pkChooseSel = 0, pkGroupSel = 0, pkListSel = 0;
static int8_t pkListKind = 0;                  // D-Star: 0 favourites, 1 DCS / XLX, 2 XRF. P25/NXDN: 0 favourites, 1 all. DMR: 0 favourites, 1 a region. All: PK_FOUND
static const int8_t PK_FOUND = 9;              // what Search found
static char pkSearch[4][sizeof(ysfSearch)];    // the last search text of each kind
static uint32_t pkTyped = 0;                   // DMR search: a typed talkgroup that is not in the list (its first row), 0 = none
static uint16_t pkGroupKey = 0;                // C4FM > DMR: the country (MCC) or Worldwide / Other
static const int PK_LIST_CAP = 1500;
static uint16_t *pkIdx = nullptr;              // PSRAM, made the first time a filtered list opens
static int pkCount = 0;
static const void *pkFor = nullptr;            // the directory the list was built from (rebuilt after a refresh)
static char pkPickName[8] = "";
static char pkPickModule = 'C';
static DmrFav pkFavs[DMR_MAX_FAVS];            // DMR: the favourites of this network, copied for the open list
static bool pkAddStatic = false;               // DMR list opened from Static talkgroups: push adds a static one
static uint8_t stSlot();

// P25 / NXDN: the talkgroup link of the network side of the active mode (nullptr when it has none)
static TgReflLink *tgrLink() {
  switch (mmdvmActiveMode) {
    case MMDVM_MODE_P25: case MMDVM_MODE_YSF2P25: return &p25Link;
    case MMDVM_MODE_NXDN: case MMDVM_MODE_YSF2NXDN: case MMDVM_MODE_DMR2NXDN: return &nxdnLink;
    default: return nullptr;
  }
}
static RefDirKind tgrKind() { return tgrLink() == &nxdnLink ? RFD_NXDN : RFD_P25; }
static const char *tgrName() { return tgrLink() == &nxdnLink ? "NXDN" : "P25"; }

// DMR on a BrandMeister master: the talkgroup list is BrandMeister's (other networks number their groups
// differently) and a short key-up links a talkgroup there. Not on the mesh relay or XLX; a host that is not
// in the server list (often a BrandMeister IP address) counts as BrandMeister unless its name says otherwise.
extern String dmrServer;
extern bool dmrServerEspNow;
static bool dmrOnBrandmeister() {
  if (dmrServerEspNow || dmrXlxActive()) return false;
  const BMServer *srv = findKnownServer(dmrServer);
  if (srv) return !strcmp(srv->network, "BrandMeister");
  String h = dmrServer;
  h.toLowerCase();
  return h.indexOf("tgif") < 0 && h.indexOf("freedmr") < 0 && h.indexOf("systemx") < 0 &&
         h.indexOf("freestar") < 0 && h.indexOf("adn") < 0;
}

// The DMR talkgroup picker: DMR (links with a short key-up), C4FM > DMR and NXDN > DMR (the talkgroup the
// cross mode calls). Favourites on every network, the talkgroup list in DMR only on BrandMeister.
static bool x2dActive() {
  if (mmdvmActiveMode == MMDVM_MODE_DMR) return modeDmrEnabled && dmrFavsNet().length();
  return mmdvmActiveMode == MMDVM_MODE_YSF2DMR || mmdvmActiveMode == MMDVM_MODE_NXDN2DMR;
}
static bool x2dListOk() { return mmdvmActiveMode != MMDVM_MODE_DMR || dmrOnBrandmeister(); }
static uint32_t x2dTg() {
  if (mmdvmActiveMode == MMDVM_MODE_DMR) return dmrLinkedTg[2];
  return mmdvmActiveMode == MMDVM_MODE_NXDN2DMR ? (uint32_t)nxdn2dmrTg : (uint32_t)ysf2dmrTg;
}
static const char *x2dName() {
  return mmdvmActiveMode == MMDVM_MODE_DMR ? "DMR" : mmdvmActiveMode == MMDVM_MODE_NXDN2DMR ? "NXDN > DMR" : "C4FM > DMR";
}

static int pkChoices() { return pkKind == PK_DSTAR ? 6 : pkKind == PK_M17 || pkKind == PK_X2D ? 4 : 5; }

static void pkDirRequest() {
  switch (pkKind) {
    case PK_DSTAR: dstarDirRequest(); break;
    case PK_M17:   m17DirRequest(); break;
    case PK_TGR:   refDirRequest(tgrKind()); break;
    default:       if (x2dListOk()) tgDirRequest(); break;
  }
}

static bool pkDirFailed() {
  switch (pkKind) {
    case PK_DSTAR: return dstarDirState() == DSD_FAILED;
    case PK_M17:   return m17DirState() == M7D_FAILED;
    case PK_TGR:   return refDirState(tgrKind()) == RFD_FAILED;
    default:       return tgDirState() == TGD_FAILED;
  }
}

static String pkDirStateText() {
  return pkDirFailed() ? "List download failed, push to retry" : "Loading the list...";
}

static bool pkIdxReady() {
  if (!pkIdx) pkIdx = (uint16_t *)ps_malloc(PK_LIST_CAP * sizeof(uint16_t));
  if (!pkIdx) pkIdx = (uint16_t *)malloc(PK_LIST_CAP * sizeof(uint16_t));
  return pkIdx != nullptr;
}

// A search text that is only a number ("91", "tg 91"): that number, else 0
static uint32_t searchNumber(const char *t) {
  uint32_t n = 0;
  if (!*t || strlen(t) > 8) return 0;
  for (; *t; t++) { if (!isdigit((unsigned char)*t)) return 0; n = n * 10 + (*t - '0'); }
  return n;
}
// "TG 91" and "tg91" are 91 in the talkgroup lists
static const char *pkSearchText(const char *t) {
  while (*t == ' ') t++;
  if ((pkKind == PK_TGR || pkKind == PK_X2D) && !strncasecmp(t, "tg", 2) && (t[2] == ' ' || isdigit((unsigned char)t[2]))) {
    t += 2;
    while (*t == ' ') t++;
  }
  return t;
}
// DMR: search without a list: not on BrandMeister, or a number while the download failed
static bool pkNoList(const char *text) {
  return pkKind == PK_X2D && (!x2dListOk() || (!tgDirData() && pkDirFailed() && searchNumber(text)));
}

// The directory behind the open list, nullptr while it is not loaded (favourites need none)
static const void *pkDir() {
  if (pkListKind == PK_FOUND && pkNoList(pkSearchText(pkSearch[pkKind]))) return (const void *)&pkTyped;
  switch (pkKind) {
    case PK_DSTAR: return pkListKind ? (const void *)dstarDirData() : (const void *)&dstarFavoriteCount;
    case PK_M17:   return m17DirData();
    case PK_TGR:   return pkListKind ? (const void *)refDirData(tgrKind()) : (const void *)tgrLink();
    default:       return pkListKind ? (const void *)tgDirData() : (const void *)pkFavs;
  }
}

// Search: does entry i of the directory match? With a number, 1 = exactly it, 2 = begins with it, 3 = other
static int pkMatch(int i, const char *text, uint32_t number) {
  if (pkKind == PK_DSTAR) { const DStarReflector &r = dstarDirData()->entries[i]; return searchMatches(text, r.name, r.host) ? 3 : 0; }
  if (pkKind == PK_M17) { const M17Reflector &r = m17DirData()->entries[i]; return searchMatches(text, r.name, r.host) ? 3 : 0; }
  uint32_t tg = pkKind == PK_TGR ? refDirData(tgrKind())->entries[i].id : tgDirData()->entries[i].tg;
  char num[12];
  snprintf(num, sizeof(num), "%lu", (unsigned long)tg);
  if (!searchMatches(text, num, pkKind == PK_TGR ? refDirData(tgrKind())->entries[i].host : tgDirData()->entries[i].name)) return 0;
  return !number ? 3 : tg == number ? 1 : !strncmp(num, text, strlen(text)) ? 2 : 3;
}
static int pkDirCount() {
  switch (pkKind) {
    case PK_DSTAR: return dstarDirData()->count;
    case PK_M17:   return m17DirData()->count;
    case PK_TGR:   return refDirData(tgrKind())->count;
    default:       return tgDirData()->count;
  }
}

static void pkBuildFound() {                   // the list of PK_FOUND: the number itself first
  const char *text = pkSearchText(pkSearch[pkKind]);
  uint32_t number = searchNumber(text);
  bool exact = false;
  pkTyped = 0;
  if (!pkIdxReady()) return;
  if (!pkNoList(text))
    for (int pass = number ? 1 : 3; pass <= 3; pass++)
      for (int i = 0, n = pkDirCount(); i < n && pkCount < PK_LIST_CAP; i++)
        if (pkMatch(i, text, number) == pass) { pkIdx[pkCount++] = (uint16_t)i; if (pass == 1) exact = true; }
  if (pkKind != PK_X2D || exact || !dmrFavValidTg(number)) return;
  if (pkCount == PK_LIST_CAP) pkCount--;       // not in the list: the first row links the typed number
  memmove(pkIdx + 1, pkIdx, pkCount * sizeof(pkIdx[0]));
  pkCount++;
  pkTyped = number;
}

static void pkBuildList() {
  pkFor = pkDir();
  pkCount = 0;
  if (!pkFor) return;
  if (pkListKind == PK_FOUND) { pkBuildFound(); return; }
  switch (pkKind) {
    case PK_DSTAR:
      if (pkListKind == 0) { pkCount = dstarFavoriteCount; return; }
      if (!pkIdxReady()) return;
      for (int i = 0, n = dstarDirData()->count; i < n && pkCount < PK_LIST_CAP; i++)
        if (dstarDirData()->entries[i].proto == (pkListKind == 1 ? DSP_DCS : DSP_DEXTRA)) pkIdx[pkCount++] = (uint16_t)i;
      return;
    case PK_M17: pkCount = m17DirData()->count; return;
    case PK_TGR:
      pkCount = pkListKind ? refDirData(tgrKind())->count : tgrLink()->favCount;
      return;
    default:
      if (pkListKind == 0) { pkCount = dmrFavsList(pkFavs); return; }
      if (!pkIdxReady()) return;
      for (int i = 0, n = tgDirData()->count; i < n && pkCount < PK_LIST_CAP; i++)
        if (tgDirInGroup(tgDirData()->entries[i].tg, pkGroupKey)) pkIdx[pkCount++] = (uint16_t)i;
      return;
  }
}

static String pkGroupName(const TgGroup &gr) {
  if (gr.key == TGDIR_WORLDWIDE) return "Worldwide";
  if (gr.key == TGDIR_OTHER) return "Other";
  const char *n = tgDirCountryName(gr.key);
  return n ? String(n) : String(gr.key);
}

static bool pkUsesIdx() { return pkListKind == PK_FOUND || ((pkKind == PK_DSTAR || pkKind == PK_X2D) && pkListKind); }
static int pkAt(int i) { return pkUsesIdx() ? pkIdx[i] : i; }          // row i: its entry in the directory
static bool pkIsTyped(int i) { return pkListKind == PK_FOUND && pkTyped && i == 0; }

// Row i of the open list: its text, whether it is the linked one, and what a push does
static String pkRow(int i, bool &green) {
  green = false;
  switch (pkKind) {
    case PK_DSTAR: {
      if (pkListKind == 0) {
        const char *f = dstarFavorites[i];
        green = dstarLinked() && !strncmp(f, dstarSettings.reflName, 6) && f[6] == dstarSettings.reflModule;
        return String(f).substring(0, 6) + " " + f[6];
      }
      const DStarReflector &r = dstarDirData()->entries[pkIdx[i]];
      green = dstarLinked() && !strncmp(r.name, dstarSettings.reflName, 6);
      return String(r.name) + "  " + r.host;
    }
    case PK_M17: {
      const M17Reflector &r = m17DirData()->entries[pkAt(i)];
      green = m17Linked() && !strcmp(r.name, m17Settings.reflName);
      return String(r.name) + "  " + r.host;
    }
    case PK_TGR: {
      TgReflLink *l = tgrLink();
      uint32_t tg = pkListKind ? refDirData(tgrKind())->entries[pkAt(i)].id : l->favs[i];
      const TgReflector *r = refDirFind(tgrKind(), tg);
      green = tg == l->s.reflId && l->linked();
      return String(l->isFavorite(tg) ? "* " : "  ") + "TG " + String(tg) + "  " + (r ? r->host : "");
    }
    default: {
      if (pkListKind == 0) {
        green = pkFavs[i].tg == x2dTg();
        return "TG " + String(pkFavs[i].tg) + "  " + pkFavs[i].name;
      }
      if (pkIsTyped(i)) return String(pkAddStatic ? "Add TG " : "Link TG ") + String(pkTyped);
      const TgEntry &e = tgDirData()->entries[pkIdx[i]];
      green = e.tg == x2dTg();
      return "TG " + String(e.tg) + "  " + e.name;
    }
  }
}

static void pkOpenList(int kind) {
  pkListKind = kind;
  pkBuildList();
  pkListSel = 0;
  if (kind != PK_FOUND) for (int i = 0; i < pkCount; i++) { bool g; pkRow(i, g); if (g) { pkListSel = i; break; } }
  pkView = PV_LIST;
}

static void pkSearchOpen() {                   // the keyboard, with the last text of this kind
  strlcpy(kbName, pkSearch[pkKind], sizeof(kbName));
  kbNameLen = strlen(kbName);
  kbSel = 0; kbMode = 0; kbTarget = 4;
  searchInputMs = millis();
  pkListKind = PK_FOUND;
  pkView = PV_SEARCH;
}

// How many match what is typed now (-1 = the list is not there yet). typed: the number OK can link although it is not in the list
static int pkSearchCount(uint32_t &typed) {
  static const void *forDir = nullptr;
  static char forText[sizeof(ysfSearch)];
  static uint8_t forKind = 255;
  static int found = 0;
  static bool exact = false;
  String t = kbName;
  t.trim();
  const char *text = pkSearchText(t.c_str());
  uint32_t number = searchNumber(text);
  typed = 0;
  bool noList = pkNoList(text);
  const void *d = nullptr;
  if (!noList) {
    switch (pkKind) {
      case PK_DSTAR: d = dstarDirData(); break;
      case PK_M17:   d = m17DirData(); break;
      case PK_TGR:   d = refDirData(tgrKind()); break;
      default:       d = tgDirData(); break;
    }
    if (!d) return -1;
    if (d != forDir || forKind != pkKind || strcmp(forText, text)) {
      forDir = d; forKind = pkKind;
      strlcpy(forText, text, sizeof(forText));
      found = 0; exact = false;
      for (int i = 0, n = pkDirCount(); i < n; i++) { int m = pkMatch(i, text, number); if (m) found++; if (m == 1) exact = true; }
    }
  }
  if (pkKind == PK_X2D && (noList || !exact) && dmrFavValidTg(number)) typed = number;
  return noList ? 0 : found;
}

static String pkSearchLine() {                 // the line above the keyboard
  String t = kbName;
  t.trim();
  if (!*pkSearchText(t.c_str()))
    return pkKind == PK_TGR ? "Part of the talkgroup number or server"
         : pkKind != PK_X2D ? "Part of the name, number or server"
         : x2dListOk() ? "Talkgroup number, or part of the name" : "No list on this network: type the number";
  uint32_t typed;
  int n = pkSearchCount(typed);
  String link = String(pkAddStatic ? "add TG " : "link TG ") + String(typed);
  if (n < 0) return pkDirFailed() ? "List download failed" : "Loading the list...";
  if (typed) return n ? String(n) + " found, OK = show, or " + link : (x2dListOk() ? "Not in the list, OK = " : "OK = ") + link;
  if (n > PK_LIST_CAP) return String(n) + " found, OK = the first " + String(PK_LIST_CAP) + " (or type more)";
  if (n) return String(n) + " found, OK = show";
  return pkKind == PK_X2D && searchNumber(pkSearchText(t.c_str())) ? "This number cannot be linked"
       : pkKind == PK_X2D && !x2dListOk() ? "Only a number: there is no list here" : "Nothing found";
}

// Opened from the menu item of the active mode
static void pkOpen(uint8_t kind) {
  pkKind = kind;
  pkAddStatic = false;
  pkChooseSel = 0;
  pkGroupSel = 0;
  pkFor = nullptr;
  pkView = PV_CHOOSER;
  pkDirRequest();
}

static void pkLinked(const char *title, const String &what) {
  tftNotify(title, what.c_str(), "linking...", 2500);
  mode = ScreenMode::Normal;
}

static void drawPickPage() {
  if (pkView == PV_SEARCH && (pkKind != PK_TGR || tgrLink())) { drawWifiKeys(); return; }
  g->fillScreen(C_BG);
  const char *title = pkKind == PK_DSTAR ? "D-STAR" : pkKind == PK_M17 ? "M17" : pkKind == PK_TGR ? tgrName() : x2dName();
  if (pkKind == PK_TGR && !tgrLink()) { drawHeader(title); centerText("Mode not active", 70, 1, C_MUTED); flush(); return; }
  switch (pkView) {
    case PV_GROUPS: {                                  // C4FM / NXDN > DMR: Worldwide, the countries, Other
      drawHeader(pkAddStatic ? String("ADD TG") : x2dTg() ? "TG " + String(x2dTg()) : String(title));
      const TgDirData *d = tgDirData();
      if (!d) { listMessage(pkDirStateText()); break; }
      int s = pkAddStatic ? 1 : 0;                     // Static talkgroups has no first page: Search is the first row here
      int n = d->groupCount + s;
      int first = listFirst(pkGroupSel, n);
      String rows[PICK_ROWS];
      for (int i = 0; i < PICK_ROWS && first + i < n; i++) {
        int k = first + i - s;
        rows[i] = k < 0 ? String("Search") : pkGroupName(d->groups[k]) + "  (" + String(d->groups[k].count) + ")";
      }
      drawListRows(rows, first, n, pkGroupSel, nullptr);
      listFooter(pkGroupSel < n ? rows[pkGroupSel - first] : String(""), "Push=select  Hold=back");
      break;
    }
    case PV_LIST: {
      String head = pkListKind == PK_FOUND ? String("FOUND")
                  : pkKind == PK_DSTAR ? String(pkListKind == 0 ? "FAVS" : pkListKind == 1 ? "XLX / DCS" : "XRF")
                  : pkKind == PK_M17 ? "M17 REFS"
                  : pkKind == PK_TGR ? String(tgrName()) + (pkListKind ? " TGS" : " FAVS")
                  : pkAddStatic ? "ADD TG" : pkListKind ? "DMR TGS" : "DMR FAVS";
      drawHeader(head);
      if (!pkDir()) { listMessage(pkDirStateText()); break; }
      if (pkDir() != pkFor || !pkUsesIdx()) pkBuildList();
      if (!pkCount) { listMessage(pkListKind == 0 && pkKind != PK_M17 ? "No favourites yet" : "Nothing here"); break; }
      if (pkListSel >= pkCount) pkListSel = pkCount - 1;
      String rows[PICK_ROWS];
      bool green[PICK_ROWS];
      int first = listFirst(pkListSel, pkCount);
      for (int i = 0; i < PICK_ROWS && first + i < pkCount; i++) rows[i] = pkRow(first + i, green[i]);
      drawListRows(rows, first, pkCount, pkListSel, green);
      bool linksNow = (pkKind == PK_DSTAR && pkListKind == 0) || pkKind == PK_TGR || pkKind == PK_X2D;
      listFooter(rows[pkListSel - first], String(pkListSel + 1) + "/" + String(pkCount) + (pkAddStatic ? "   Push=add static  Hold=back" : linksNow ? "   Push=link  Hold=back" : "   Push=select  Hold=back"));
      break;
    }
    case PV_MODULE: {                                  // D-Star / M17: turn picks the module, push links
      drawHeader("MODULE");
      String big = String(pkPickName) + " " + pkPickModule;
      printFit(big, (g->width() - (int16_t)big.length() * 18) / 2, 60, 3, RGB565_WHITE, 12);
      centerText("Turn=module  Push=link  Hold=back", g->height() - 24, 1, C_DIM);
      break;
    }
    default: {                                         // chooser: link state, then the choices
      drawHeader(title);
      String state;
      bool linked;
      String items[CHOOSER_MAX];
      bool fav = false, haveRefl = false;
      if (pkKind == PK_DSTAR) {
        haveRefl = dstarSettings.reflName[0];
        linked = dstarLinked();
        state = haveRefl ? dstarLinkedName() + "  -  " + dstarLinkStateName(dstarLinkState()) : String("No reflector linked");
        fav = haveRefl && dstarIsFavorite(dstarSettings.reflName, dstarSettings.reflModule);
        items[0] = String("Favourites (") + String(dstarFavoriteCount) + ")";
        items[1] = "XLX / DCS"; items[2] = "XRF";
        items[3] = "Search"; items[4] = fav ? "Remove from favourites" : "Add to favourites"; items[5] = "Unlink";
      } else if (pkKind == PK_M17) {
        haveRefl = m17Settings.reflName[0];
        linked = m17Linked();
        state = haveRefl ? m17LinkedName() + "  -  " + m17LinkStateName(m17LinkState()) : String("No reflector linked");
        items[0] = "Reflector list"; items[1] = "Search"; items[2] = "Parrot test"; items[3] = "Unlink";
      } else if (pkKind == PK_X2D) {
        uint32_t tg = x2dTg();
        String net = dmrFavsNet();
        haveRefl = tg && net.length();
        linked = tg;
        state = !tg ? String("No talkgroup linked") : "TG " + String(tg) + (net.length() ? "  -  " + net : String(""));
        items[0] = String("Favourites (") + String(dmrFavsList(pkFavs)) + ")"; items[1] = "All talkgroups"; items[2] = "Search";
        items[3] = !tg ? String("Add to favourites")
                       : (dmrFavsHas(tg) ? "Remove fav TG " : "Add fav TG ") + String(tg);
      } else {
        TgReflLink *l = tgrLink();
        haveRefl = l->s.reflId;
        linked = l->linked();
        state = haveRefl ? String("TG ") + String(l->s.reflId) + (linked ? "  -  linked" : "  -  linking") : String("No talkgroup linked");
        fav = haveRefl && l->isFavorite(l->s.reflId);
        items[0] = String("Favourites (") + String(l->favCount) + ")"; items[1] = "All talkgroups";
        items[2] = "Search"; items[3] = fav ? "Remove from favourites" : "Add to favourites"; items[4] = "Unlink";
      }
      int n = pkChoices();
      bool off[CHOOSER_MAX] = {};
      bool unlinkLast = pkKind != PK_X2D;              // the last choice is Unlink (not for DMR talkgroups)
      for (int i = 0; i < n; i++) {
        bool favRow = (pkKind == PK_DSTAR && i == 4) || (pkKind != PK_DSTAR && pkKind != PK_M17 && i == 3);
        off[i] = ((favRow || (unlinkLast && i == n - 1)) && !haveRefl) || (pkKind == PK_M17 && i == 2 && !linked) ||
                 (pkKind == PK_X2D && i == 1 && !x2dListOk());
      }
      const WheelIcon star = {258, WC_FAV, 0, nullptr}, list = {199, WC_TG, 0, nullptr}, cross = {121, WC_RED, 0, nullptr}, find = {207, WC_TG, 0, nullptr};
      WheelIcon icons[CHOOSER_MAX] = {star, list, find, wheelFavIcon(fav), cross, cross};      // P25 / NXDN
      if (pkKind == PK_DSTAR) { icons[1] = {0, WC_TG, 0, "XLX"}; icons[2] = {0, WC_TG, 0, "XRF"}; icons[3] = find; icons[4] = wheelFavIcon(fav); }
      else if (pkKind == PK_M17) { icons[0] = list; icons[1] = find; icons[2] = {277, WC_TG, 0, nullptr}; icons[3] = cross; }   // loudspeaker
      else if (pkKind == PK_X2D) icons[3] = wheelFavIcon(x2dTg() && dmrFavsHas(x2dTg()));
      drawChooser(state, linked, items, off, n, pkChooseSel, unlinkLast, icons,
                  pkKind == PK_X2D && pkChooseSel == 1 ? "The list is only there on BrandMeister"
                  : pkKind == PK_X2D || pkKind == PK_TGR ? "Link a talkgroup first" : "Link a reflector first");
      break;
    }
  }
  flush();
}

// Knob on a picker. Returns true when it goes back to the menu.
static bool pickInput(uint8_t ev) {
  bool back = ev == EV_PUSH_LONG;
  if (pkKind == PK_TGR && !tgrLink()) return true;     // the mode changed meanwhile
  switch (pkView) {
    case PV_SEARCH:
      searchInputMs = millis();
      if (back) {                                        // Static on a network without a list came straight here
        if (pkAddStatic && !x2dListOk()) return true;
        pkView = pkAddStatic ? PV_GROUPS : PV_CHOOSER;
        return false;
      }
      if (kbInput(ev)) {                                 // OK
        String t = kbName;
        t.trim();
        uint32_t typed;
        if (!*pkSearchText(t.c_str()) || (pkSearchCount(typed) == 0 && !typed)) return false;   // the line above the keys says why
        strlcpy(pkSearch[pkKind], t.c_str(), sizeof(pkSearch[0]));
        pkOpenList(PK_FOUND);
      }
      return false;
    case PV_GROUPS: {
      if (back) { if (pkAddStatic) return true; pkView = PV_CHOOSER; return false; }
      const TgDirData *d = tgDirData();
      if (!d) { if (ev == EV_PUSH && pkDirFailed()) tgDirRequest(); return false; }
      int s = pkAddStatic ? 1 : 0;                       // the row Search
      if (ev == EV_RIGHT) pkGroupSel = ysfMove(pkGroupSel, d->groupCount + s, 1);
      else if (ev == EV_LEFT) pkGroupSel = ysfMove(pkGroupSel, d->groupCount + s, -1);
      else if (ev == EV_PUSH && pkGroupSel < s) pkSearchOpen();
      else if (ev == EV_PUSH && pkGroupSel - s < d->groupCount) { pkGroupKey = d->groups[pkGroupSel - s].key; pkOpenList(1); }
      return false;
    }
    case PV_LIST: {
      if (back) {
        if (pkListKind == PK_FOUND) pkSearchOpen();      // change the text
        else pkView = pkKind == PK_X2D && pkListKind ? PV_GROUPS : PV_CHOOSER;
        return false;
      }
      if (!pkDir()) { if (ev == EV_PUSH && pkDirFailed()) pkDirRequest(); return false; }
      if (pkDir() != pkFor || !pkUsesIdx()) pkBuildList();
      if (ev == EV_RIGHT) pkListSel = ysfMove(pkListSel, pkCount, 1);
      else if (ev == EV_LEFT) pkListSel = ysfMove(pkListSel, pkCount, -1);
      else if (ev == EV_PUSH && pkListSel < pkCount) {
        int i = pkListSel;
        switch (pkKind) {
          case PK_DSTAR:
            if (pkListKind == 0) {                     // a favourite has its module: link it
              const char *f = dstarFavorites[i];
              char name[7];
              strlcpy(name, f, sizeof(name));
              if (dstarRequestLink(name, f[6])) {
                addLogMessage(String("[TFT Task] D-Star link ") + name + " " + f[6] + " from the menu");
                pkLinked("D-STAR", String(name) + " " + f[6]);
              }
            } else {
              strlcpy(pkPickName, dstarDirData()->entries[pkIdx[i]].name, sizeof(pkPickName));
              pkPickModule = dstarSettings.reflModule >= 'A' && dstarSettings.reflModule <= 'Z' ? dstarSettings.reflModule : 'C';
              pkView = PV_MODULE;
            }
            break;
          case PK_M17:
            strlcpy(pkPickName, m17DirData()->entries[pkAt(i)].name, sizeof(pkPickName));
            pkPickModule = m17Settings.reflModule >= 'A' && m17Settings.reflModule <= 'Z' ? m17Settings.reflModule : 'A';
            pkView = PV_MODULE;
            break;
          case PK_TGR: {
            TgReflLink *l = tgrLink();
            uint32_t tg = pkListKind ? refDirData(tgrKind())->entries[pkAt(i)].id : l->favs[i];
            const TgReflector *r = refDirFind(tgrKind(), tg);
            if (!r) { tftNotify(tgrName(), "Not in the reflector list", String(tg).c_str(), 2000); break; }
            l->requestLink(r->id, r->host, r->port);
            addLogMessage(String("[TFT Task] ") + tgrName() + " link TG " + String(tg) + " from the menu");
            pkLinked(tgrName(), "TG " + String(tg));
            break;
          }
          default: {
            uint32_t tg = pkIsTyped(i) ? pkTyped : pkListKind ? tgDirData()->entries[pkIdx[i]].tg : pkFavs[i].tg;
            if (pkAddStatic) {                         // from Static talkgroups: add it as a static one, back there
              bmApiRequest(BMOP_ADD, tg, stSlot());
              addLogMessage("[TFT Task] Add static TG " + String(tg) + " on TS" + String(stSlot()) + " from the list");
              mode = ScreenMode::Static;
              break;
            }
            bool ok = true;
            if (mmdvmActiveMode == MMDVM_MODE_DMR) {
              dmrRequestLinkTg(tg);                    // a short key-up to it on TS2, as Link TG
              addLogMessage("[TFT Task] DMR link TG " + String(tg) + " from the menu");
            } else {
              ok = mmdvmActiveMode == MMDVM_MODE_NXDN2DMR ? nxdn2dmrSetTg(tg, "device menu") : ysf2dmrSetTg(tg, "device menu");
            }
            if (ok) pkLinked(x2dName(), "TG " + String(tg));
            else tftNotify(x2dName(), "Not a valid talkgroup", String(tg).c_str(), 2000);
            break;
          }
        }
      }
      return false;
    }
    case PV_MODULE:
      if (back) { pkView = PV_LIST; return false; }
      if (ev == EV_RIGHT) pkPickModule = pkPickModule >= 'Z' ? 'A' : pkPickModule + 1;
      else if (ev == EV_LEFT) pkPickModule = pkPickModule <= 'A' ? 'Z' : pkPickModule - 1;
      else if (ev == EV_PUSH) {
        bool ok;
        if (pkKind == PK_DSTAR) {
          ok = dstarRequestLink(pkPickName, pkPickModule);
        } else {
          const M17Reflector *r = m17DirFind(pkPickName);
          ok = m17RequestLink(pkPickName, pkPickModule, r ? r->host : "", r ? r->port : 0);
        }
        if (ok) {
          addLogMessage(String("[TFT Task] ") + (pkKind == PK_DSTAR ? "D-Star" : "M17") + " link " + pkPickName + " " +
                        pkPickModule + " from the menu");
          pkLinked(pkKind == PK_DSTAR ? "D-STAR" : "M17", String(pkPickName) + " " + pkPickModule);
        }
      }
      return false;
    default: {
      if (back) return true;
      int n = pkChoices();
      if (ev == EV_RIGHT) { pkChooseSel = (pkChooseSel + 1) % (n + 1); wheelTurn(1); }
      else if (ev == EV_LEFT) { pkChooseSel = (pkChooseSel + n) % (n + 1); wheelTurn(-1); }
      else if (ev == EV_PUSH) {
        if (pkChooseSel >= n) return true;               // Back
        pkDirRequest();
        if (pkKind == PK_DSTAR) {
          switch (pkChooseSel) {
            case 0: case 1: case 2: pkOpenList(pkChooseSel); break;
            case 3: pkSearchOpen(); break;
            case 4: if (dstarSettings.reflName[0]) dstarToggleFavorite(dstarSettings.reflName, dstarSettings.reflModule); break;
            default: if (dstarSettings.reflName[0]) dstarRequestUnlink(); break;
          }
        } else if (pkKind == PK_M17) {
          switch (pkChooseSel) {
            case 0: pkOpenList(0); break;
            case 1: pkSearchOpen(); break;
            case 2: if (m17Linked() && m17RequestParrot()) tftNotify("M17", "Parrot test", "listen for the echo", 2500); break;
            default: if (m17Settings.reflName[0]) m17RequestUnlink(); break;
          }
        } else if (pkKind == PK_X2D) {
          uint32_t tg = x2dTg();
          switch (pkChooseSel) {
            case 0: pkOpenList(0); break;
            case 1: if (x2dListOk()) pkView = PV_GROUPS; break;
            case 2: pkSearchOpen(); break;
            default:
              if (!tg || !dmrFavsNet().length()) break;
              if (dmrFavsHas(tg)) { dmrFavsRemove(tg); break; }
              DmrFavResult r = dmrFavsAdd(tg, "");
              if (r != DFR_ADDED) tftNotify("FAVOURITES", dmrFavsResultText(r), "", 2500);
              break;
          }
        } else {
          TgReflLink *l = tgrLink();
          switch (pkChooseSel) {
            case 0: pkOpenList(0); break;
            case 1: pkOpenList(1); break;
            case 2: pkSearchOpen(); break;
            case 3: if (l->s.reflId) l->toggleFavorite(l->s.reflId); break;
            default: if (l->s.reflId) l->requestUnlink(); break;
          }
        }
      }
      return false;
    }
  }
}

static bool tgrLinkActive() { return tgrLink() != nullptr; }
static String menuTgrLabel() {
  TgReflLink *l = tgrLink();
  if (!l) return "Talkgroups";
  return l->s.reflId ? String(tgrName()) + " TG: " + String(l->s.reflId) : String(tgrName()) + " talkgroups";
}
static String menuX2dLabel() {
  if (mmdvmActiveMode == MMDVM_MODE_DMR) return "DMR talkgroups";   // "Disconnect TG <n>" shows the linked one
  return x2dTg() ? String(x2dName()) + ": TG " + String(x2dTg()) : String(x2dName()) + " TG";
}
// ---- Static talkgroups on BrandMeister / TGIF (system_bmapi.cpp, the DMR page's Manager card) ---------
// From fernandofatech's CE fork (his static talkgroups screen: idea, layout and flow), all credit to him.
// DMR on BrandMeister or TGIF with an API key saved: the static talkgroups of this hotspot; the first row
// makes the linked talkgroup static, push on a static asks, then removes it. The calls run in the web
// server task (bmApiRequest(), processBmApi()); this screen shows bmApiSnapshot().
// Slot: a simplex hotspot is a DMO device for BrandMeister, whose statics live on slot 0 (tested: TS2
// statics are stored but not used); duplex and TGIF use TS2.
static BmApiState *stSnap = nullptr;               // PSRAM, refreshed at every drawing
static int stSel = 0;
static bool stConfirm = false;
static BmTgSlot stPick = {0, 0};

static bool staticActive() {
  if (mmdvmActiveMode != MMDVM_MODE_DMR || !modeDmrEnabled) return false;
  uint8_t net = bmApiNet();
  return net != BMNET_OTHER && !dmrXlxActive() && bmApiKeySet(net);
}
static const char *stNet() { return bmApiNet() == BMNET_TGIF ? "TGIF" : "BM"; }
static uint8_t stSlot() { extern uint32_t dmrRxFreq, dmrTxFreq; return bmApiNet() == BMNET_BM && dmrRxFreq == dmrTxFreq ? 0 : 2; }
static const char *stTgName(uint32_t tg) { return bmApiNet() == BMNET_BM ? tgDirName(tg) : ""; }   // TGIF numbers differ

static const BmApiState *stState() {
  if (!stSnap) {
    stSnap = (BmApiState *)ps_malloc(sizeof(BmApiState));
    if (!stSnap) stSnap = (BmApiState *)malloc(sizeof(BmApiState));
    if (!stSnap) return nullptr;
  }
  bmApiSnapshot(stSnap);
  return stSnap;
}

// The linked talkgroup (TS2), when it is not static yet: the first row offers to make it static
static uint32_t stCandidate(const BmApiState *s) {
  uint32_t tg = dmrLinkedTg[2];
  if (!tg || !s->fetched || (tg >= 4000 && tg <= 5000)) return 0;
  for (int i = 0; i < s->staticCount; i++) if (s->statics[i].tg == tg) return 0;
  return tg;
}

static String stErrText(const BmApiState *s) {
  switch (s->err) {
    case BME_NO_KEY:     return "No API key (DMR web page)";
    case BME_AUTH:       return "API key rejected (401)";
    case BME_FORBIDDEN:  return "Key not allowed for this ID (403)";
    case BME_NOT_FOUND:  return "The network does not know this ID";
    case BME_OFFLINE:    return "Hotspot offline on TGIF (409)";
    case BME_REJECTED:   return "Not accepted (TG, slot or limit)";
    case BME_RATE:       return "Too many requests, try later";
    case BME_NO_NETWORK: return "No internet connection";
    case BME_CONNECT:
    case BME_CLOCK:      return "API not reachable, try later";
    default:             return "API error " + String(s->http);
  }
}

static void staticOpen() {
  stSel = 0;
  stConfirm = false;
  if (bmApiNet() == BMNET_BM) tgDirRequest();      // names (cached on flash)
  bmApiRequest(BMOP_LIST);
}

static void drawStaticPage() {
  g->fillScreen(C_BG);
  drawHeader("STATIC");
  const BmApiState *s = stState();
  if (!s) { flush(); return; }
  if (stConfirm) {
    centerText("TG " + String(stPick.tg) + "  TS" + String(stPick.slot), 44, 2, C_ORANGE);
    const char *name = stTgName(stPick.tg);
    if (*name) centerText(name, 72, strlen(name) <= 26 ? 2 : 1, C_MUTED);
    centerText("Remove from static?", 106, 2, RGB565_WHITE);
    centerText("Push=remove  Hold=cancel", g->height() - 11, 1, C_DIM);
    flush();
    return;
  }
  if (!s->fetched) {
    if (s->busy) listMessage("Asking the network...", C_ORANGE);
    else if (s->err != BME_NONE) { listMessage(stErrText(s), C_ORANGE); centerText("Push=try again  Hold=back", g->height() - 11, 1, C_DIM); }
    flush();
    return;
  }
  uint32_t cand = stCandidate(s);
  int listRow = 1, extra = listRow + (cand ? 1 : 0), rows = s->staticCount + extra + 1;   // the last one is Back
  if (stSel >= rows) stSel = max(0, rows - 1);
  if (!s->staticCount) centerText("No static talkgroups", LIST_Y0 + rows * LIST_ROW_H + 8, 2, C_MUTED);
  bool simplexBm = stSlot() == 0;
  String text[PICK_ROWS];
  bool green[PICK_ROWS];
  int first = listFirst(stSel, rows), shown = min(PICK_ROWS, rows - first);
  for (int i = 0; i < shown; i++) {
    int r = first + i;
    green[i] = false;
    if (r == rows - 1) { text[i] = "Back"; continue; }
    if (r < listRow) { text[i] = String(x2dListOk() ? "+ Add from list (TS" : "+ Add by number (TS") + String(stSlot()) + ")"; continue; }
    if (r < extra) { text[i] = "+ Make TG " + String(cand) + " static"; green[i] = true; continue; }
    const BmTgSlot &t = s->statics[r - extra];
    const char *name = stTgName(t.tg);
    text[i] = "TG " + String(t.tg) + "  TS" + String(t.slot) + (*name ? String("  ") + name : String(""));
    if (simplexBm && t.slot != 0) text[i] += "  (not used)";
    green[i] = t.tg == dmrLinkedTg[2];
  }
  drawListRows(text, first, rows, stSel, green);
  String status;
  uint16_t sc = C_DIM;
  if (s->busy) { status = "Asking the network..."; sc = C_ORANGE; }
  else if (s->err != BME_NONE) { status = stErrText(s); sc = C_ORANGE; }
  else if (s->lastOp != BMOP_LIST && s->doneMs && millis() - s->doneMs < 5000) { status = "Done"; sc = C_GREEN; }
  if (status.length()) centerText(status, g->height() - 11, 1, sc);
  else listFooter(rows ? text[stSel - first] : String(""),
                  stSel == rows - 1 ? "Push=back" : stSel < listRow ? "Push=choose  Hold=back" : stSel < extra ? "Push=make static  Hold=back" : "Push=remove  Hold=back");
  flush();
}

// Knob on the static talkgroups screen. Returns true when it goes back to the menu.
static bool staticInput(uint8_t ev) {
  bool back = ev == EV_PUSH_LONG;
  if (stConfirm) {
    if (back) { stConfirm = false; return false; }
    if (ev == EV_PUSH) {
      bmApiRequest(BMOP_DEL, stPick.tg, stPick.slot);
      addLogMessage("[TFT Task] Remove static TG " + String(stPick.tg) + " TS" + String(stPick.slot) + " (" + stNet() + ")");
      stConfirm = false;
    }
    return false;
  }
  if (back) return true;
  const BmApiState *s = stState();
  if (!s || s->busy) return false;
  if (!s->fetched) { if (ev == EV_PUSH) bmApiRequest(BMOP_LIST); return false; }   // try again
  uint32_t cand = stCandidate(s);
  int listRow = 1, extra = listRow + (cand ? 1 : 0), rows = s->staticCount + extra + 1;
  if (ev == EV_RIGHT) stSel = (stSel + 1) % rows;
  else if (ev == EV_LEFT) stSel = (stSel + rows - 1) % rows;
  else if (ev == EV_PUSH) {
    if (stSel >= rows - 1) return true;                // Back
    if (stSel < listRow) {                             // Search, or the BrandMeister list: country, then talkgroup
      pkOpen(PK_X2D);
      pkView = PV_GROUPS;
      pkAddStatic = true;
      if (!x2dListOk()) pkSearchOpen();                // TGIF: no list, type the number
      mode = ScreenMode::Pick;
    } else if (stSel < extra) {
      bmApiRequest(BMOP_ADD, cand, stSlot());
      addLogMessage("[TFT Task] Make TG " + String(cand) + " static on TS" + String(stSlot()) + " (" + stNet() + ")");
    } else {
      stPick = s->statics[stSel - extra];
      stConfirm = true;
    }
  }
  return false;
}

static_assert((int)PK_DSTAR_ == (int)PK_DSTAR && (int)PK_M17_ == (int)PK_M17 && (int)PK_TGR_ == (int)PK_TGR &&
              (int)PK_X2D_ == (int)PK_X2D, "PK_*_ must match PickKind");

// Scan results, join result and slot-switch result. Returns true when the page should be redrawn.
static bool wifiTick() {
  bool redraw = wifiPollScan();
  if (wifiView == WV_TRYING) {
    WifiTryState st = wifiTryState();
    if (st == WIFI_TRY_OK) {                           // connected: now ask where to save it
      wifiTryClear();
      memset(kbText, 0, sizeof(kbText)); kbLen = 0;      // the WiFi task holds the password now
      slotOpen(kbSsid);
      redraw = true;
    } else if (st == WIFI_TRY_FAILED) {
      wifiTryClear();
      if (tryWasOpen) { wifiView = WV_SCAN; } else { kbOpen(kbSsid); tryFailed = true; }   // typed password kept
      redraw = true;
    }
  }
  if (wifiConnecting >= 0) {
    WifiSwitchState st = wifiSwitchState();
    if (st == WIFI_SWITCH_OK || st == WIFI_SWITCH_FAILED || millis() - wifiConnectMs > 30000) {
      wifiSwitchFailed = st != WIFI_SWITCH_OK;
      if (st == WIFI_SWITCH_OK) { wifiNote = "Connected: " + WiFi.SSID(); wifiNoteUntil = millis() + 2500; }
      wifiSwitchClear();
      wifiConnecting = -1;
      redraw = true;
    }
  }
  // the keyboard cursor blinks and the "connecting" dots move: redraw these views often
  static unsigned long lastAnim = 0;
  if ((wifiView == WV_KEYS || wifiView == WV_TRYING) && millis() - lastAnim > 250) { lastAnim = millis(); redraw = true; }
  return redraw;
}
static QueueHandle_t inputQueue = nullptr;

void tftInputEvent(const char *key) {                  // web interface: "left", "right", "push"
  uint8_t ev = !strcmp(key, "left") ? EV_LEFT : !strcmp(key, "right") ? EV_RIGHT : !strcmp(key, "push") ? EV_PUSH : 0;
  if (ev && inputQueue) xQueueSend(inputQueue, &ev, 0);
}

// Rotary encoder (commercial TFT board: A = GPIO 2, B = GPIO 1, push = GPIO 0 = button 1).
// Quadrature decoding in an interrupt with a state table (ignores contact bounce: invalid
// transitions count 0). One detent = a full cycle of 4 transitions, ending in the rest state 11.
extern int encoderAPin, encoderBPin;                   // settings (board preset), -1 = none
static const int ENCODER_STEPS_PER_DETENT = 4;
static volatile uint8_t encState = 0;
static volatile int8_t  encAcc = 0;
// In RAM, and the pins read straight from the GPIO register: the interrupt must also work while the
// flash cache is off (OTA update, settings being saved), when nothing in flash can be read.
DRAM_ATTR static const int8_t ENC_TABLE[16] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};
DRAM_ATTR static int encPinA = -1, encPinB = -1;

static inline int IRAM_ATTR gpioLevel(int pin) {
  return pin < 32 ? (REG_READ(GPIO_IN_REG) >> pin) & 1 : (REG_READ(GPIO_IN1_REG) >> (pin - 32)) & 1;
}

static void IRAM_ATTR encoderIsr() {
  uint8_t ab = (gpioLevel(encPinA) << 1) | gpioLevel(encPinB);
  encState = ((encState << 2) | ab) & 0x0F;
  encAcc += ENC_TABLE[encState];
  if (ab == 0x03 && (encAcc >= ENCODER_STEPS_PER_DETENT - 1 || encAcc <= -(ENCODER_STEPS_PER_DETENT - 1))) {
    uint8_t ev = encAcc > 0 ? EV_RIGHT : EV_LEFT;
    encAcc = 0;
    BaseType_t woken = pdFALSE;
    if (inputQueue) xQueueSendFromISR(inputQueue, &ev, &woken);
    if (woken) portYIELD_FROM_ISR();
  } else if (ab == 0x03) {
    encAcc = 0;                                        // back at rest without a full detent: noise
  }
}

static void encoderBegin() {
  if (encoderAPin < 0 || encoderBPin < 0) return;
  encPinA = encoderAPin;
  encPinB = encoderBPin;
  pinMode(encoderAPin, INPUT_PULLUP);
  pinMode(encoderBPin, INPUT_PULLUP);
  encState = (digitalRead(encoderAPin) << 1) | digitalRead(encoderBPin);
  attachInterrupt(digitalPinToInterrupt(encoderAPin), encoderIsr, CHANGE);
  attachInterrupt(digitalPinToInterrupt(encoderBPin), encoderIsr, CHANGE);
  addLogMessage("[TFT Task] Rotary encoder on GPIO " + String(encoderAPin) + "/" + String(encoderBPin));
}

static void tftTask(void *) {
  addLogMessage("[TFT Task] Started (" + String(BOARD.name) + ")");

  // Display power. The commercial 1.9" TFT hotspot uses this GPIO (15) as modem wakeup instead
  // (preset in Modem Settings): then the modem owns the pin and the display is powered anyway.
  extern int mmdvmWakeupPin;
  if (BOARD.tftPowerPin >= 0 && mmdvmWakeupPin == BOARD.tftPowerPin) {
    addLogMessage("[TFT Task] GPIO " + String(BOARD.tftPowerPin) + " is the modem wakeup: display power pin not used");
  } else if (BOARD.tftPowerPin >= 0) {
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
  extern bool tftFlip;                          // setting: panel mounted the other way (commercial board)
  appliedFlip = tftFlip;
  panel = new Arduino_ST7789(bus, BOARD.tftRstPin, (BOARD.tftRotation + (tftFlip ? 2 : 0)) % 4, true /* IPS */,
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
    brightnessStep = lastOnStep = min<int>(tftBrightness, 2);   // saved level (see rememberBrightness)
    applyBacklight();
  }
  addLogMessage("[TFT Task] Display ready " + String(panel->width()) + "x" + String(panel->height()));

  bootScreenWithRecovery();
  lastUserActivity = millis();
  inputQueue = xQueueCreate(16, sizeof(uint8_t));
  encoderBegin();

  unsigned long lastDraw = 0;
  unsigned long lastActivity = 0;
  unsigned long lastButtonMs = 0;               // 0 = no button pressed yet (automatic mode)
  const unsigned long MANUAL_HOLD_MS = 15000;   // manual mode lasts 15 s after the last button press
  bool wasManual = false;
  bool activityShown = false;
  drawPage();
  for (;;) {
    extern bool tftFlip;
    if (tftFlip != appliedFlip && panel) {            // "Rotate 180°" changed (web / modem preset): apply live
      appliedFlip = tftFlip;
      panel->setRotation((BOARD.tftRotation + (appliedFlip ? 2 : 0)) % 4);
      addLogMessage(String("[TFT Task] Screen rotated ") + (appliedFlip ? "180°" : "back to normal"));
      lastDraw = 0;
    }
    int req = requestedStep;
    if (req >= 0) {                                   // brightness / power from the web interface
      requestedStep = -1;
      screenOffByMenu = false;
      wakeScreen();
      brightnessStep = req;
      if (BRIGHTNESS_STEPS[brightnessStep] != 0) lastOnStep = brightnessStep;
      applyBacklight();
      addLogMessage("[TFT Task] Backlight " + String(BRIGHTNESS_STEPS[brightnessStep]) + " (web)");
      rememberBrightness();
      lastDraw = 0;
    }
    // UniversalMesh 112 alarm: wake the screen at full brightness while it shows, then back to the
    // brightness from before (unless it was changed meanwhile)
    static bool alarmBoosted = false, alarmSavedOff = false;
    static int alarmSavedStep = 0;
    if (alarmFresh) {
      alarmFresh = false;
      if (!alarmBoosted) { alarmSavedStep = brightnessStep; alarmSavedOff = screenOffByMenu; alarmBoosted = true; }
      screenOffByMenu = false;
      wakeScreen();
      brightnessStep = 0;
      applyBacklight();
      lastDraw = 0;
    }
    if (alarmBoosted && !alarmShowing()) {
      alarmBoosted = false;
      if (brightnessStep == 0) {                       // not changed meanwhile (web / button)
        brightnessStep = alarmSavedStep;
        screenOffByMenu = alarmSavedOff;
        if (screenOffByMenu) setBacklight(0); else applyBacklight();
      }
      lastDraw = 0;
    }

    // Buttons become events too: button 1 short = push, long = push-long, button 2 = right
    int b1 = pollButton(button1);
    int b2 = pollButton(button2);
    uint8_t bev = 0;
    if (b1 == 1) bev = EV_PUSH;
    else if (b1 == 2) bev = EV_PUSH_LONG;
    if (bev && inputQueue) xQueueSend(inputQueue, &bev, 0);
    if (b2 == 1 && inputQueue) { bev = EV_RIGHT; xQueueSend(inputQueue, &bev, 0); }

    uint8_t ev;
    while (inputQueue && xQueueReceive(inputQueue, &ev, 0) == pdTRUE) {
      if (screenOffByMenu) {                           // "Screen off": any input switches it on, nothing else
        screenOffByMenu = false;
        brightnessStep = lastOnStep;
        applyBacklight();
        lastUserActivity = millis();
        lastDraw = 0;
        continue;
      }
      if (wakeScreen()) { lastDraw = 0; continue; }   // asleep: the first input only wakes the screen

      if (alarmShowing()) {                            // 112 alarm on screen: a push closes it, nothing else
        if (ev == EV_PUSH || ev == EV_PUSH_LONG) {
          alarmActive = false;
          addLogMessage("[TFT Task] 112 alarm closed by a push");
        }
        lastDraw = 0;
        continue;
      }

      if (firmwareReadyMessageActive && espFirmwareReadyToFlash) {   // "Firmware ready" on screen (web or menu)
        if (ev == EV_PUSH) fwRebootNow();
        if (ev == EV_PUSH_LONG) {                      // later: it still installs on the next reboot
          firmwareReadyMessageActive = false;
          deviceFwClear();
          addLogMessage("[OTA] Reboot postponed - the new firmware installs on the next reboot");
        }
        lastButtonMs = millis();
        lastDraw = 0;
        continue;
      }

      if (mode == ScreenMode::Menu) {                 // navigating the menu list
        menuBuild();
        if (ev != EV_PUSH) restartArmedMs = 0;          // turning away cancels "push again to restart"
        switch (ev) {
          case EV_RIGHT: menuIndex = (menuIndex + 1) % menuCount; wheelTurn(1); break;
          case EV_LEFT:  menuIndex = (menuIndex + menuCount - 1) % menuCount; wheelTurn(-1); break;
          case EV_PUSH:
            wheelTurnMs = 0;
            if (menuItems[menuIndex] != MI_RESTART && menuItems[menuIndex] != MI_OFF) restartArmedMs = 0;
            switch ((MenuItem)menuItems[menuIndex]) {
              case MG_TG: case MG_RADIO: case MG_NET: case MG_SETTINGS: case MG_SYSTEM:
                menuOpen(menuItems[menuIndex]);
                break;
              case MI_SYSTEM: mode = ScreenMode::System; break;
              case MI_BATTERY: mode = ScreenMode::Battery; batSel = 0; break;
              case MI_MODE:                              // active voice mode, switched without a reboot
                mode = ScreenMode::Mode;
                modeBuild();
                modeSel = 0;
                for (int i = 0; i < modeChoiceCount; i++) if (modeChoices[i] == mmdvmActiveMode) modeSel = i;
                break;
              case MI_LINK_HEARD:                        // link the talkgroup just heard (a short key-up)
                dmrRequestLinkTg(heardTg);
                addLogMessage("[TFT Task] Link TG " + String(heardTg) + " (heard) from the menu");
                tftNotify("DMR", ("TG " + String(heardTg)).c_str(), "linking...", 2500);
                mode = ScreenMode::Normal;
                break;
              case MI_DSTAR:  mode = ScreenMode::Pick; pkOpen(PK_DSTAR_); break;
              case MI_M17:    mode = ScreenMode::Pick; pkOpen(PK_M17_); break;
              case MI_TGREFL: mode = ScreenMode::Pick; pkOpen(PK_TGR_); break;
              case MI_X2D:    mode = ScreenMode::Pick; pkOpen(PK_X2D_); break;
              case MI_STATIC: mode = ScreenMode::Static; staticOpen(); break;
              case MI_YSF:                               // YSF reflectors: favourites, by country, all
                mode = ScreenMode::Ysf;
                ysfView = YV_CHOOSER;
                ysfChooseSel = 0;
                ysfDirRequest();
                break;
              case MI_POWER: {                            // cycles in place, stays in the menu
                extern void saveSettings();
                powerMode = (powerMode + 1) % 3;
                saveSettings();
                addLogMessage(String("[TFT Task] Power profile: ") + powerModeName(powerMode));
                break;
              }
              case MI_BRIGHT:                            // full -> mid -> dim, cycles in place
                brightnessStep = (lastOnStep + 1) % 3;
                lastOnStep = brightnessStep;
                applyBacklight();
                addLogMessage("[TFT Task] Backlight " + String(BRIGHTNESS_STEPS[brightnessStep]) + " (menu)");
                rememberBrightness();
                break;
              case MI_BATSAVER: {                        // on battery, Full shows as Mid; cycles in place
                extern void saveSettings();
                tftBatterySaver = !tftBatterySaver;
                saveSettings();
                applyBacklight();
                addLogMessage(String("[TFT Task] Battery saver ") + (tftBatterySaver ? "on" : "off") + " (menu)");
                break;
              }
              case MI_TIMEOUT: {                         // never, 1, 5, 10, 30 min; cycles in place
                extern void saveSettings();
                static const uint8_t T[] = {1, 5, 10, 30};
                uint8_t next = 0;
                for (uint8_t t : T) if (!next && t > tftScreenTimeoutMin) next = t;
                tftScreenTimeoutMin = next;
                saveSettings();
                addLogMessage("[TFT Task] Screen timeout " + (next ? String(next) + " min" : String("off")) + " (menu)");
                break;
              }
              case MI_QUIET: mode = ScreenMode::Quiet; qhOpen(); break;
              case MI_BANDS:                             // on / off, as on the web page
                if (!bandsSet(!bandsOn())) tftNotify("CONDITIONS", "Could not be saved", "", 2500);
                break;
              case MI_TZONE: mode = ScreenMode::TimeZone; tzOpen(); break;
              case MI_CALLSCR: {                         // map / big text; cycles in place
                extern void saveSettings();
                tftBigCall = !tftBigCall;
                saveSettings();
                addLogMessage(String("[TFT Task] Call screen: ") + (tftBigCall ? "big text" : "map") + " (menu)");
                break;
              }
              case MI_STYLE: {                           // wheel / simple list; cycles in place
                extern void saveSettings();
                tftMenuWheel = !tftMenuWheel;
                saveSettings();
                addLogMessage(String("[TFT Task] Menu style: ") + (tftMenuWheel ? "wheel" : "simple") + " (menu)");
                break;
              }
              case MI_SCREEN_OFF:                        // the "off" brightness step: calls do not wake it,
                mode = ScreenMode::Normal;               // the next turn or push of the knob does (as in CE)
                brightnessStep = (int)sizeof(BRIGHTNESS_STEPS) - 1;
                setBacklight(0);
                screenOffByMenu = true;
                addLogMessage("[TFT Task] Screen off from the menu (turn or push the knob to wake)");
                break;
              case MI_ROTATE: {                          // same setting as the web page; the loop applies it
                extern bool tftFlip;
                extern void saveSettings();
                tftFlip = !tftFlip;
                saveSettings();
                break;
              }
              case MI_RADIO:  mode = ScreenMode::RadioSetup; break;
              case MI_FREQ:   mode = ScreenMode::Freq; freqOpen(); break;
              case MI_CCODE:  mode = ScreenMode::RadioVal; rvOpen(false); break;
              case MI_RFPOWER: mode = ScreenMode::RadioVal; rvOpen(true); break;
              case MI_CALIB:  mode = ScreenMode::Calib; calibOpen(); break;
              case MI_TXLEVEL: mode = ScreenMode::TxLevel; txlOpen(); break;
              case MI_SNAP:   mode = ScreenMode::Snap; snapOpen(); break;
              case MI_LOGO:   mode = ScreenMode::Logo; logoOpen(); break;
              case MI_UNLINK:                            // an action: stays in the menu, label says "sent"
                if (modeDmrEnabled) {
                  dmrRequestUnlink();
                  unlinkSentMs = millis();
                  addLogMessage("[TFT Task] Disconnect talkgroups (4000) from the menu");
                }
                break;
              case MI_WIFI:
                mode = ScreenMode::Wifi;
                wifiOpenPage();
                break;
              case MI_PHONE: mode = ScreenMode::Phone; phoneOpen(); break;
              case MI_QR:   mode = ScreenMode::Qr; break;
              case MI_FIRMWARE:
                mode = ScreenMode::Firmware;
                fwConfirm = false;
                deviceFwClear();
                requestRemoteFirmwareCheck(false, 5UL * 60UL * 1000UL);   // reuse a result up to 5 min old
                break;
              case MI_CWID:                              // an action, not a screen
                cwidTestRequested = true;
                addLogMessage("[TFT Task] CW ID triggered from the menu");
                mode = ScreenMode::Normal;
                break;
              case MI_RESTART:                           // first push arms, the second restarts
                if (!restartArmed()) { restartArmedMs = millis(); break; }
                addLogMessage("[System] Restart requested from the device menu");
                drawMessageScreen("SYSTEM", "Restarting...", "");
                delay(800);
                ESP.restart();
                break;
              case MI_OFF:                               // the same: push twice
                if (!restartArmed()) { restartArmedMs = millis(); break; }
                switchOff();
                break;
              case MI_ABOUT: mode = ScreenMode::About; break;
              case MI_MESH:  mode = ScreenMode::Mesh; meshOpen(); break;
              case MI_PAGER: mode = ScreenMode::Pager; pagerOpen(); break;
              case MI_WATCH: if (wlOpen()) mode = ScreenMode::Watch; break;
              case MI_SERVICES: mode = ScreenMode::Services; svOpen(); break;
              case MI_BACK:  if (!menuUp()) mode = ScreenMode::Normal; break;
              default: break;
            }
            break;
          case EV_PUSH_LONG: wheelTurnMs = 0; if (!menuUp()) mode = ScreenMode::Normal; break;   // hold: one page back, then close
        }
        lastButtonMs = millis();
        lastDraw = 0;
        continue;
      }
      if (mode == ScreenMode::Phone) {                 // Set up with phone: turn = next code, push = menu
        int r = phoneInput(ev);
        if (r) mode = r == 2 ? ScreenMode::Normal : ScreenMode::Menu;
        lastButtonMs = millis();
        lastDraw = 0;
        continue;
      }
      if (mode == ScreenMode::Static) {                // Static talkgroups (BrandMeister / TGIF)
        if (staticInput(ev)) mode = ScreenMode::Menu;
        lastButtonMs = millis();
        lastDraw = 0;
        continue;
      }
      if (mode == ScreenMode::Mesh) {                  // UniversalMesh: inbox / message / mesh info
        if (meshInput(ev)) mode = ScreenMode::Menu;
        lastButtonMs = millis();
        lastDraw = 0;
        continue;
      }
      if (mode == ScreenMode::Quiet) {                 // Quiet hours
        if (quietInput(ev)) mode = ScreenMode::Menu;
        lastButtonMs = millis();
        lastDraw = 0;
        continue;
      }
      if (mode == ScreenMode::Watch) {                 // Watch list
        if (watchInput(ev)) mode = ScreenMode::Menu;
        lastButtonMs = millis();
        lastDraw = 0;
        continue;
      }
      if (mode == ScreenMode::Pager) {                 // Pager: send a page, received, sent
        if (pagerInput(ev)) mode = ScreenMode::Menu;
        lastButtonMs = millis();
        lastDraw = 0;
        continue;
      }
      if (mode == ScreenMode::Services) {              // DAPNET, Telegram, MQTT, WireGuard, UniversalMesh
        if (svInput(ev)) mode = ScreenMode::Menu;
        lastButtonMs = millis();
        lastDraw = 0;
        continue;
      }
      if (mode == ScreenMode::Logo) {                  // Boot logo: turn = preview, push twice = set, hold = back
        if (logoInput(ev)) { logoClose(); mode = ScreenMode::Menu; }
        lastButtonMs = millis();
        lastDraw = 0;
        continue;
      }
      if (mode == ScreenMode::Snap) {                  // Snapshots: turn = choose, push = load or delete, "Save this setup", hold = back
        if (snapInput(ev)) mode = ScreenMode::Menu;
        lastButtonMs = millis();
        lastDraw = 0;
        continue;
      }
      if (mode == ScreenMode::Calib) {                 // Calibrate: turn = offset, push = save, hold = cancel
        calLastInputMs = millis();
        if (ev == EV_RIGHT || ev == EV_LEFT) calibTurn(ev == EV_RIGHT ? 1 : -1);
        else if (ev == EV_PUSH || ev == EV_PUSH_LONG) { calibClose(ev == EV_PUSH); mode = ScreenMode::Menu; }
        lastButtonMs = millis();
        lastDraw = 0;
        continue;
      }
      if (mode == ScreenMode::Freq || mode == ScreenMode::RadioVal) {   // Frequency / colour code, RF power: hold = back
        if (mode == ScreenMode::Freq ? freqInput(ev) : rvInput(ev)) mode = ScreenMode::Menu;
        lastButtonMs = millis();
        lastDraw = 0;
        continue;
      }
      if (mode == ScreenMode::TimeZone) {              // Time zone: push = use it (stays here), hold = back
        if (tzInput(ev)) mode = ScreenMode::Menu;
        lastButtonMs = millis();
        lastDraw = 0;
        continue;
      }
      if (mode == ScreenMode::TxLevel) {               // TX level: turn = change, push = apply (stays here), hold = back
        if (txlInput(ev)) mode = ScreenMode::Menu;
        lastButtonMs = millis();
        lastDraw = 0;
        continue;
      }
      if (mode == ScreenMode::Pick) {                  // D-Star / M17 / P25 / NXDN / DMR talkgroup pickers
        if (pickInput(ev) && mode == ScreenMode::Pick) mode = pkAddStatic ? ScreenMode::Static : ScreenMode::Menu;
        lastButtonMs = millis();
        lastDraw = 0;
        continue;
      }
      if (mode == ScreenMode::Mode || mode == ScreenMode::Ysf) {   // Mode / YSF reflectors: hold goes back
        if (mode == ScreenMode::Mode ? modeInput(ev) : ysfInput(ev)) mode = ScreenMode::Menu;
        lastButtonMs = millis();
        lastDraw = 0;
        continue;
      }
      if (mode == ScreenMode::Battery) {               // Battery: choose full / reset, hold = back
        float f, raw; int left;
        bool running = tftBatteryCalState(f, raw, left) == TFT_BATCAL_RUNNING;
        if (ev == EV_PUSH_LONG) mode = ScreenMode::Menu;
        else if (!running && (ev == EV_RIGHT || ev == EV_LEFT)) batSel = (batSel + (ev == EV_RIGHT ? 1 : 2)) % 3;
        else if (!running && ev == EV_PUSH && BOARD.hasBattery) {
          if (batSel == 0) tftBatteryCalStart(); else if (batSel == 1) tftBatteryCalReset(); else mode = ScreenMode::Menu;
        }
        lastButtonMs = millis();
        lastDraw = 0;
        continue;
      }
      if (mode == ScreenMode::Wifi) {                  // Wi-Fi: saved list / search / keyboard / joining
        if (wifiInput(ev)) mode = ScreenMode::Menu;    // hold on the saved list: back to the menu
        lastButtonMs = millis();
        lastDraw = 0;
        continue;
      }
      if (mode == ScreenMode::Firmware) {              // Firmware update: check / confirm / install
        RemoteFirmwareInfo r = getRemoteFirmwareInfo();
        DeviceFwState st = deviceFwState();
        bool busy = st == DeviceFwState::Pending || st == DeviceFwState::Running || espFirmwareUpdateActive;
        if (ev == EV_PUSH_LONG) {
          if (fwConfirm) fwConfirm = false;            // hold on the question = cancel
          else if (!busy) { mode = ScreenMode::Menu; deviceFwClear(); }
        } else if (ev == EV_PUSH && !busy) {
          if (fwConfirm) {
            fwConfirm = false;
            deviceFwClear();
            requestDeviceFirmwareUpdate();
            addLogMessage("[TFT Task] Firmware update started from the menu: " + r.latestVersion);
          } else if (espFirmwareReadyToFlash) {
            fwRebootNow();
          } else if (r.checked && !r.running && !fwLatestKnown(r)) {
            requestRemoteFirmwareCheck(true);          // GitHub did not answer: ask again
          } else if (fwLatestKnown(r)) {
            fwConfirm = true;
          }
        }
        lastButtonMs = millis();
        lastDraw = 0;
        continue;
      }
      if (mode == ScreenMode::System || mode == ScreenMode::RadioSetup ||
          mode == ScreenMode::Qr || mode == ScreenMode::About) {   // viewing a menu destination
        mode = (ev == EV_PUSH_LONG) ? ScreenMode::Normal : ScreenMode::Menu;  // hold = straight back, else back to the list
        lastButtonMs = millis();
        lastDraw = 0;
        continue;
      }

      switch (ev) {
        case EV_PUSH:                                  // brightness full → mid → dim → off
          brightnessStep = (brightnessStep + 1) % (int)sizeof(BRIGHTNESS_STEPS);
          if (BRIGHTNESS_STEPS[brightnessStep] != 0) lastOnStep = brightnessStep;
          applyBacklight();
          addLogMessage("[TFT Task] Backlight " + String(BRIGHTNESS_STEPS[brightnessStep]));
          rememberBrightness();
          break;
        case EV_PUSH_LONG:                             // hold: open the menu
          mode = ScreenMode::Menu;
          menuOpen(MG_HOME);                           // always starts on the first page, first item
          wheelTurnMs = 0;
          restartArmedMs = 0;
          addLogMessage("[TFT Task] Menu opened");
          break;
        case EV_RIGHT:                                 // next screen (manual mode for 15 s)
          pageTurn(1);
          break;
        case EV_LEFT:                                  // previous screen
          pageTurn(-1);
          break;
      }
      lastButtonMs = millis();
      lastDraw = 0;
    }

    // Manual mode: after a button press the chosen screen stays, also during calls, until
    // MANUAL_HOLD_MS without buttons. Then automatic again: back to the main screen, and calls /
    // pages take over the screen. System messages (updates, reboot) always take over.
    // A download from the Firmware update screen takes longer than MANUAL_HOLD_MS: stay on that
    // screen until it is done, so a failure is still shown afterwards.
    if (mode == ScreenMode::Firmware &&
        (deviceFwState() == DeviceFwState::Pending || deviceFwState() == DeviceFwState::Running))
      lastButtonMs = millis();
    // Wi-Fi: typing a password with the knob takes a while - stay on the keyboard / joining screen
    // for up to 3 minutes without input (like the CE fork), not just MANUAL_HOLD_MS
    if (mode == ScreenMode::Wifi) {
      if (wifiTick()) lastDraw = 0;
      if (wifiView >= WV_KEYS && millis() - wifiLastInputMs < 180000UL) lastButtonMs = millis();
    }
    // Set up with phone: the codes stay on screen while the setup AP runs; redraw each second (phone
    // joined, minutes left)
    if (mode == ScreenMode::Phone) {
      static unsigned long phoneRefresh = 0;
      if (wifiSetupApOn()) lastButtonMs = millis();
      if (millis() - phoneRefresh > 1000) { phoneRefresh = millis(); lastDraw = 0; }
    }
    // Static talkgroups: redraw while the network answers (and the "Done" after it)
    if (mode == ScreenMode::Static) {
      static unsigned long stRefresh = 0;
      if (bmApiBusy()) lastButtonMs = millis();
      if (millis() - stRefresh > 500) { stRefresh = millis(); lastDraw = 0; }
    }
    // UniversalMesh: reading takes a while - stay up to a minute without input; redraw each second
    // (new messages, mesh counters)
    if (mode == ScreenMode::Mesh) {
      static unsigned long meshRefresh = 0;
      if (millis() - meshLastInputMs < 60000UL) lastButtonMs = millis();
      if (millis() - meshRefresh > 1000) { meshRefresh = millis(); lastDraw = 0; }
    }
    // Pager: typing, and a page that waits for a call to end, take a while - stay up to 3 minutes without
    // input, on the other pages 1 minute. POCSAG switched off on the web page: leave it
    if (mode == ScreenMode::Pager) {
      static unsigned long pagerRefresh = 0;
      bool slow = pagerView == PGV_NUMKEYS || pagerView == PGV_TEXTKEYS || pagerView == PGV_CONFIRM;
      if (!modePocsagEnabled) { mode = ScreenMode::Menu; lastDraw = 0; }
      if (millis() - pagerInputMs < (slow ? 180000UL : 60000UL)) lastButtonMs = millis();
      if (millis() - pagerRefresh > 500) { pagerRefresh = millis(); lastDraw = 0; }
    }
    // Quiet hours: choosing a time takes a while
    if (mode == ScreenMode::Quiet && millis() - qhInputMs < 60000UL) lastButtonMs = millis();
    // Watch list: new callers, and the blinking cursor while typing
    if (mode == ScreenMode::Watch) {
      static unsigned long watchRefresh = 0;
      if (millis() - wlInputMs < (wlView == WLV_KEYS ? 180000UL : 60000UL)) lastButtonMs = millis();
      if (millis() - watchRefresh > 500) { watchRefresh = millis(); lastDraw = 0; }
    }
    // Services: the state changes by itself (connecting, test message)
    if (mode == ScreenMode::Services) {
      static unsigned long svRefresh = 0;
      if (millis() - svInputMs < 60000UL) lastButtonMs = millis();
      if (millis() - svRefresh > 500) { svRefresh = millis(); lastDraw = 0; }
    }
    // Boot logo: stay while the pack downloads (can take a minute), redraw its progress
    if (mode == ScreenMode::Logo) {
      static unsigned long logoRefresh = 0;
      if (logoDownloading) lastButtonMs = millis();
      if (millis() - logoRefresh > 500) { logoRefresh = millis(); if (logoPoll()) lastDraw = 0; }
    }
    // Calibrate: keying up and listening takes a while - stay on the screen for up to 3 minutes without
    // input (as in the CE fork), redraw the live BER; walked away: leave it with the old offsets
    if (mode == ScreenMode::Calib) {
      static unsigned long calRefresh = 0;
      if (millis() - calLastInputMs < 180000UL) lastButtonMs = millis();
      if (calibPoll() || millis() - calRefresh > 300) { calRefresh = millis(); lastDraw = 0; }
    }
    // Snapshot name: typing takes a while
    if (mode == ScreenMode::Snap && snapNaming) {
      static unsigned long snapRefresh = 0;
      if (millis() - snapInputMs < 180000UL) lastButtonMs = millis();
      if (millis() - snapRefresh > 500) { snapRefresh = millis(); lastDraw = 0; }   // blinking cursor
    }
    if ((mode == ScreenMode::Ysf && ysfView == YV_SEARCH) || (mode == ScreenMode::Pick && pkView == PV_SEARCH)) {   // search: the same
      static unsigned long searchRefresh = 0;
      if (millis() - searchInputMs < 180000UL) lastButtonMs = millis();
      if (millis() - searchRefresh > 500) { searchRefresh = millis(); lastDraw = 0; }
    }
    // Frequency, colour code, power: the same
    if (mode == ScreenMode::Freq || mode == ScreenMode::RadioVal) {
      static unsigned long rfRefresh = 0;
      if (millis() - rfLastInputMs < 180000UL) lastButtonMs = millis();
      if (millis() - rfRefresh > 300) { rfRefresh = millis(); lastDraw = 0; }
    }
    // TX level: changing it and listening takes a while too; redraw for the modem's answer
    if (mode == ScreenMode::TxLevel) {
      static unsigned long txlRefresh = 0;
      if (millis() - txlLastInputMs < 180000UL) lastButtonMs = millis();
      if (millis() - txlRefresh > 300) { txlRefresh = millis(); lastDraw = 0; }
    }
    if (tftMenuWheel && wheelTurnMs &&                  // the wheel is sliding (only on the pages that have one)
        (mode == ScreenMode::Menu || mode == ScreenMode::Mode || (mode == ScreenMode::Ysf && ysfView == YV_CHOOSER) ||
         (mode == ScreenMode::Pick && pkView == PV_CHOOSER) ||
         (mode == ScreenMode::Mesh && (meshView == MV_TOP || meshView == MV_MSGMENU)) ||
         (mode == ScreenMode::Services && svView != SVV_INFO) ||
         (mode == ScreenMode::Pager && pagerView == PGV_TOP))) lastDraw = 0;
    if (mode == ScreenMode::Battery) {
      static unsigned long batRedraw = 0;
      float f, raw; int left;
      if (tftBatteryCalState(f, raw, left) == TFT_BATCAL_RUNNING) lastButtonMs = millis();
      if (millis() - batRedraw >= 1000) { batRedraw = millis(); lastDraw = 0; }
    }
    bool manual = lastButtonMs != 0 && millis() - lastButtonMs < MANUAL_HOLD_MS;
    if (wasManual && !manual) {
      // walked away after joining a network but before choosing its slot: save it in the suggested
      // slot with that slot's name, so it is not lost at the next reboot
      if (wifiJoinedPending() && wifiSaveJoined(wifiSlotFor(kbSsid), ""))
        addLogMessage(String("[TFT Task] ") + kbSsid + " saved in the suggested slot (no choice made)");
      wifiView = WV_SAVED;
      page = 0;
      if (mode == ScreenMode::Calib) calibClose(false);   // left alone: nothing changes
      if (mode == ScreenMode::Logo) logoClose();          // frees the preview
      mode = ScreenMode::Normal;   // don't leave the menu/System/About stuck on screen if walked away from
      lastDraw = 0;
    }
    wasManual = manual;

    // Activity is checked and redrawn ~8x per second (pulsing dot, duration, progress). This also
    // ends finished calls/pages, so it runs even when the backlight is off.
    if (millis() - lastActivity >= 120) {
      lastActivity = millis();
      pulsePhase = (pulsePhase + 1) % 6;
      bool shown;
      if (drawSystemMessageScreen()) {
        shown = true;
      } else if (!manual) {
        shown = drawNetReminder();                     // also over a call
        if (shown) expireActivity();
        else shown = drawVoiceActivityScreen(pulsePhase);
        if (!shown) shown = drawChatNotice();          // UniversalMesh Ch 1 message, after the call
      } else {
        expireActivity();
        shown = (page == 0 && getDmrCallInfo().active);   // live call page keeps animating
        if (shown) drawPage();
      }
      if (!shown && activityShown) lastDraw = 0;     // activity ended: back to the page at once
      activityShown = shown;
      // Calls / pages / system messages wake the screen; in the quiet hours only a 112 and an update do
      if (shown && (!quietHoursNow() || alarmShowing() || arduinoOtaUpdateActive || modemFirmwareUpdateActive || espFirmwareUpdateActive))
        wakeScreen();
    }
    batteryReport();
    if (backlightUsb != (int8_t)onUsb && !screenAsleep && !screenOffByMenu && brightnessStep == 0)
      applyBacklight();                              // battery saver: USB plugged in or out
    screenTimeoutCheck();
    brightnessSaveTick();
    if (snapshotRequested && !activityShown) lastDraw = 0;   // web wants a frame: draw now
    // idle page: once per second, faster while DMRD packets flow (so the data arrows light up)
    unsigned long pageInterval = (dataFlowing(dmrLastNetTxMs) || dataFlowing(dmrLastNetRxMs)) ? 150 : 1000;
    if (!activityShown && millis() - lastDraw > pageInterval) {
      drawPage();
      lastDraw = millis();
    }
    vTaskDelay(pdMS_TO_TICKS(20));
  }
}

const uint16_t *tftFramebuffer(int &width, int &height) {
  if (!canvas) return nullptr;
  width = canvas->width();
  height = canvas->height();
  if (!webSnapshot) {
    webSnapshot = (uint16_t *)heap_caps_malloc((size_t)width * height * 2, MALLOC_CAP_SPIRAM);
    if (!webSnapshot) return nullptr;
  }
  // Ask the TFT task for the next complete frame (it redraws within ~20-120 ms) and wait for it
  snapshotReady = false;
  snapshotRequested = true;
  for (int i = 0; i < 50 && !snapshotReady; i++) vTaskDelay(pdMS_TO_TICKS(10));
  if (!snapshotReady) {                       // e.g. backlight off (nothing is drawn)
    snapshotRequested = false;
    return nullptr;
  }
  return webSnapshot;
}

int tftGetBrightnessStep() {
  int req = requestedStep;
  return req >= 0 ? req : brightnessStep;
}

void tftSetBrightnessStep(int step) {
  if (step >= 0 && step < (int)sizeof(BRIGHTNESS_STEPS)) requestedStep = step;
}

void tftSetPower(bool on) {
  tftSetBrightnessStep(on ? lastOnStep : (int)sizeof(BRIGHTNESS_STEPS) - 1);
}

void initTftTask() {
  if (xTaskCreatePinnedToCore(tftTask, "TFT Task", 6144, nullptr, 1, nullptr, 1) != pdPASS)
    addLogMessage("[TFT] Task creation FAILED");
}

#endif // BOARD_HAS_TFT
