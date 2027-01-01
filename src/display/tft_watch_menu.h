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
 * tft_watch_menu.h - Menu item "Watch list" of the TFT boards (system_watchlist.h)
 *
 * The last callers: a push puts one on the list or takes it off (star = on the list), as the star on the web
 * page. "My list": where the message of each entry goes, and remove. "Type one": anything not heard yet.
 * Part of tft_display.cpp (uses its drawing and keyboard functions), included there once.
 */
#pragma once

enum WatchView : uint8_t { WLV_TOP, WLV_KEYS, WLV_LIST, WLV_ENTRY };
enum : uint8_t { WLT_LIST, WLT_TYPE, WLT_BACK, WLT_COUNT };                       // rows after the callers
enum : uint8_t { WLE_SCREEN, WLE_TELEGRAM, WLE_PAGER, WLE_DMR, WLE_REMOVE, WLE_BACK, WLE_COUNT };
static const uint8_t WL_WAY[] = {WATCH_SCREEN, WATCH_TELEGRAM, WATCH_PAGER, WATCH_DMR};   // rows WLE_SCREEN..WLE_DMR
static const int WL_CALLS = 15, WL_HEARD = 10, WL_ROWS = 5;
static const int16_t WL_ROW_H = 26, WL_Y0 = 28;

struct WatchMenuMem {                            // PSRAM (~4 KB), from the first time the page is opened
  WatchCall  calls[WL_CALLS];
  WatchEntry list[WATCH_MAX];
  WatchHeard heard[WL_HEARD];
};
static WatchMenuMem *wl = nullptr;
static int wlHeard = 0, wlCount = 0;             // callers, entries of the list
static uint8_t wlView = WLV_TOP;
static int wlSel = 0, wlTop = 0;
static unsigned long wlInputMs = 0;
static char wlEntry[sizeof(WatchEntry::text)] = "";     // the entry on the screen (WLV_ENTRY)
static char wlTyped[sizeof(WatchEntry::text)] = "";
static int  wlTypedLen = 0;
static const char *wlBad = "";                   // why the typed text was refused

static void wlShow(uint8_t view, int sel = 0) { wlView = view; wlSel = sel; wlTop = 0; }

static void wlLoad() {                           // before drawing and before an input
  wlCount = watchListGet(wl->list);
  if (wlView == WLV_TOP)
    watchHeardUpdate(wl->heard, wlHeard, WL_HEARD, wlSel, wl->calls, getWatchCalls(wl->calls, WL_CALLS), wl->list, wlCount, userCallsign.c_str());
  if (wlView == WLV_LIST) wlSel = min(wlSel, wlCount);
  if (wlView == WLV_ENTRY && watchFind(wl->list, wlCount, wlEntry) < 0) wlShow(WLV_LIST);   // removed on the web page
}

static bool wlOpen() {
  if (!wl) wl = (WatchMenuMem *)heap_caps_calloc(1, sizeof(WatchMenuMem), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!wl) return false;
  wlInputMs = millis();
  wlHeard = 0;
  wlShow(WLV_TOP);
  wlLoad();
  wlSel = 0;                                     // the newest caller
  return true;
}
static void wlShowTop(int row) { wlHeard = 0; wlShow(WLV_TOP, row); }   // back, on a row after the callers

static void wlRefused(WatchResult r) {
  if (r == WLR_FULL) tftNotify("WATCH LIST", "The list is full", "Remove one first: My list", 2500);
  else tftNotify("WATCH LIST", "Could not be saved", "", 2500);
}

// ---- Drawing ----
static void wlBegin(const String &title, int rows) {
  g->fillScreen(C_BG);
  drawHeader(title);
  if (wlSel < wlTop) wlTop = wlSel;
  if (wlSel >= wlTop + WL_ROWS) wlTop = wlSel - WL_ROWS + 1;
  wlTop = min(wlTop, max(0, rows - WL_ROWS));
  meshScrollbar(wlTop, WL_ROWS, rows, WL_Y0, WL_ROW_H);
}
static int16_t wlRow(int i, uint16_t &colour) {  // its y, and the bar behind the chosen one
  int16_t y = WL_Y0 + (i - wlTop) * WL_ROW_H;
  if (i == wlSel) g->fillRoundRect(4, y - 4, g->width() - 14, WL_ROW_H - 2, 3, C_BAR);
  colour = i == wlSel ? RGB565_WHITE : C_MUTED;
  return y;
}
static void wlRight(const String &s, int16_t y) { printFit(s, g->width() - 16 - 12 * (int16_t)s.length(), y, 2, C_DIM, 7); }
static void wlEnd(const String &hint, uint16_t colour = C_DIM) {
  centerText(hint, g->height() - 11, 1, colour);
  flush();
}
static String wlAgo(uint32_t at) {
  uint32_t now = (uint32_t)time(nullptr);
  return agoText(min<uint32_t>(now > at ? now - at : 0, 99UL * 86400UL));
}

