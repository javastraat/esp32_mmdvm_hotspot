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

// Task handle
extern TaskHandle_t dmrTaskHandle;

// Task init and entry points
void initDmrTask();
void dmrTask(void *parameter);
void initDmrLookupTask();
void dmrLookupTask(void *parameter);

// DMR user info cache
String getCachedDmrUserInfo(uint32_t dmrId);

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
extern volatile bool dmrRfRxActive;

// DMR test transmission (web button): set to request; the DMR task checks and transmits
// ~2 s from the user's own DMR ID to TG 9 on TS2 (silent voice), see mmdvm_dmr.cpp
extern volatile bool dmrTestTxRequested;

// Disconnect talkgroups: the DMR task sends a call to 4000 to the master (private call on
// BrandMeister/TGIF/XLX, group call on FreeDMR/ADN/SystemX). Safe to call from any task (web, menu).
void dmrRequestUnlink();
extern bool dmrSingleTg;                     // NVS "dmr_single": one talkgroup at a time (default off)
extern uint32_t dmrLinkedTg[3];              // last group called from the radio per slot (0 = none)

// millis() of the last DMRD packet sent to / received from the network (0 = none yet), for the
// TFT data arrows. Keepalives and login packets do not count.
extern volatile unsigned long dmrLastNetTxMs;
extern volatile unsigned long dmrLastNetRxMs;

#endif // MMDVM_DMR_H
