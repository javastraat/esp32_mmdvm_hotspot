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
 * tft_menu_wheel.h - the "Wheel" style of the TFT menu (Settings > Menu style)
 *
 * Three icons side by side: the selected one large in the middle, its neighbours smaller and dimmed.
 * Turning the knob slides them. Below: the name, one line that says what it does, a dot per item.
 * Only the drawing, no hotspot state: tft_display.cpp fills the items.
 *
 * Icons: Open Iconic (iconic.com/open, MIT license), as fonts in the U8g2 library; the mesh, the walkie-talkie,
 * the radio tower and the pager are drawn here.
 * A tile can have a short text instead of an icon (the modes).
 */

#ifndef TFT_MENU_WHEEL_H
#define TFT_MENU_WHEEL_H

#include <Arduino_GFX_Library.h>

struct WheelIcon {
  uint16_t icon;      // code in u8g2_font_open_iconic_all_*, or one of the WHEEL_ icons below
  uint16_t colour;    // of the tile, RGB565
  int      badge;     // number in a red circle, 0 = none
  const char *text;   // instead of the icon, nullptr = icon. "C4FM>DMR" = two lines with an arrow down between them
};
static const uint16_t WHEEL_MESH = 1;                             // the UniversalMesh icon, in its own colours
static const uint16_t WHEEL_HT = 2;                               // walkie-talkie
static const uint16_t WHEEL_TOWER = 3;                            // radio tower
static const uint16_t WHEEL_PAGER = 4;                            // pager

static const uint16_t WHEEL_BG = RGB565(8, 20, 30);              // = C_BG, C_MUTED, C_BAR of the other screens
static const uint16_t WHEEL_MUTED = RGB565(170, 185, 195);
static const uint16_t WHEEL_DOT = RGB565(80, 95, 105);

// a -> b, t = 0..1
static uint16_t wheelMix(uint16_t a, uint16_t b, float t) {
  int ar = a >> 11, ag = (a >> 5) & 63, ab = a & 31;
  int br = b >> 11, bg = (b >> 5) & 63, bb = b & 31;
  return (uint16_t)(((int)(ar + (br - ar) * t) << 11) | ((int)(ag + (bg - ag) * t) << 5) | (int)(ab + (bb - ab) * t));
}

// The UniversalMesh icon (as on its web page): five points, every one joined to every other, cyan on black.
// far = 0 in the middle .. 1 beside it (dimmed)
static void wheelMeshIcon(Arduino_GFX *g, int16_t cx, int16_t cy, int16_t is, uint16_t tile, float far) {
  static const int8_t P[5][2] = {{0, -21}, {-21, -2}, {21, -2}, {-15, 20}, {15, 20}};        // for 48 pixels
  const uint16_t point = wheelMix(RGB565(0, 200, 255), tile, 0.45f * far), line = wheelMix(RGB565(0, 135, 170), tile, 0.45f * far);
  int16_t x[5], y[5];
  for (int i = 0; i < 5; i++) { x[i] = cx + P[i][0] * is / 48; y[i] = cy + P[i][1] * is / 48; }
  for (int i = 0; i < 5; i++)
    for (int j = i + 1; j < 5; j++) {
      g->drawLine(x[i], y[i], x[j], y[j], line);
      if (is < 48) continue;
      g->drawLine(x[i] + 1, y[i], x[j] + 1, y[j], line);          // two pixels wide
      g->drawLine(x[i], y[i] + 1, x[j], y[j] + 1, line);
    }
  for (int i = 0; i < 5; i++) g->fillCircle(x[i], y[i], is >= 48 ? 5 : 3, point);
}

// Walkie-talkie. Made for 48 pixels, is = the size to draw it in
static void wheelHtIcon(Arduino_GFX *g, int16_t cx, int16_t cy, int16_t is, uint16_t tile, uint16_t ink) {
  auto at = [&](int n) { return (int16_t)lroundf(n * is / 48.0f); };
  auto box = [&](int x, int y, int w, int h, int r, uint16_t c) {
    int16_t bw = max(1, at(x + w) - at(x)), bh = max(1, at(y + h) - at(y));
    if (r) g->fillRoundRect(cx + at(x), cy + at(y), bw, bh, max((int16_t)1, at(r)), c);
    else   g->fillRect(cx + at(x), cy + at(y), bw, bh, c);
  };
  box(-11, -24, 5, 20, 2, ink);                                   // antenna
  box(4, -13, 6, 6, 1, ink);                                      // knob
  box(-13, -8, 26, 32, 4, ink);                                   // body
  box(-15, -2, 3, 9, 1, ink);                                     // PTT
  box(-9, -4, 18, 9, 1, tile);                                    // screen
  for (int i = 0; i < 3; i++) box(-9, 9 + i * 4, 18, 2, 0, tile); // speaker
}

