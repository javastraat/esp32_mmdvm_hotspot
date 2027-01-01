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
 * tft_nets_menu.h - Menu item "Net reminder" of the TFT boards (system_nets.h)
 *
 * Your nets, the one that starts first on top. A push on one: where its reminder goes, change, and remove, with the
 * same page as the watch list. "Add a net" and "Change" open a form: push a row, turn, push. The talkgroup comes
 * from the picker of the DMR talkgroups (PF_NET) and brings its name along.
 * Part of tft_display.cpp (uses its drawing and keyboard functions, and tft_watch_menu.h), included there once.
 */
#pragma once

enum NetsView : uint8_t { NMV_LIST, NMV_NET, NMV_FORM, NMV_NAME, NMV_WHERE };      // the last two: the keyboard
enum : uint8_t { NF_DAY, NF_TIME, NF_WHERE, NF_NAME, NF_BEFORE, NF_SAVE, NF_CANCEL, NF_COUNT };   // rows of the form

static NetEntry *nm = nullptr;                   // NETS_MAX, PSRAM (~1 KB), from the first time the page is opened
static int nmCount = 0;
static uint8_t nmView = NMV_LIST;
static uint32_t nmId = 0;                        // the net of NMV_NET and the form, 0 = a new one
static bool nmClock = false;                     // the clock is set: the list is sorted and nmDay, nmMinute are right
static int nmDay = 0, nmMinute = 0;
static NetEntry nf;                              // the form
static bool nfTurning = false;                   // the knob changes the chosen row
static NetEntry nfBefore;                        // as it was, for hold
static bool nfWantName = false;                  // the name of the talkgroup, as soon as the list with names is there
static char nfAutoName[sizeof(NetEntry::name)] = "";   // the name that came with the talkgroup: goes with it again
static char nfTyped[sizeof(NetEntry::name)] = "";
static int nfTypedLen = 0;
static bool nfBad = false;                       // the typed reflector was refused

static void nmShow(uint8_t view, int sel = 0) { nmView = view; wlSel = sel; wlTop = 0; }

static void nmLoad() {                           // before drawing and before an input
  uint32_t on = nmView == NMV_LIST && wlSel < nmCount ? nm[wlSel].id : 0;   // the chosen net stays chosen when the order changes
  bool toEnd = nmView == NMV_LIST && wlSel >= nmCount;
  int after = wlSel - nmCount;                   // "Add a net" or "Back"
  nmCount = netsGet(nm);
  nmClock = netsClock(nmDay, nmMinute);
  if (nmClock) netSort(nm, nmCount, nmDay, nmMinute);
  if (nmView == NMV_NET && netFind(nm, nmCount, nmId) < 0) nmShow(NMV_LIST);      // removed on the web page
  if (nmView != NMV_LIST) return;
  int at = netFind(nm, nmCount, on);
  wlSel = at >= 0 ? at : min(toEnd ? nmCount + after : wlSel, nmCount + 1);
}

static bool nmOpen() {
  if (!nm) nm = (NetEntry *)heap_caps_calloc(NETS_MAX, sizeof(NetEntry), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!nm) return false;
  wlInputMs = millis();
  nmCount = netsGet(nm);
  nmShow(NMV_LIST);
  nmLoad();
  wlSel = 0;                                     // the next net
  return true;
}

static void nmFailed(NetResult r) {
  tftNotify("NETS", "Not saved", r == NET_EMPTY ? "Choose a talkgroup or type a name"
            : r == NET_NOT_SAVED ? "The settings memory is full?" : netsResultText(r), 3000);
}

static String nmTitle(const NetEntry &e) { return e.name[0] ? screenText(e.name, true) : String(e.where); }

// ---- The form ----
// The name of the talkgroup, unless there is one that did not come with a talkgroup
static void nfTakeName(const char *name) {
  if (!*name) return;
  netCleanName(name, nf.name, sizeof(nf.name));
  strlcpy(nfAutoName, nf.name, sizeof(nfAutoName));
  nfWantName = false;
}
static void nfSetTg(uint32_t tg, const char *name) {
  const uint32_t old = watchTg(nf.where);
  const bool own = nf.name[0] && strcmp(nf.name, nfAutoName) && !(old && !strcmp(nf.name, tgDirName(old)));
  snprintf(nf.where, sizeof(nf.where), "TG %lu", (unsigned long)tg);
  if (own) return;
  nf.name[0] = nfAutoName[0] = 0;
  nfWantName = x2dListOk();                      // other networks number their talkgroups differently
  nfTakeName(name);
}
// From the picker (pickInput)
static void nmPicked(uint32_t tg, const char *name) {
  wlInputMs = millis();
  nfSetTg(tg, name);
}

