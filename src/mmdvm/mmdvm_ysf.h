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
 * frames from the reflector go to the radio. The reflector is a YSF reflector or an FCS room
 * (fcs_codec.h, from fernandofatech's Community Edition fork), one at a time. Wires-X commands are not handled (see MODES.md).
 * Settings live in their own NVS namespace "ysf".
 */
#ifndef MMDVM_YSF_H
#define MMDVM_YSF_H

#include <Arduino.h>

void ysfRegisterMode();            // called by the core at boot
extern TaskHandle_t ysfTaskHandle; // always NULL: YSF runs in the mode core task (kept for the modem flasher)

// ---- Settings (NVS "ysf"). Read anywhere; change them through the functions below ----
enum : uint8_t { YSF_NET_YSF = 0, YSF_NET_FCS = 1 };
struct YsfSettings {
  uint32_t reflId;                 // number from the reflector list (0 = entered by hand); FCS: the room
                                   // as sss * 100 + rr (FCS00290 = 290)
  char     reflName[17];           // "" = no reflector; FCS: "FCS002-90"
  char     reflHost[48];
  uint16_t reflPort;
  char     suffix[5];              // optional, sent as CALL-SUFFIX in the gateway field ("" = none)
  uint8_t  hang;                   // modem hang time, seconds (MMDVMHost default 4)
  uint8_t  txLevel;                // 0 = the global TX level of Modem Settings
  bool     lowDev;                 // low deviation (some radios need it)
  bool     autoLink;               // link the saved reflector when YSF becomes active
  uint8_t  net;                    // YSF_NET_YSF or YSF_NET_FCS (what reflId/reflName/reflHost are)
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
// Favourite FCS rooms (sss * 100 + rr), NVS "ysf/fcsfavs"
extern uint32_t fcsFavorites[YSF_MAX_FAVORITES];
extern int fcsFavoriteCount;
bool fcsIsFavorite(uint32_t room);
bool fcsToggleFavorite(uint32_t room);

// ---- Requests (any task; the core task carries them out) ----
// Link a reflector (and save it as the one to use). id may be 0 for a host typed by hand.
void ysfRequestLink(uint32_t id, const char *name, const char *host, uint16_t port);
void ysfRequestFcs(uint32_t room);   // link an FCS room (FCS00290 = 290) and save it
void ysfRequestUnlink();             // sends YSFU (FCS: CLOSE) and forgets the reflector
bool ysfOnFcs();                     // the saved reflector is an FCS room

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

// ---- Cross mode DMR > YSF (mmdvm_dmr2ysf.cpp): the YSF network side with the bridge as the radio ----
// All of these run in the mode core task, like the YSF mode itself.
typedef void (*YsfRadioOut)(const uint8_t *frame120);   // a frame from the reflector; nullptr = call ended
void ysfSetRadioOut(YsfRadioOut out);  // nullptr = the modem (YSF mode)
void ysfNetStart(bool link);           // as when YSF becomes active; link = link the saved reflector anyway
void ysfNetStop();
void ysfNetLoop(unsigned long now);
void ysfRadioFrame(const uint8_t *frame120);   // a frame "from the radio" (built by the bridge from DMR)
void ysfRadioLost();                   // the radio call ended without a terminator

#endif // MMDVM_YSF_H
