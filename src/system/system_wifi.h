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
 * WiFi System Module
 * Handles WiFi connection and monitoring
 */

#ifndef SYSTEM_WIFI_H
#define SYSTEM_WIFI_H

#include <WiFi.h>
#include <DNSServer.h>
#include "include/config.h"

// Task handle
extern TaskHandle_t wifiTaskHandle;

// WiFi AP state
extern bool softAPActive;

// Captive portal DNS server (active only while softAPActive)
extern DNSServer dnsServer;

// Function to create and start WiFi task
void initWiFiTask();
// A Wi-Fi scan and a connection attempt cannot run together: WiFi.begin() aborts the scan and the
// list comes back empty. wifiScanHold() pauses the reconnect attempts for a while (and stops the
// one in progress when there is no connection), wifiScanSync() is the blocking scan with that hold.
void wifiScanHold(uint32_t ms);
bool wifiScanHeld();
int  wifiScanSync();

// WiFi task function
void wifiTask(void *parameter);

#ifndef WIFI_SLOT_COUNT
#define WIFI_SLOT_COUNT 6
#endif
// A slot is used when it has an SSID; "-" is what an emptied slot may hold
inline bool wifiSlotUsed(const String &ssid) { return ssid.length() && ssid != "-"; }

// One-off try of new credentials (Improv Wi-Fi from the web flasher, or a network picked and typed
// on the screen). The WiFi task connects with them; only when that works they are saved to NVS,
// otherwise the old settings stay. saveSlot 0 = slot 0 (Default, Improv); WIFI_SAVE_ANY = the slot
// wifiSlotFor() picks (same name, else a free one), or a slot number chosen on the screen. label:
// name for that slot ("" = keep the slot's name). wifiRequestTry() returns false while an earlier
// try is still running. Screen part from fernandofatech's Community Edition fork.
enum WifiTryState : uint8_t { WIFI_TRY_IDLE, WIFI_TRY_REQUESTED, WIFI_TRY_BUSY, WIFI_TRY_OK, WIFI_TRY_FAILED };
#define WIFI_SAVE_ANY -1
#define WIFI_SAVE_ASK -2   // screen: connect only; save afterwards with wifiSaveJoined() (slot + name chosen then)
bool         wifiRequestTry(const String &ssid, const String &pass, int saveSlot = 0, const String &label = "");
// After a WIFI_SAVE_ASK try connected: save that network in slot, with name label ("" = keep the slot's
// name). false when there is nothing to save. wifiForgetJoined() drops it (stays connected until reboot).
bool         wifiSaveJoined(int slot, const String &label);
void         wifiForgetJoined();
bool         wifiJoinedPending();
int          wifiSlotFor(const String &ssid, bool *replaces = nullptr);   // where a new network is saved
int          wifiTrySavedSlot();   // slot the last successful try was saved in, -1 = none
WifiTryState wifiTryState();
void         wifiTryClear();   // back to idle after the result was reported

// One-off switch to a different saved slot (TFT Wi-Fi networks screen): connects to that slot
// directly instead of the usual try-all-slots order. wifiRequestSwitch() returns false while an
// earlier switch is still running.
enum WifiSwitchState : uint8_t { WIFI_SWITCH_IDLE, WIFI_SWITCH_REQUESTED, WIFI_SWITCH_BUSY, WIFI_SWITCH_OK, WIFI_SWITCH_FAILED };
bool            wifiRequestSwitch(int slot);
WifiSwitchState wifiSwitchState();
void            wifiSwitchClear();   // back to idle after the result was reported
// A try or switch is waiting or running: the screen leaves the Wi-Fi driver alone until it is done
bool            wifiConnectBusy();

// Setup access point started by hand ("Set up with phone" on the screen): the WiFi task starts the
// setup AP at once, also while Wi-Fi is connected (AP + station), so a phone can join it and open the
// web pages (captive portal) - no waiting until every saved network has failed. It runs for ms, longer
// while a phone is still on it; then the hotspot goes back to normal (AP off, unless no network works).
// wifiSetupApStop() ends it now. wifiSetupApLeftMs(): time left, 0 = off.
void          wifiSetupApStart(uint32_t ms);
void          wifiSetupApStop();
bool          wifiSetupApOn();
uint32_t      wifiSetupApLeftMs();
// Leave setup (web Wi-Fi page "Save and leave setup"): after 2 s (the answer reaches the phone first)
// phone setup ends, the AP goes off unless a network is connected, and the saved networks are tried
// again from the start - also after the usual fallback AP, which otherwise stays until a reboot.
// If none of them works, the fallback AP comes back after wifi_max_retries rounds as always.
void          wifiLeaveSetup();

#endif // SYSTEM_WIFI_H