// Radio tower: a mast with radio waves on both sides of its top
static void wheelTowerIcon(Arduino_GFX *g, int16_t cx, int16_t cy, int16_t is, uint16_t ink) {
  const float k = is / 48.0f;
  const bool big = is >= 48;
  const int TOP = -13, FOOT = 23, thick = big ? 3 : 2;
  auto line = [&](float x0, float y0, float x1, float y1, int w) {
    for (int i = 0; i < w; i++)
      g->drawLine(lroundf(cx + x0 * k) + i - w / 2, lroundf(cy + y0 * k), lroundf(cx + x1 * k) + i - w / 2, lroundf(cy + y1 * k), ink);
  };
  auto half = [&](float y) { return 1 + (y - TOP) * 11 / (FOOT - TOP); };   // from the middle to a leg at height y
  line(-1, TOP, -12, FOOT, thick);
  line(1, TOP, 12, FOOT, thick);
  static const int8_t BAR[] = {-2, 7, 15};
  for (int8_t b : BAR)
    for (int t = 0; t < thick - 1; t++)
      g->drawLine(cx - half(b) * k, cy + lroundf(b * k) + t, cx + half(b) * k, cy + lroundf(b * k) + t, ink);
  if (big) for (int i = 0; i < 2; i++) line(-half(BAR[i]), BAR[i], half(BAR[i + 1]), BAR[i + 1], thick - 1);
  const int16_t ty = cy + lroundf(TOP * k);
  g->fillCircle(cx, ty, big ? 4 : 3, ink);
  for (int r : {10, 17})
    for (float q = 0; q < thick; q += 0.5f)
      for (int a = -45; a <= 45; a++) {
        int16_t dx = lroundf((r * k + q) * cosf(a * 0.01745f)), dy = lroundf((r * k + q) * sinf(a * 0.01745f));
        g->drawPixel(cx + dx, ty + dy, ink);
        g->drawPixel(cx - dx, ty + dy, ink);
      }
}

// Pager: a wide box with a screen (two lines of text) and three buttons
static void wheelPagerIcon(Arduino_GFX *g, int16_t cx, int16_t cy, int16_t is, uint16_t tile, uint16_t ink) {
  auto at = [&](int n) { return (int16_t)lroundf(n * is / 48.0f); };
  auto box = [&](int x, int y, int w, int h, int r, uint16_t c) {
    int16_t bw = max(1, at(x + w) - at(x)), bh = max(1, at(y + h) - at(y));
    if (r) g->fillRoundRect(cx + at(x), cy + at(y), bw, bh, max((int16_t)1, at(r)), c);
    else   g->fillRect(cx + at(x), cy + at(y), bw, bh, c);
  };
  box(-24, -18, 48, 36, 6, ink);                                  // body
  box(-19, -13, 38, 17, 2, tile);                                 // screen
  box(-15, -9, 30, 3, 0, ink);                                    // text
  box(-15, -3, 20, 3, 0, ink);
  for (int x : {-19, -5, 9}) box(x, 9, 10, 4, 1, tile);           // buttons
}

// Text in a tile: 4 sizes, 0 = the largest
static const uint8_t *const WHEEL_FONTS[] = {u8g2_font_helvB18_tf, u8g2_font_helvB14_tf, u8g2_font_helvB10_tf, u8g2_font_helvB08_tf};
static const uint8_t WHEEL_CAP[] = {19, 14, 11, 8};               // height of the capitals

static int16_t wheelTextW(Arduino_GFX *g, const char *s, int size) {
  int16_t x1, y1;
  uint16_t w, h;
  g->setFont(WHEEL_FONTS[size]);
  g->getTextBounds(s, 0, 0, &x1, &y1, &w, &h);
  return w;
}

static int wheelFit(Arduino_GFX *g, const char *s, int16_t maxW) {   // the largest size that fits
  int i = 0;
  while (i < 3 && wheelTextW(g, s, i) > maxW) i++;
  return i;
}

static void wheelTileText(Arduino_GFX *g, const char *s, int size, int16_t cx, int16_t cy, uint16_t colour) {
  int16_t w = wheelTextW(g, s, size);
  g->setTextColor(colour);
  g->setCursor(cx - w / 2, cy + WHEEL_CAP[size] / 2);
  g->print(s);
}

