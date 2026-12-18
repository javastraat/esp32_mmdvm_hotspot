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
 * mmdvm_dstar.h - D-Star mode: radio <-> DCS / XLX (DCS protocol) and XRF (DExtra) reflectors
 * D-Star mode ported from fernandofatech's Community Edition fork
 * (github.com/fernandofatech/esp32-mmdvm-hotspot-ce), all credit to him.
 *
 * Runs inside the multi-mode core (mmdvm_mode.h) while D-Star is the active mode. The radio's header
 * and voice frames go to the linked reflector (AMBE and slow data untouched, header fields set the way
 * ircDDBGateway sets them); frames from the reflector go to the radio with a header addressed to this
 * hotspot. UR commands from the radio ("       U", "XLX123BL", "       I", "       E") link, unlink,
 * report and echo, and are never forwarded. REF (DPlus) reflectors need a registered gateway and are not
 * supported (see MODES.md). Settings live in their own NVS namespace "dstar".
 */
#ifndef MMDVM_DSTAR_H
#define MMDVM_DSTAR_H

#include <Arduino.h>
#include "include/config.h"

void dstarRegisterMode();            // called by the core at boot
extern TaskHandle_t dstarTaskHandle; // always NULL: D-Star runs in the mode core task
void initDstarTask();                // kept for the old start-up code: does nothing

// ---- Settings (NVS "dstar"). Read anywhere; change them through the functions below ----
struct DStarSettings {
  char    module;                    // this hotspot's module: RPT1 = CALLSIGN + module (Pi-Star: 'B')
  char    suffix[5];                 // MY suffix of the hotspot's own replies on the radio ("" = none)
  char    reflName[7];               // "DCS001", "XLX123", "XRF012"; "" = none
  char    reflModule;                // 'A'..'Z'
  char    host[40];                  // own host for reflName (not in the list: test or private reflector); "" = list
  uint8_t txLevel;                   // 0 = the global TX level of Modem Settings
  bool    autoLink;                  // link the saved reflector when D-Star becomes active
  bool    replies;                   // answer UR commands with a short transmission (text on the radio)
};
extern DStarSettings dstarSettings;
void dstarLoadSettings();
void dstarSaveSettings();

// Favourite reflectors as "DCS001C" (name + module), NVS "dstar/favs"
static const int DSTAR_MAX_FAVORITES = 12;
extern char dstarFavorites[DSTAR_MAX_FAVORITES][8];
extern int dstarFavoriteCount;
bool dstarIsFavorite(const char *name, char module);
bool dstarToggleFavorite(const char *name, char module);   // returns true when it is a favourite now

// ---- Requests (any task; the core task carries them out) ----
// Link a reflector + module and save it as the one to use. False when the name is not a reflector name.
// host: own host (saved with the reflector), nullptr or "" = take it from the reflector list
bool dstarRequestLink(const char *name, char module, const char *host = nullptr);
void dstarRequestUnlink();           // unlink and forget the reflector

// ---- State ----
enum DStarLinkState : uint8_t { DSL_NONE, DSL_WAIT_NET, DSL_WAIT_LIST, DSL_NOT_FOUND, DSL_DNS_FAIL, DSL_LINKING,
                                DSL_LINKED, DSL_LOST, DSL_REFUSED, DSL_UNSUPPORTED, DSL_NO_CALLSIGN };
DStarLinkState dstarLinkState();
const char    *dstarLinkStateName(DStarLinkState s);
bool           dstarLinked();
String         dstarLinkedName();    // "DCS001 C" (the saved reflector), "" when none
bool           dstarRfActive();
bool           dstarNetActive();
String         dstarCallText();      // slow data text of the call on the air ("" when none yet)

struct DStarCaller { char call[9]; char suffix[5]; char text[21]; bool rf; uint32_t epoch; uint16_t secs; };
int dstarLastCallers(DStarCaller *out, int max);   // newest first

struct DStarStats {
  uint32_t pktIn, pktOut, pollsOut, pollsIn, headersRf, crcErrors, framesRf, framesNet, framesFilled,
           duplicates, reconnects, rfCalls, netCalls, commands, noHeader;
};
extern DStarStats dstarStats;
String dstarStatusJson();            // {"reflector":..., "state":..., counters, callers}

#endif // MMDVM_DSTAR_H