static void nfOpen(const NetEntry *change) {
  nmId = change ? change->id : 0;
  nfTurning = nfWantName = false;
  nfAutoName[0] = 0;
  nmShow(NMV_FORM);
  if (change) { nf = *change; return; }
  nf = {};                                       // a new one: what is on now
  nf.before = NET_BEFORE;
  nf.ways = WATCH_DEFAULT;
  nf.day = nmClock ? (nmDay ? nmDay : 7) : 0;
  nf.minute = nmClock ? nmMinute / 5 * 5 : 20 * 60;
  String refl;
  if (mmdvmActiveMode == MMDVM_MODE_DSTAR) refl = dstarLinkedName();
  else if (mmdvmActiveMode == MMDVM_MODE_M17) refl = m17LinkedName();
  else if (ysfNetworkActive()) refl = ysfSettings.reflName;
  else if (tgrLink()) { if (tgrLink()->s.reflId) refl = String(tgrLink()->s.reflId); }
  else {
    heardTgUpdate();
    uint32_t tg = x2dTg() ? x2dTg() : heardTg;
    if (x2dListOk()) tgDirLoadCache();
    if (dmrFavValidTg(tg)) nfSetTg(tg, x2dListOk() ? tgDirName(tg) : "");
  }
  if (refl.length() && !watchClean(refl.c_str(), nf.where, sizeof(nf.where))) nf.where[0] = 0;
}

static void nfTurn(int dir) {
  if (wlSel == NF_DAY) nf.day = (nf.day + dir + 8) % 8;
  else if (wlSel == NF_TIME) nf.minute = quietTurn(nf.minute, dir, qhStep(dir));
  else nf.before = netBeforeTurn(nf.before, dir);
}

static void nfKeys(uint8_t view) {
  strlcpy(nfTyped, screenText(view == NMV_NAME ? nf.name : watchTg(nf.where) ? "" : nf.where, true).c_str(), sizeof(nfTyped));
  nfTypedLen = strlen(nfTyped);
  nfBad = false;
  kbSel = 0; kbMode = 1;
  nmView = view;                                 // wlSel stays on the row of the form
}

static void nmTypeWhere() { wlInputMs = millis(); nfKeys(NMV_WHERE); }   // from the picker

static void nfPick() {                           // Talkgroup: favourites, the list, a number, or a reflector
  pkOpen(PK_X2D);
  pkView = PV_GROUPS;
  pkUse = PF_NET;
  mode = ScreenMode::Pick;
}

static void nfSave() {
  char hhmm[8];
  quietText(nf.minute, hhmm, sizeof(hhmm));
  NetEntry e;
  NetResult r = netMake(nf.day, hhmm, nf.before, nf.ways, nf.where, nf.name, e);
  if (r == NET_ADDED) r = netsPut(nmId, e);
  if (r != NET_ADDED && r != NET_SAVED) { nmFailed(r); return; }
  nmShow(NMV_LIST);                              // on the net itself
  nmCount = 0;
  nmLoad();
  for (int i = 0; i < nmCount; i++)
    if (nm[i].day == e.day && nm[i].minute == e.minute && !strcmp(nm[i].where, e.where) && !strcmp(nm[i].name, e.name)) wlSel = i;
}

static void drawNetForm() {
  if (nfWantName && !nf.name[0]) nfTakeName(tgDirName(watchTg(nf.where)));
  char hhmm[8];
  quietText(nf.minute, hhmm, sizeof(hhmm));
  const String rows[NF_COUNT] = {String("Day:  ") + netDayName(nf.day), String("Time: ") + hhmm,
                                 String("On:   ") + (nf.where[0] ? nf.where : "-"),
                                 String("Name: ") + (nf.name[0] ? screenText(nf.name, true) : String("-")),
                                 nf.before ? "Tell: " + String(nf.before) + " min before" : String("Tell: at the start"), "Save", "Cancel"};
  wlBegin(nmId ? "CHANGE" : "NEW NET", NF_COUNT);
  for (int i = wlTop; i < NF_COUNT && i < wlTop + WL_ROWS; i++) {
    uint16_t colour;
    int16_t y = wlRow(i, colour);
    bool turning = nfTurning && i == wlSel;
    printFit(turning ? rows[i] + " <>" : rows[i], 12, y, 2, turning ? C_ORANGE : i == NF_SAVE && i != wlSel ? C_GREEN : colour, 24);
  }
  wlEnd(nfTurning ? (wlSel == NF_TIME ? "Turn=5 min, fast=30  Push=OK  Hold=undo" : "Turn=change  Push=OK  Hold=undo")
        : wlSel == NF_SAVE ? "Push=save  Hold=cancel" : wlSel == NF_CANCEL ? "Push=cancel"
        : wlSel == NF_WHERE ? "Push=choose a talkgroup or reflector  Hold=cancel" : "Push=change  Hold=cancel");
}

