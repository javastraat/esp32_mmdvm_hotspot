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
 * tft_main_pages.h - The main screens Today and Network of the TFT boards
 *
 * Today (calls, airtime, longest call, busiest talkgroups, reset at midnight) comes from fernandofatech's
 * Community Edition fork (github.com/fernandofatech/esp32-mmdvm-hotspot-ce), taken over with credit; the blocks and
 * the calls per hour were added here.
 * Part of tft_display.cpp (uses its drawing functions), included there once.
 */
#pragma once
#include "src/system/system_dmrhostdir.h"        // dmrNetworkName()

static TgReflLink *tgrLink();                    // defined with the talkgroup and reflector pickers
static uint32_t x2dTg();

static const uint16_t C_CARD = RGB565(14, 33, 46);

// As large as fits: the 12x16 letters, the smooth ones (as in the top bar), else the small ones
static void printLarge(const String &text, int16_t x, int16_t y, int16_t room, uint16_t colour) {
  if ((int)text.length() * 12 - 2 <= room) { printFit(text, x, y, 2, colour, room / 12 + 1); return; }
  g->setTextSize(1);
  g->setTextColor(colour);
  g->setFont(u8g2_font_helvB14_tf);
  bool fits = u8W(text) <= room;
  if (!fits) { g->setFont(u8g2_font_helvR10_tf); fits = u8W(text) <= room; }
  if (fits) { g->setCursor(x, y + 14); g->print(text); }
  g->setFont((const GFXfont *)nullptr);
  if (!fits) printFit(text, x, y + 4, 1, colour, room / 6);
}

static void printRight(const String &text, int16_t right, int16_t y, uint16_t colour) {
  printFit(text, right - (int)text.length() * 6 + 1, y, 1, colour, 40);
}

// ---- Today ----
static String airTime(uint32_t s) {              // "27 s", "2:09" (minutes), "1h05"
  char t[16];
  if (s < 60) snprintf(t, sizeof(t), "%u s", (unsigned)s);
  else if (s < 3600) snprintf(t, sizeof(t), "%u:%02u", (unsigned)(s / 60), (unsigned)(s % 60));
  else snprintf(t, sizeof(t), "%uh%02u", (unsigned)(s / 3600), (unsigned)(s % 3600 / 60));
  return t;
}

static void drawTodayPage() {
  DmrTodayStats d = getDmrToday();
  g->fillScreen(C_BG);
  drawHeader("TODAY");
  auto card = [](int x, const char *name, const String &value, const String &below) {
    g->fillRoundRect(x, 25, 98, 45, 4, C_CARD);
    printFit(name, x + 7, 29, 1, C_MUTED, 14);
    printFit(value, x + 7, 40, 2, RGB565_WHITE, 7);
    printFit(below, x + 7, 59, 1, C_MUTED, 14);
  };
  card(6, "CALLS", String(d.calls), "you: " + String(d.rfCalls));
  card(111, "ON AIR", airTime(d.airSec), "you: " + airTime(d.rfAirSec));
  card(216, "LONGEST", d.longestSec ? airTime(d.longestSec) : String("-"), d.longestCallsign);

  // Calls per hour: this hour in orange, a thin line for an hour without calls
  time_t now = time(nullptr);
  struct tm t;
  localtime_r(&now, &t);
  int hour = now < 1600000000 ? -1 : t.tm_hour;
  uint16_t most = 0;
  for (int h = 0; h < 24; h++) most = max(most, d.hourCalls[h]);
  printFit("Calls per hour", 8, 76, 1, C_MUTED, 14);
  if (most) printRight("max " + String(most), 157, 76, C_DIM);
  g->drawFastHLine(8, 130, 150, C_GRID);
  for (int h = 0; h < 24; h++) {
    int x = 9 + h * 6 + h / 6;                   // a little room after every 6 hours
    if (d.hourCalls[h]) {
      int high = max(2, 42 * d.hourCalls[h] / most);
      g->fillRect(x, 130 - high, 5, high, h == hour ? C_ORANGE : C_GREEN);
    } else if (h <= hour) g->drawFastHLine(x, 129, 5, C_DIM);
    if (h % 6 == 0) printFit(String(h), x, 134, 1, C_MUTED, 2);
  }

  printFit("Busiest", 172, 76, 1, C_MUTED, 20);
  if (!d.tgCount) printFit("no talkgroups yet", 172, 92, 1, C_DIM, 23);
  for (int i = 0; i < d.tgCount && i < 3; i++) {
    int y = 89 + i * 18;
    printFit("TG " + String(d.tg[i]), 172, y, 1, C_ORANGE, 12);
    printRight(String(d.tgCalls[i]), 312, y, RGB565_WHITE);
    g->fillRect(172, y + 10, 140, 3, C_GRID);
    g->fillRect(172, y + 10, max(3, 140 * d.tgCalls[i] / max<int>(d.tgCalls[0], 1)), 3, C_GREEN);
  }
  centerText("Turn=pages  Hold=menu", g->height() - 11, 1, C_DIM);
  flush();
}

// ---- Network ----
struct NetCard { String mode, name, state, below; uint16_t colour; };

static String shortHost(const String &host) {   // a long server name is cut at a dot: 2061.master
  if (host.length() <= 22) return host;
  int dot = host.lastIndexOf('.', 22);
  return dot > 0 ? host.substring(0, dot) : host;
}

