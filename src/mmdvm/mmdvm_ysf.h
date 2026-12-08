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
 * mmdvm_ysf.h - Yaesu System Fusion (YSF / C4FM) mode: radio <-> YSF reflector
 *
 * Runs inside the multi-mode core (mmdvm_mode.h) while YSF is the active mode. Frames from the
 * radio go to the linked reflector as they are (V/D mode 1, V/D mode 2 and voice FR; no transcoding),
 * frames from the reflector go to the radio. Wires-X commands are not handled (see MODES.md).
 * Settings live in their own NVS namespace "ysf".
 */
#ifndef MMDVM_YSF_H
#define MMDVM_YSF_H

#include <Arduino.h>

void ysfRegisterMode();            // called by the core at boot
extern TaskHandle_t ysfTaskHandle; // always NULL: YSF runs in the mode core task (kept for the modem flasher)

// ---- Settings (NVS "ysf"). Read anywhere; change them through the functions below ----
struct YsfSettings {
  uint32_t reflId;                 // number from the reflector list (0 = entered by hand)
  char     reflName[17];           // "" = no reflector
  char     reflHost[48];
  uint16_t reflPort;
  char     suffix[5];              // optional, sent as CALL-SUFFIX in the gateway field ("" = none)
  uint8_t  hang;                   // modem hang time, seconds (MMDVMHost default 4)
  uint8_t  txLevel;                // 0 = the global TX level of Modem Settings
  bool     lowDev;                 // low deviation (some radios need it)
  bool     autoLink;               // link the saved reflector when YSF becomes active
};
extern YsfSettings ysfSettings;
void ysfLoadSettings();
void ysfSaveSettings();

// Favourite reflectors (numbers), NVS "ysf/favs" "12345,23456"
static const int YSF_MAX_FAVORITES = 12;
extern uint32_t ysfFavorites[YSF_MAX_FAVORITES];
extern int ysfFavoriteCount;
bool ysfIsFavorite(uint32_t id);
bool ysfToggleFavorite(uint32_t id);  // returns true when it is a favourite now

// ---- Requests (any task; the core task carries them out) ----
// Link a reflector (and save it as the one to use). id may be 0 for a host typed by hand.
void ysfRequestLink(uint32_t id, const char *name, const char *host, uint16_t port);
void ysfRequestUnlink();             // sends YSFU and forgets the reflector

// ---- State ----
enum YsfLinkState : uint8_t { YSF_LINK_NONE, YSF_LINK_WAIT_NET, YSF_LINK_DNS_FAIL, YSF_LINK_LINKING,
                              YSF_LINK_LINKED, YSF_LINK_LOST };
YsfLinkState ysfLinkState();
const char  *ysfLinkStateName(YsfLinkState s);
bool         ysfLinked();
bool         ysfRfActive();
bool         ysfNetActive();

struct YsfCaller { char call[11]; bool rf; uint32_t epoch; uint16_t secs; };
int ysfLastCallers(YsfCaller *out, int max);   // newest first

struct YsfStats {
  uint32_t pktIn, pktOut, polls, pollReplies, dataIn, dataOut, duplicates, rfDropsNet, reconnects,
           fichRepairs, rfCalls, netCalls;
};
extern YsfStats ysfStats;
String ysfStatusJson();              // {"reflector":..., "state":..., counters}

#endif // MMDVM_YSF_H