static void drawWatchTop() {
  const int n = wlHeard + WLT_COUNT;
  bool onAir = dmrCallOnAir() && wl->calls[0].fromNetwork;
  wlBegin("WATCH LIST", n);
  for (int i = wlTop; i < n && i < wlTop + WL_ROWS; i++) {
    uint16_t colour;
    int16_t y = wlRow(i, colour);
    if (i >= wlHeard) {
      int k = i - wlHeard;
      printFit(k == WLT_LIST ? "My list (" + String(wlCount) + ")" : String(k == WLT_TYPE ? "Type one..." : "Back"), 28, y, 2, colour, 22);
      continue;
    }
    const WatchHeard &h = wl->heard[i];
    if (h.on) drawStar(16, y + 7, 9, true);
    printFit(h.base, 28, y, 2, colour, 8);
    printFit(h.where, 134, y, 2, i == wlSel ? RGB565_WHITE : C_DIM, 10);
    wlRight(onAir && h.start == wl->calls[0].start && !strcmp(h.callsign, wl->calls[0].callsign) ? String("now") : wlAgo(h.start), y);
  }
  wlEnd(wlSel >= wlHeard ? "Turn=choose  Push=select  Hold=back"
        : wl->heard[wlSel].on ? "On your list.  Push=take off  Hold=back" : "Push=tell me when heard  Hold=back");
}

static void drawWatchList() {
  wlBegin("MY LIST", wlCount + 1);
  for (int i = wlTop; i <= wlCount && i < wlTop + WL_ROWS; i++) {
    uint16_t colour;
    int16_t y = wlRow(i, colour);
    if (i == wlCount) { printFit("Back", 12, y, 2, colour, 22); break; }
    printFit(wl->list[i].text, 12, y, 2, colour, 20);
    if (wl->list[i].heardAt) wlRight(wlAgo(wl->list[i].heardAt), y);
  }
  if (!wlCount) centerText("Nothing yet", 80, 2, C_DIM);
  wlEnd(wlSel == wlCount ? "Push=back" : "Push=change  Hold=back");
}

// Where the message goes, remove, back: of an entry here, and of a net (tft_nets_menu.h), with a row before them
static void drawWays(const String &title, uint8_t ways, const char *firstRow = nullptr) {
  const int s = firstRow ? 1 : 0, sel = wlSel - s;
  auto onOff = [&](uint8_t way) { return ways & way ? "on" : "off"; };
  const String rows[WLE_COUNT] = {String("Screen: ") + onOff(WATCH_SCREEN), String("Telegram: ") + onOff(WATCH_TELEGRAM),
                                  String("Pager: ") + onOff(WATCH_PAGER), String("DMR text: ") + onOff(WATCH_DMR), "Remove", "Back"};
  wlBegin(title, WLE_COUNT + s);
  for (int i = wlTop; i < WLE_COUNT + s && i < wlTop + WL_ROWS; i++) {
    uint16_t colour;
    int16_t y = wlRow(i, colour);
    printFit(i < s ? String(firstRow) : rows[i - s], 12, y, 2, colour, 22);
  }
  const char *why = nullptr;                     // on, but nothing can go out
  if (sel == WLE_TELEGRAM && (ways & WATCH_TELEGRAM) && !telegramEnabled) why = "Telegram is off: see Network > Services";
  if (sel == WLE_PAGER && (ways & WATCH_PAGER) && watchListPager() != WATCH_PAGER_READY)
    why = watchListPager() == WATCH_PAGER_OFF ? "POCSAG is off: switch it on under Mode" : "No pager number yet: see the web page";
  if (sel == WLE_DMR && (ways & WATCH_DMR) && dmrTextState() != DMR_TEXT_READY)
    why = dmrTextState() == DMR_TEXT_NOT_DMR ? "Only goes out while in DMR mode" : "No DMR ID yet: see Hotspot Config (web page)";
  if (why) wlEnd(why, C_ORANGE);
  else wlEnd(sel >= 0 && sel < WLE_REMOVE ? "Push=on / off  Hold=back" : "Turn=choose  Push=select  Hold=back");
}