static NetCard netCard() {                       // the network side of the active mode
  static const uint16_t RED = RGB565(255, 90, 80);
  uint8_t m = mmdvmActiveMode;
  NetCard c;
  c.mode = m == MMDVM_MODE_NONE ? "DMR" : mmdvmModeName(m);
  auto linked = [&c](const String &name, bool ok, const char *state) {
    c.name = name.length() ? name : String("No reflector");
    c.state = ok ? "linked" : state;
    c.colour = ok ? C_GREEN : name.length() ? C_ORANGE : C_DIM;
  };
  if (ysfNetworkActive()) { linked(ysfSettings.reflName, ysfLinked(), ysfLinkStateName(ysfLinkState())); c.below = shortHost(ysfSettings.reflHost); return c; }
  if (m == MMDVM_MODE_DSTAR) { linked(dstarLinkedName(), dstarLinked(), dstarLinkStateName(dstarLinkState())); return c; }
  if (m == MMDVM_MODE_M17) { linked(m17LinkedName(), m17Linked(), m17LinkStateName(m17LinkState())); return c; }
  if (TgReflLink *l = tgrLink()) {
    linked(l->s.reflId ? "TG " + String(l->s.reflId) : String(""), l->linked(), l->s.reflId ? "linking" : "off");
    return c;
  }
  bool cross = m == MMDVM_MODE_YSF2DMR || m == MMDVM_MODE_NXDN2DMR;
  c.name = dmrServerEspNow ? String("UniversalMesh") : dmrXlxActive() ? dmrXlxLabel() : dmrNetworkName();
  if (!c.name.length() || c.name.startsWith("Homebrew")) c.name = dmrServerInUse();
  if (!modeDmrEnabled && !cross) { c.state = "off"; c.colour = C_DIM; }
  else if (dmrLoggedIn) { c.state = "connected"; c.colour = C_GREEN; }
  else if (dmrAuthRefused()) { c.state = "WRONG PASSWORD"; c.colour = RED; }   // from fernandofatech's CE fork
  else { c.state = "connecting"; c.colour = C_ORANGE; }
  uint32_t tg = dmrServerEspNow || dmrXlxActive() ? 0 : cross ? x2dTg() : dmrLinkedTg[2];
  if (dmrLoggedIn && !dmrServerEspNow && !dmrXlxActive() && dmrOnBackup()) c.state = "on backup";
  if (tg && dmrLoggedIn) c.below = "Linked: TG " + String(tg);
  else if (!dmrServerEspNow && c.name != dmrServerInUse()) c.below = shortHost(dmrServerInUse());       // which master
  return c;
}

static void drawNetCard(int16_t x, const NetCard &c, uint16_t belowColour) {
  g->fillRoundRect(x, 25, 151, 54, 4, C_CARD);
  g->fillRect(x, 25, 3, 54, c.colour);
  printFit(c.mode, x + 9, 30, 1, C_MUTED, 22 - (int)c.state.length());
  printRight(c.state, x + 145, 30, c.colour);
  printLarge(c.name, x + 9, 42, 136, RGB565_WHITE);
  printFit(c.below, x + 9, 65, 1, belowColour, 22);
}

static void drawStatusPage() {
  g->fillScreen(C_BG);
  drawHeader(userCallsign.length() ? userCallsign : String("NOCALL"));
  NetCard net = netCard();
  drawNetCard(6, net, net.below.startsWith("Linked") ? C_ORANGE : C_MUTED);

  bool up = WiFi.status() == WL_CONNECTED;
  NetCard wifi;
  if (up) {
    int rssi = WiFi.RSSI(), bars = rssi >= -55 ? 5 : rssi >= -64 ? 4 : rssi >= -72 ? 3 : rssi >= -80 ? 2 : 1;
    wifi = {"Wi-Fi", WiFi.SSID(), String(rssi) + " dBm", "", (uint16_t)(bars >= 3 ? C_GREEN : C_ORANGE)};
    drawNetCard(163, wifi, C_MUTED);
    for (int i = 0; i < 5; i++) g->fillRect(172 + i * 14, 66, 11, 6, i < bars ? wifi.colour : C_GRID);
    printFit(bars >= 4 ? "strong" : bars == 3 ? "good" : bars == 2 ? "fair" : "weak", 248, 65, 1, C_MUTED, 8);
  } else {
    wifi = {"Wi-Fi", "Not connected", "", "Menu: Network > Wi-Fi", C_ORANGE};
    drawNetCard(163, wifi, C_MUTED);
  }

  String ip = up ? WiFi.localIP().toString() : WiFi.softAPIP().toString();
  g->fillRoundRect(6, 84, 308, 30, 4, C_CARD);
  printFit(up ? "Web page" : "Setup Wi-Fi", 15, 95, 1, C_MUTED, 12);
  printFit(ip, 307 - (int)ip.length() * 12 + 2, 92, 2, up ? RGB565_WHITE : C_ORANGE, 15);

  // The services that are on: green = works, orange = no connection
  int x = 8;
  auto service = [&x](const char *name, bool ok) {
    g->fillCircle(x + 3, 126, 3, ok ? C_GREEN : C_ORANGE);
    printFit(name, x + 10, 123, 1, RGB565_WHITE, 12);
    x += 19 + (int)strlen(name) * 6;
  };
  if (modePocsagEnabled) service("POCSAG", true);
  static const char *const SHORT[] = {"DAPNET", "Telegram", "MQTT", "VPN", "Mesh"};   // as SV_DAPNET ... SV_MESH
  for (int s = SV_DAPNET; s <= SV_MESH; s++) if (svOn(s)) service(SHORT[s], svUp(s));

  uint32_t min = millis() / 60000;
  String on = min < 60 ? String(min) + " min" : min < 1440 ? String(min / 60) + " h " + String(min % 60) + " min" : String(min / 1440) + " d " + String(min / 60 % 24) + " h";
  printRight("on for " + on, 312, 137, C_MUTED);
  printFit(hotspotLocation, 8, 137, 1, C_MUTED, 28);
  centerText("Turn=pages  Hold=menu", g->height() - 11, 1, C_DIM);
  flush();
}