// One tile. pos = its place in items from the middle (0 = selected, -1 / 1 = beside it), a fraction while sliding
static void wheelTile(Arduino_GFX *g, const WheelIcon &w, float pos, int16_t cy) {
  float d = fabsf(pos);
  float far = d > 1 ? 1 : d;                                      // 0 = middle, 1 = beside it
  int16_t size = 72 - (int16_t)(24 * far);
  int16_t cx = g->width() / 2 + (int16_t)lroundf(pos * 98);
  int16_t x = cx - size / 2, y = cy - size / 2;
  if (x >= g->width() || x + size <= 0) return;
  uint16_t tile = wheelMix(w.text || w.icon != WHEEL_MESH ? w.colour : RGB565_BLACK, WHEEL_BG, 0.55f * far);
  g->fillRoundRect(x, y, size, size, size / 6, tile);
  bool big = far < 0.5f;
  int16_t is = big ? 48 : 32;
  uint16_t ink = wheelMix(RGB565_WHITE, tile, 0.45f * far);
  g->setTextSize(1);
  g->setTextWrap(false);
  if (w.text) {
    const char *arrow = strchr(w.text, '>');
    if (!arrow) wheelTileText(g, w.text, wheelFit(g, w.text, size - 4), cx, cy, ink);
    else {
      char top[8];
      snprintf(top, sizeof(top), "%.*s", (int)(arrow - w.text), w.text);
      int16_t dy = size * 26 / 100, a = size / 14;
      int f = max(wheelFit(g, top, size - 12), wheelFit(g, arrow + 1, size - 12));   // both lines the same size
      wheelTileText(g, top, f, cx, cy - dy, ink);
      wheelTileText(g, arrow + 1, f, cx, cy + dy, ink);
      g->fillTriangle(cx - a, cy - a / 2, cx + a, cy - a / 2, cx, cy + a / 2 + 1, ink);
    }
  } else if (w.icon == WHEEL_MESH) {
    g->drawRoundRect(x, y, size, size, size / 6, wheelMix(RGB565(0, 135, 170), WHEEL_BG, 0.55f * far));
    wheelMeshIcon(g, cx, cy, is, tile, far);
  } else if (w.icon == WHEEL_HT) {
    wheelHtIcon(g, cx, cy, is, tile, ink);
  } else if (w.icon == WHEEL_TOWER) {
    wheelTowerIcon(g, cx, cy, is, ink);
  } else if (w.icon == WHEEL_PAGER) {
    wheelPagerIcon(g, cx, cy, is, tile, ink);
  } else {
    char u[3];                                                      // the code as UTF-8 (all codes are below 0x800)
    if (w.icon < 0x80) { u[0] = (char)w.icon; u[1] = 0; }
    else { u[0] = (char)(0xC0 | (w.icon >> 6)); u[1] = (char)(0x80 | (w.icon & 0x3F)); u[2] = 0; }
    g->setFont(big ? u8g2_font_open_iconic_all_6x_t : u8g2_font_open_iconic_all_4x_t);
    g->setTextColor(ink);
    g->setCursor(cx - is / 2, cy + is / 2);
    g->print(u);
  }
  if (w.badge > 0) {
    int16_t bx = x + size - 6, by = y + 6;
    String n = w.badge > 9 ? String("9+") : String(w.badge);
    g->fillCircle(bx, by, 10, RGB565(230, 40, 40));
    g->setFont((const GFXfont *)nullptr);
    g->setTextColor(RGB565_WHITE);
    g->setCursor(bx - (int16_t)n.length() * 3 + 1, by - 3);
    g->print(n);
  }
}

static void wheelText(Arduino_GFX *g, String s, int16_t base, const uint8_t *font, uint16_t colour) {
  int16_t x1, y1;
  uint16_t w, h;
  g->setFont(font);
  g->setTextSize(1);
  g->setTextColor(colour);
  g->getTextBounds(s, 0, 0, &x1, &y1, &w, &h);
  while (s.length() && w > g->width() - 8) {                      // too long: cut, never inside a UTF-8 letter
    int n = s.length() - 1;
    while (n > 0 && ((uint8_t)s[n] & 0xC0) == 0x80) n--;
    s.remove(n);
    g->getTextBounds(s, 0, 0, &x1, &y1, &w, &h);
  }
  g->setCursor((g->width() - (int16_t)w) / 2, base);
  g->print(s);
}

// Everything between the header and the hint line at the bottom. shift = how far the wheel still has to turn
// (1 = one item to the left, -1 = to the right, 0 = at rest).
static void wheelDraw(Arduino_GFX *g, const WheelIcon *items, int count, int sel, float shift,
                      const String &name, const String &what, uint16_t whatColour = WHEEL_MUTED) {
  if (count <= 0) return;
  g->setUTF8Print(true);
  const int16_t CY = 63;
  // from the outside in, so the selected tile is on top
  static const int8_t ORDER[] = {-2, 2, -1, 1, 0};
  for (int8_t r : ORDER) {
    int i = sel + r;
    if (count < 3) { if (i < 0 || i >= count) continue; }         // too few to go round: no item twice
    else i = ((i % count) + count) % count;
    wheelTile(g, items[i], r + shift, CY);
  }
  wheelText(g, name, 120, u8g2_font_helvB14_tf, RGB565_WHITE);
  wheelText(g, what, 137, u8g2_font_helvR10_tf, whatColour);
  g->setUTF8Print(false);
  g->setFont((const GFXfont *)nullptr);
  for (int i = 0; i < count; i++) {
    int16_t x = g->width() / 2 - (count - 1) * 5 + i * 10;
    g->fillCircle(x, 149, i == sel ? 3 : 2, i == sel ? RGB565_WHITE : WHEEL_DOT);
  }
}

#endif // TFT_MENU_WHEEL_H