static void drawWatchPage() {
  wlLoad();
  switch (wlView) {
    case WLV_KEYS:  drawTextKeys("WATCH", *wlBad ? wlBad : "Callsign, talkgroup or reflector   OK = add", wlTyped); break;
    case WLV_LIST:  drawWatchList();  break;
    case WLV_ENTRY: drawWays(wlEntry, wl->list[watchFind(wl->list, wlCount, wlEntry)].ways); break;
    default:        drawWatchTop();   break;
  }
}

// ---- Input ----
static void wlOpenEntry(const char *text) {
  strlcpy(wlEntry, text, sizeof(wlEntry));
  wlShow(WLV_ENTRY);
}

static void wlAddTyped() {
  char text[sizeof(wlTyped)];
  if (watchClean(wlTyped, text, sizeof(text)) && watchFind(wl->list, wlCount, text) >= 0) {   // there already: keeps its ways
    wlOpenEntry(text);
  } else {
    WatchResult r = watchListAdd(wlTyped, WATCH_DEFAULT);
    if (r != WLR_ADDED) {
      wlBad = r == WLR_BAD ? "3 to 23 characters, or a talkgroup number" : r == WLR_OWN ? "Your own calls are not watched"
            : r == WLR_FULL ? "The list is full (20): remove one first" : "Could not be saved";
      return;
    }
    wlShow(WLV_LIST, wlCount);                   // the new one is the last
  }
  wlTypedLen = 0;
  wlTyped[0] = 0;
}

static bool watchInput(uint8_t ev) {             // true = back to the menu
  wlInputMs = millis();
  wlLoad();
  int dir = ev == EV_RIGHT ? 1 : ev == EV_LEFT ? -1 : 0;
  auto turn = [&](int n) { wlSel = (wlSel + dir + n) % n; };
  switch (wlView) {
    case WLV_TOP:
      if (dir) turn(wlHeard + WLT_COUNT);
      else if (ev == EV_PUSH_LONG || wlSel == wlHeard + WLT_BACK) return true;
      else if (wlSel == wlHeard + WLT_LIST) wlShow(WLV_LIST);
      else if (wlSel == wlHeard + WLT_TYPE) { wlBad = ""; kbSel = 0; kbMode = 1; wlShow(WLV_KEYS); }
      else {                                     // a caller: on / off the list
        const WatchHeard &h = wl->heard[wlSel];
        int i = watchFindCall(wl->list, wlCount, h.callsign);
        WatchResult r = i < 0 ? watchListAdd(h.base, WATCH_DEFAULT) : watchListRemove(wl->list[i].text) ? WLR_SAVED : WLR_NOT_SAVED;
        if (r != WLR_ADDED && r != WLR_SAVED) wlRefused(r);
      }
      return false;
    case WLV_KEYS: {
      if (!dir) wlBad = "";
      int r = textKeys(ev, wlTyped, wlTypedLen, sizeof(wlTyped) - 1);
      if (r < 0) wlShowTop(WLT_TYPE);
      else if (r > 0) wlAddTyped();
      return false;
    }
    case WLV_LIST:
      if (dir) turn(wlCount + 1);
      else if (ev == EV_PUSH_LONG || wlSel >= wlCount) wlShowTop(WLT_LIST);
      else wlOpenEntry(wl->list[wlSel].text);
      return false;
    case WLV_ENTRY: {
      int i = watchFind(wl->list, wlCount, wlEntry);
      if (dir) turn(WLE_COUNT);
      else if (ev == EV_PUSH_LONG || wlSel == WLE_BACK) wlShow(WLV_LIST, i);
      else if (wlSel == WLE_REMOVE) {
        if (watchListRemove(wlEntry)) wlShow(WLV_LIST, i);
        else wlRefused(WLR_NOT_SAVED);
      } else {
        WatchResult r = watchListAdd(wlEntry, wl->list[i].ways ^ WL_WAY[wlSel]);
        if (r != WLR_SAVED) wlRefused(r);
      }
      return false;
    }
  }
  return false;
}
