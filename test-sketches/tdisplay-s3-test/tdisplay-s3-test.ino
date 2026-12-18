// ESP32 MMDVM Hotspot - Copyright (c) 2025-2026 PD2EMC and PD8JO
// Amateur Radio Non-Commercial License, see LICENSE in the project root.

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
 * Pages change every 5 seconds (page 4: 15 s), or press button 14 for the next page.
 * Page 4 is a sample call screen with world map (based on André's mockup).
 */

#include <Arduino_GFX_Library.h>

// Types used by page 4 (defined here: Arduino generates function prototypes at the top of the sketch)
struct LonLat { float lon, lat; };
struct Shape { const LonLat *pts; int n; };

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

static const int PAGE_COUNT = 4;
static const unsigned long PAGE_MS = 5000;
static const unsigned long MAP_PAGE_MS = 15000;   // page 4 stays longer (screenshots)

// Page 4 draws into a PSRAM framebuffer (320x170x2 = 109 KB) and sends it in one go: no flicker
Arduino_Canvas *canvas = nullptr;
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

// ---------------------------------------------------------------------------------------------
// Page 4: call screen with world map (sample, based on André's mockup, adapted to 320x170).
// Continents are simple hand-drawn shapes for this sample; the firmware will use a real map
// (Natural Earth, public domain). Example data: own station PD2EMC Amsterdam, made-up caller.
// ---------------------------------------------------------------------------------------------


static const LonLat NORTH_AMERICA[] = {{-165,65},{-140,70},{-95,72},{-80,62},{-60,52},{-75,40},{-80,25},
  {-97,18},{-105,22},{-118,33},{-125,48},{-140,58},{-165,55}};
static const LonLat GREENLAND[] = {{-50,82},{-20,80},{-20,70},{-45,60},{-55,68}};
static const LonLat SOUTH_AMERICA[] = {{-80,10},{-60,10},{-35,-6},{-40,-22},{-58,-38},{-68,-55},{-73,-45},
  {-72,-18},{-81,-5}};
static const LonLat EURASIA[] = {{-10,36},{-10,44},{-5,48},{5,52},{10,58},{5,62},{15,70},{30,70},{60,70},
  {80,75},{110,77},{140,72},{170,68},{180,65},{160,58},{140,48},{130,42},{122,30},{110,20},{105,10},
  {100,13},{95,15},{90,22},{80,8},{75,20},{65,25},{57,25},{50,30},{35,36},{28,40},{20,38},{12,38},{0,38}};
static const LonLat AFRICA[] = {{-17,21},{-5,36},{10,37},{32,31},{43,12},{51,12},{40,-5},{35,-25},{20,-35},
  {12,-18},{9,4},{-8,5},{-17,14}};
static const LonLat INDONESIA[] = {{95,5},{120,2},{140,-2},{141,-9},{115,-9},{105,-6}};
static const LonLat AUSTRALIA[] = {{114,-22},{130,-12},{142,-11},{153,-26},{150,-37},{140,-38},{130,-32},
  {115,-34}};
static const LonLat JAPAN[] = {{130,31},{142,40},{142,45},{138,37}};
static const LonLat BRITAIN[] = {{-6,50},{2,51},{-2,58},{-6,57}};

static const Shape CONTINENTS[] = {
  {NORTH_AMERICA, sizeof(NORTH_AMERICA) / sizeof(LonLat)}, {GREENLAND, sizeof(GREENLAND) / sizeof(LonLat)},
  {SOUTH_AMERICA, sizeof(SOUTH_AMERICA) / sizeof(LonLat)}, {EURASIA, sizeof(EURASIA) / sizeof(LonLat)},
  {AFRICA, sizeof(AFRICA) / sizeof(LonLat)}, {INDONESIA, sizeof(INDONESIA) / sizeof(LonLat)},
  {AUSTRALIA, sizeof(AUSTRALIA) / sizeof(LonLat)}, {JAPAN, sizeof(JAPAN) / sizeof(LonLat)},
  {BRITAIN, sizeof(BRITAIN) / sizeof(LonLat)}};

// Map area (equirectangular, latitude 85 N .. 60 S)
static const int16_t MAP_X = 4, MAP_Y = 26, MAP_W = 188, MAP_H = 76;
static const float LAT_TOP = 85.0f, LAT_BOTTOM = -60.0f;

static const LonLat OWN_STATION = {4.90f, 52.37f};      // PD2EMC, Amsterdam (from hotspot lat/lon setting)
static const LonLat CALLER      = {151.21f, -33.87f};   // caller, centre of country/city (example)

// Colours (RGB565)
static const uint16_t C_BG     = RGB565(8, 20, 30);
static const uint16_t C_GRID   = RGB565(30, 55, 70);
static const uint16_t C_LAND   = RGB565(70, 120, 135);
static const uint16_t C_HEADER = RGB565(170, 30, 35);
static const uint16_t C_PANEL  = RGB565(18, 45, 60);
static const uint16_t C_GREEN  = RGB565(110, 230, 150);
static const uint16_t C_ORANGE = RGB565(255, 190, 60);
static const uint16_t C_MUTED  = RGB565(170, 185, 195);

static void project(const LonLat &p, float &x, float &y) {
  x = MAP_X + (p.lon + 180.0f) / 360.0f * MAP_W;
  y = MAP_Y + (LAT_TOP - p.lat) / (LAT_TOP - LAT_BOTTOM) * MAP_H;
}

// Scanline fill of a polygon given in lon/lat
static void fillShape(Arduino_GFX *g, const Shape &s, uint16_t colour) {
  float xs[64], ys[64];
  float minY = 1e9f, maxY = -1e9f;
  for (int i = 0; i < s.n; i++) {
    project(s.pts[i], xs[i], ys[i]);
    minY = min(minY, ys[i]);
    maxY = max(maxY, ys[i]);
  }
  for (int y = (int)minY; y <= (int)maxY; y++) {
    float cross[64];
    int c = 0;
    float yc = y + 0.5f;
    for (int i = 0, j = s.n - 1; i < s.n; j = i++) {
      if ((ys[i] <= yc && ys[j] > yc) || (ys[j] <= yc && ys[i] > yc))
        cross[c++] = xs[i] + (yc - ys[i]) / (ys[j] - ys[i]) * (xs[j] - xs[i]);
    }
    for (int a = 1; a < c; a++)                     // sort crossings (few points: insertion sort)
      for (int b = a; b > 0 && cross[b - 1] > cross[b]; b--) { float t = cross[b]; cross[b] = cross[b - 1]; cross[b - 1] = t; }
    for (int k = 0; k + 1 < c; k += 2)
      g->drawFastHLine((int16_t)cross[k], y, (int16_t)(cross[k + 1] - cross[k] + 1), colour);
  }
}

// Dashed great-circle arc between two points
static void drawGreatCircle(Arduino_GFX *g, const LonLat &a, const LonLat &b, uint16_t colour) {
  auto toVec = [](const LonLat &p, float v[3]) {
    float la = radians(p.lat), lo = radians(p.lon);
    v[0] = cosf(la) * cosf(lo); v[1] = cosf(la) * sinf(lo); v[2] = sinf(la);
  };
  float va[3], vb[3];
  toVec(a, va); toVec(b, vb);
  float dot = va[0] * vb[0] + va[1] * vb[1] + va[2] * vb[2];
  float omega = acosf(constrain(dot, -1.0f, 1.0f));
  if (omega < 1e-4f) return;
  const int STEPS = 60;
  float px = 0, py = 0;
  for (int i = 0; i <= STEPS; i++) {
    float t = (float)i / STEPS;
    float s1 = sinf((1 - t) * omega) / sinf(omega), s2 = sinf(t * omega) / sinf(omega);
    float v[3] = {s1 * va[0] + s2 * vb[0], s1 * va[1] + s2 * vb[1], s1 * va[2] + s2 * vb[2]};
    LonLat p = {degrees(atan2f(v[1], v[0])), degrees(asinf(constrain(v[2], -1.0f, 1.0f)))};
    float x, y;
    project(p, x, y);
    if (i > 0 && (i / 3) % 2 == 0 && fabsf(x - px) < MAP_W / 2)   // dashes; skip the date-line jump
      g->drawLine((int16_t)px, (int16_t)py, (int16_t)x, (int16_t)y, colour);
    px = x; py = y;
  }
}

static void drawMapCallScreen(int pulse) {
  Arduino_GFX *g = canvas ? (Arduino_GFX *)canvas : gfx;
  g->fillScreen(C_BG);

  // Top bar: own station, battery
  g->fillRect(0, 0, 320, 20, C_HEADER);
  g->setTextColor(RGB565_WHITE);
  g->setTextSize(2);
  g->setCursor(6, 3);
  g->print("PD2EMC AMSTERDAM");
  int pct = constrain((int)((batteryVolts() - 3.3f) / (4.2f - 3.3f) * 100), 0, 100);
  g->setTextSize(1);
  g->setTextColor(C_GREEN);
  g->setCursor(286, 7);
  g->printf("%3d%%", pct);

  // Map: grid + continents
  for (int lon = -180; lon <= 180; lon += 30) {
    float x, y; LonLat p = {(float)lon, 0}; project(p, x, y);
    g->drawFastVLine((int16_t)x, MAP_Y, MAP_H, C_GRID);
  }
  for (int lat = 60; lat >= -60; lat -= 30) {
    float x, y; LonLat p = {0, (float)lat}; project(p, x, y);
    g->drawFastHLine(MAP_X, (int16_t)y, MAP_W, C_GRID);
  }
  for (const Shape &s : CONTINENTS) fillShape(g, s, C_LAND);

  // Arc and dots
  drawGreatCircle(g, OWN_STATION, CALLER, C_ORANGE);
  float ox, oy, cx, cy;
  project(OWN_STATION, ox, oy);
  project(CALLER, cx, cy);
  g->fillCircle((int16_t)ox, (int16_t)oy, 3, C_GREEN);
  g->drawCircle((int16_t)cx, (int16_t)cy, 4 + pulse, RGB565(120, 90, 30));   // pulsing halo
  g->fillCircle((int16_t)cx, (int16_t)cy, 3, C_ORANGE);

  // Under the map: network, mode, talkgroup
  g->setTextSize(1);
  g->setTextColor(C_MUTED);
  g->setCursor(6, 110);
  g->print("BRANDMEISTER - DMR");
  g->setTextSize(2);
  g->setTextColor(C_ORANGE);
  g->setCursor(6, 126);
  g->print("TG 91 - RX");

  // Right: caller panel
  g->fillRoundRect(196, 26, 120, 124, 6, C_PANEL);
  g->setTextColor(C_GREEN);
  g->setTextSize(3);
  g->setCursor(202, 34);
  g->print("VK2ABC");
  g->setTextColor(RGB565_WHITE);
  g->setTextSize(2);
  g->setCursor(202, 66);
  g->print("Alfred");
  g->setTextSize(1);
  g->setTextColor(C_MUTED);
  g->setCursor(202, 92);
  g->print("Sydney");
  g->setCursor(202, 104);
  g->print("New South Wales");
  g->setCursor(202, 116);
  g->print("Australia");
  g->setTextColor(C_GREEN);
  g->setCursor(202, 136);
  g->print("0:12");

  // Footer
  g->setTextColor(C_MUTED);
  g->setCursor(42, 158);
  g->print("ESP32 MMDVM Hotspot - PD2EMC & PD8JO");

  if (canvas) canvas->flush();
}

static void showPage(int p) {
  page = p;
  pageStart = millis();
  switch (page) {
    case 0: drawColourBars(); break;
    case 1: drawFrameAndText(); break;
    case 2: drawCallScreen(); break;
    default: drawMapCallScreen(0); break;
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
    // Framebuffer for page 4 (malloc > 4 KB goes to PSRAM)
    canvas = new Arduino_Canvas(gfx->width(), gfx->height(), gfx);
    if (!canvas->begin(GFX_SKIP_OUTPUT_BEGIN)) {
      Serial.println("[TFT test] canvas FAILED, page 4 draws directly");
      delete canvas;
      canvas = nullptr;
    }
  }
  showPage(0);
}

void loop() {
  bool button2 = digitalRead(PIN_BUTTON_2) == LOW;
  if (button2 && !lastButton2) {
    showPage((page + 1) % PAGE_COUNT);
  } else if (millis() - pageStart > (page == 3 ? MAP_PAGE_MS : PAGE_MS)) {
    showPage((page + 1) % PAGE_COUNT);
  }

  // Page 4: pulsing caller dot (whole frame redrawn in the PSRAM buffer, then sent at once)
  static unsigned long lastPulse = 0;
  static int pulse = 0;
  if (page == 3 && millis() - lastPulse > 120) {
    lastPulse = millis();
    pulse = (pulse + 1) % 6;
    drawMapCallScreen(pulse);
  }
  lastButton2 = button2;

  // No footer on page 2 (frame test needs the bottom edge) and page 4 (has its own layout)
  static unsigned long lastFooter = 0;
  if (page != 1 && page != 3 && millis() - lastFooter > 200) {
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