static void nfInput(uint8_t ev, int dir) {
  if (nfTurning) {
    if (dir) { nfTurn(dir); return; }
    if (ev == EV_PUSH_LONG) nf = nfBefore;
    nfTurning = false;
    return;
  }
  if (dir) { wlSel = (wlSel + dir + NF_COUNT) % NF_COUNT; return; }
  if (ev == EV_PUSH_LONG || wlSel == NF_CANCEL) {
    int at = netFind(nm, nmCount, nmId);
    if (at >= 0) nmShow(NMV_NET);
    else nmShow(NMV_LIST, nmCount);
    return;
  }
  switch (wlSel) {
    case NF_WHERE: nfPick(); break;
    case NF_NAME:  nfKeys(NMV_NAME); break;
    case NF_SAVE:  nfSave(); break;
    default:       nfBefore = nf; nfTurning = true; break;
  }
}

static void nfKeysInput(uint8_t ev) {
  const bool name = nmView == NMV_NAME;
  if (ev == EV_PUSH) nfBad = false;
  int r = textKeys(ev, nfTyped, nfTypedLen, (name ? sizeof(nf.name) : sizeof(nf.where)) - 1, false, name);
  if (!r) return;
  if (r > 0 && name) {
    if (screenText(nf.name, true) != nfTyped) {  // the same text: keep its accents
      netCleanName(nfTyped, nf.name, sizeof(nf.name));
      nfAutoName[0] = 0;
    }
    nfWantName = false;
  } else if (r > 0) {
    char where[sizeof(nf.where)];
    if (!watchClean(nfTyped, where, sizeof(where))) { nfBad = true; return; }
    if (uint32_t tg = watchTg(where)) nfSetTg(tg, x2dListOk() ? tgDirName(tg) : "");
    else {
      if (!strcmp(nf.name, nfAutoName)) nf.name[0] = 0;   // it was the name of the talkgroup
      nfWantName = false;
      strlcpy(nf.where, where, sizeof(nf.where));
    }
  }
  nmView = NMV_FORM;
}

// ---- The list ----
static void drawNetsList() {
  wlBegin("MY NETS", nmCount + 2);
  for (int i = wlTop; i <= nmCount + 1 && i < wlTop + WL_ROWS; i++) {
    uint16_t colour;
    int16_t y = wlRow(i, colour);
    if (i >= nmCount) { printFit(i == nmCount ? "Add a net..." : "Back", 12, y, 2, colour, 22); continue; }
    printFit(nmTitle(nm[i]), 12, y, 2, colour, 16);
    if (nmClock) wlRight(netSoonText(netMinutesTo(nm[i], nmDay, nmMinute)).c_str(), y);
  }
  if (!nmCount) centerText("No nets yet", 106, 2, C_DIM);
  if (!nmClock) wlEnd("The clock is not set yet: no reminders", C_ORANGE);
  else if (wlSel >= nmCount) wlEnd(wlSel == nmCount ? "Push=add one  Hold=back" : "Push=back");
  else {
    String line = netLine(nm[wlSel]).c_str();
    wlEnd(line.length() <= 38 ? line + "  Push=change" : line);
  }
}

static void drawNetsPage() {
  nmLoad();
  switch (nmView) {
    case NMV_NET: {
      const NetEntry &e = nm[netFind(nm, nmCount, nmId)];
      drawWays(nmTitle(e), e.ways, "Change...");
      break;
    }
    case NMV_FORM:  drawNetForm(); break;
    case NMV_NAME:  drawTextKeys("NAME", "The name of the net, may be empty   OK = next", nfTyped); break;
    case NMV_WHERE: drawTextKeys("WHERE", nfBad ? "3 to 23 characters, or a talkgroup number" : "Reflector, for example REF001 C   OK = next", nfTyped); break;
    default:        drawNetsList(); break;
  }
}

static bool netsInput(uint8_t ev) {              // true = back to the menu
  wlInputMs = millis();
  nmLoad();
  int dir = ev == EV_RIGHT ? 1 : ev == EV_LEFT ? -1 : 0;
  auto turn = [&](int n) { wlSel = (wlSel + dir + n) % n; };
  switch (nmView) {
    case NMV_LIST:
      if (dir) turn(nmCount + 2);
      else if (ev == EV_PUSH_LONG || wlSel > nmCount) return true;
      else if (wlSel < nmCount) { nmId = nm[wlSel].id; nmShow(NMV_NET); }
      else if (nmCount >= NETS_MAX) nmFailed(NET_FULL);
      else nfOpen(nullptr);
      return false;
    case NMV_NET: {
      int i = netFind(nm, nmCount, nmId), row = wlSel - 1;      // the first row is Change
      if (dir) turn(WLE_COUNT + 1);
      else if (ev == EV_PUSH_LONG || row == WLE_BACK) nmShow(NMV_LIST, i);
      else if (row < 0) nfOpen(&nm[i]);
      else {
        NetResult r = row == WLE_REMOVE ? netsRemove(nmId) : netsSetWays(nmId, nm[i].ways ^ WL_WAY[row]);
        if (r == NET_NOT_SAVED) nmFailed(r);
        else if (row == WLE_REMOVE) { nmShow(NMV_LIST); nmCount = 0; nmLoad(); wlSel = min(i, nmCount); }
      }
      return false;
    }
    case NMV_FORM: nfInput(ev, dir); return false;
    default:       nfKeysInput(ev);  return false;
  }
}
