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
 * mmdvm_m17.h - M17 mode: radio <-> mrefd reflector (one module)
 *
 * Runs inside the multi-mode core (mmdvm_mode.h) while M17 is the active mode. The radio's stream goes to the linked reflector module with the
 * LSD as the radio sent it (only DST becomes the reflector, "ECHO" becomes "#PARROT"); streams from the
 * reflector go to the radio with their LSD untouched. DST commands from the radio: "M17-XOR C" links
 * another reflector / module, "UNLINK" unlinks. Settings live in their own NVS namespace "m17".
 *
 * Ported from fernandofatech's (Fernando) Community Edition fork
 * (github.com/fernandofatech/esp32-mmdvm-hotspot-ce, commits 082e0e7..c89eb91): all credit to him.
 */
#pragma once
#include <Arduino.h>

void m17RegisterMode();              // called by the core at boot

struct M17Settings {
  char     reflName[8];              // "M17-XOR"; "" = none
  char     reflModule;               // 'A'..'Z'
  char     host[40];                 // typed by hand; "" = from the reflector list
  uint16_t port;                     // with host
  char     suffix;                   // last letter of the hotspot's name on the reflector ("PU2TQF  H")
  uint8_t  txLevel;                  // 0 = the global TX level of Modem Settings
  bool     autoLink;                 // link the saved reflector when M17 becomes active
};
extern M17Settings m17Settings;
void m17SaveSettings();

// ---- Requests (any task; the core task carries them out) ----
// Link a reflector + module and save it. host "" = look the name up in the list. False for a bad name.
bool m17RequestLink(const char *name, char module, const char *host = "", uint16_t port = 0);
void m17RequestUnlink();             // unlink and forget the reflector
bool m17RequestParrot();             // a few seconds of silence to #PARROT: tests the reflector round trip

// ---- State ----
enum M17LinkState : uint8_t { M7L_NONE, M7L_WAIT_NET, M7L_WAIT_LIST, M7L_NOT_FOUND, M7L_NO_ANSWER, M7L_LINKING,
                              M7L_LINKED, M7L_LOST, M7L_REFUSED, M7L_NO_CALLSIGN };
M17LinkState m17LinkState();
const char  *m17LinkStateName(M17LinkState s);
bool         m17Linked();
bool         m17RfActive();          // the user's radio is transmitting M17 into the hotspot
String       m17LinkedName();        // "M17-XOR C" (the saved reflector), "" when none

struct M17Caller { char call[10]; char dst[10]; bool rf; uint32_t epoch; uint16_t secs; };
int m17LastCallers(M17Caller *out, int max);   // newest first

struct M17Stats {
  uint32_t pktIn, pktOut, pings, lsfRf, lsfBad, lateEntry, framesRf, framesNet, crcErrors, reconnects,
           rfCalls, netCalls, commands, parrotSent, parrotBack, bitErrors, webCalls;
};
extern M17Stats m17Stats;
String m17StatusJson();              // {"reflector":..., "state":..., counters, callers}

// Web talk (the player's talk button): n Codec 2 3200 payloads of 16 bytes (40 ms each) from the browser, recorded
// and encoded there; the hotspot sends them to the linked reflector as the operator's own call (network only, no
// RF). session: one id per press of the button. end: the button was let go (the queue is sent, then the EOT).
enum { WT_OK = 0, WT_NOT_LINKED = 1, WT_BUSY = 2, WT_NO_CALLSIGN = 3 };
int  m17WebTalk(uint32_t session, const uint8_t *payloads, int n, bool end);
bool m17WebTalking();
