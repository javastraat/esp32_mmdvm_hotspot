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
 * MMDVM DMR Protocol Module
 * Handles DMR (Digital Mobile Radio) protocol processing
 * and BrandMeister network integration
 */

#ifndef MMDVM_DMR_H
#define MMDVM_DMR_H

#include <Arduino.h>
#include "include/config.h"

// DMR Network State Machine
enum class DMR_STATE
{
  DISCONNECTED,
  WAITING_LOGIN,
  WAITING_AUTH,
  WAITING_CONFIG,
  CONNECTED
};

// DMR network state (readable by other tasks, e.g. web/OLED)
extern volatile DMR_STATE dmrState;
extern volatile bool dmrLoggedIn;
extern String dmrLoginStatus;
// The master refused the hotspot password (NAK at the AUTH step) in the last 90 s and we are not logged
// in: the screens say "WRONG PASSWORD" instead of "connecting...". From fernandofatech's CE fork.
bool dmrAuthRefused();

// Task handle
extern TaskHandle_t dmrTaskHandle;

// Task init and entry points
void initDmrTask();
void dmrTask(void *parameter);
void initDmrLookupTask();
void dmrLookupTask(void *parameter);

// DMR user info cache
String getCachedDmrUserInfo(uint32_t dmrId);
// Queue an async lookup (cache, SD, radioid.net); the lookup task updates the call display when done.
// Used by P25 too (P25 radio ids are DMR ids). false = queue full or no lookup task.
bool dmrQueueUserLookup(uint32_t dmrId);

// DMR network protocol functions
void connectToDMRNetwork();
void sendDMRAuth(const uint8_t *salt);
void sendDMRConfig();
void sendDMRKeepalive();
void handleDMRNetwork();

// DMR modem control
void writeDMRStart(bool tx);

// DMR TX state (true when modem is actively transmitting DMR to RF)
extern volatile bool dmrTxActive;

// DMR RF RX state (true while modem is receiving a DMR transmission from RF)
extern volatile bool dmrPauseForLists;          // set by the list gate: log out of the DMR network until cleared
extern volatile bool dmrRfRxActive;

// DMR test transmission (web button): set to request; the DMR task checks and transmits
// ~2 s from the user's own DMR ID to TG 9 on TS2 (silent voice), see mmdvm_dmr.cpp
extern volatile bool dmrTestTxRequested;

// A text message to the user's own radio (private, to the own DMR ID), see dmr_text.h. Safe from any task: the
// DMR task sends it when the radio is quiet. A text that does not fit (DMR_TEXT_MAX) goes as the shorter one,
// or is cut off. false = not now (see dmrTextState()), no text, or too many waiting.
enum DmrTextState : uint8_t { DMR_TEXT_READY, DMR_TEXT_NOT_DMR, DMR_TEXT_NO_ID };   // NO_ID: callsign or DMR ID not set
DmrTextState dmrTextState();
bool dmrSendText(const String &text, const String &shorter = "");

// Disconnect talkgroups: the DMR task sends a call to 4000 to the master (private call on
// BrandMeister/TGIF/XLX, group call on FreeDMR/ADN/SystemX). Safe to call from any task (web, menu).
void dmrRequestUnlink();
// Link a talkgroup from the hotspot: a short key-up to it on TS2 (one TG at a time when "one talkgroup at a
// time" is on). Safe to call from any task; the DMR task sends it. Used by C4FM > DMR.
void dmrRequestLinkTg(uint32_t tg);
// New network settings: log out (RPTCL), new radio settings to the modem, log in on the new master.
// Safe from any task; done by the DMR task. From fernandofatech's CE fork (idea).
void dmrRequestReconnect();
// The server in use (not for XLX or the mesh): the normal one or the backup server, see dmr_backup.h
extern String dmrServer2;                    // NVS "dmr_srv2": backup server on the same network, "" = none
bool dmrOnBackup();
String dmrServerInUse();
extern bool dmrSingleTg;                     // NVS "dmr_single": one talkgroup at a time (default off)
extern bool dmrTalkerAlias;                  // NVS "dmr_ta_on": looked-up callsign + name as Talker Alias (default off)
extern bool dmrSelfOnly;                     // NVS "dmr_self": only the own DMR ID goes from RF to the network (default off)
extern uint32_t dmrLinkedTg[3];              // last group called from the radio per slot (0 = none)

// XLX reflector as the DMR network (see xlx_logic.h, system_xlxdir.h): idea from fernandofatech's
// Community Edition fork. Picking a reflector swaps the live connection to its host:62030 instead of
// the configured master; BrandMeister/TGIF/etc. settings (dmrServer, dmrPassword, ...) are kept
// untouched and used again once XLX is switched off.
extern String dmrXlxNum;                     // NVS "dmr_xlx_num", "" = XLX not active
extern String dmrXlxHost;                    // NVS "dmr_xlx_host": resolved address, kept across reboots
extern uint8_t dmrXlxModuleWanted;           // NVS "dmr_xlx_mod": 'A'-'Z' (as uint8_t), the module to link
extern volatile uint8_t dmrXlxLinkedModule;  // 0 = none linked yet this session (always 0 right after login)
bool   dmrXlxActive();                       // true when an XLX reflector is the current network
String dmrXlxLabel();                        // "XLX950 D" / "XLX950" (no module linked yet)
// Pick (or re-pick) a reflector + module ('A'-'Z', 0 = keep/'A'). Triggers a reconnect when the
// reflector changes. Returns false for an unknown reflector or module.
bool   dmrXlxLink(const char *num, char module, const char *from);
bool   dmrXlxSetModule(char module, const char *from);   // change the module on the current reflector
void   dmrXlxOff(const char *from);          // back to the normal master

// millis() of the last DMRD packet sent to / received from the network (0 = none yet), for the
// TFT data arrows. Keepalives and login packets do not count.
extern volatile unsigned long dmrLastNetTxMs;
extern volatile unsigned long dmrLastNetRxMs;

// Calibrate screen (knob menu): from fernandofatech's CE fork. While dmrCalibActive is set, calls from
// the radio are measured but not sent to the network. dmrRfBer(): the running BER of the call on the
// air (onAir = true), else the BER of the last call (-1 = none yet). dmrRfBerSeq() counts finished calls.
extern volatile bool dmrCalibActive;
float    dmrRfBer(bool &onAir);
uint32_t dmrRfBerSeq();
float    dmrRfLastBer();

#endif // MMDVM_DMR_H
