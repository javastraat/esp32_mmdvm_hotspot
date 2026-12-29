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
 * mmdvm_mode.h - Multi-mode core: one active voice mode at a time (DMR, YSF; more modes plug in later)
 *
 * Read src/mmdvm/MODES.md first. In short:
 *   - mmdvmActiveMode says which mode owns the modem and the network. DMR keeps its own task
 *     (mmdvm_dmr.cpp) and parks itself when another mode is active.
 *   - Every other mode registers an MmdvmModeOps table. The core task ("Mode Core") then reads the
 *     modem serial port, hands each frame to ops.onModemFrame(), runs ops.loop() for the network,
 *     and paces the frames that ops put in the TX queue against the modem's free buffer space.
 *   - Switching modes never needs a reboot: mmdvmRequestMode() (web, TFT knob).
 */
#pragma once
#include <Arduino.h>
#include "src/mmdvm/mmdvm_mode_logic.h"
#include "src/mmdvm/rf_tot.h"

// Which mode owns the modem and the network right now (MMDVM_MODE_*). Written by the core only.
extern volatile uint8_t mmdvmActiveMode;
// Set by the DMR task once it has closed its session and left the serial port (mmdvm_dmr.cpp)
extern volatile bool dmrParked;
const char *mmdvmActiveModeKey();                 // "dmr", "ysf", "off" (status JSON)

// TX time limit for calls from the radio, every mode (MMDVMHost [General] Timeout, rf_tot.h).
// From fernandofatech's CE fork.
extern uint16_t rfTotSeconds;                     // NVS "rf_tot", default 180, 0 = off
extern uint32_t rfTotHits;                        // transmissions cut since boot
// Before each RF frame goes to the network: false = over the limit, drop it (logged once per call)
bool rfTotPass(RfTot &t, const char *mode);

// Hooks of one mode. All of them run in the core task, so a mode needs no locking for its own
// state; values other tasks read (web, TFT) should be plain copies or volatile.
struct MmdvmModeOps {
  uint8_t mode;              // MMDVM_MODE_*
  uint8_t txCmd;             // modem command for frames to transmit (YSF: 0x20); 0 = first byte of each frame (M17)
  uint8_t spaceIndex;        // byte of the GET_STATUS reply with this mode's free TX space (YSF: 9)
  uint8_t minSpace;          // keep at least this many frames free in the modem buffer
  uint8_t prebuffer;         // frames to collect before the first one goes to the modem
  uint16_t frameMs;          // air time of one frame (pacing fallback without status replies)
  bool (*implemented)();     // capability flag: false hides the mode everywhere
  void (*configure)(MmdvmConfigInput &in);   // fill level / hang / deviation for SET_CONFIG (optional)
  void (*start)();           // mode became active: open the network, reset state
  void (*stop)();            // mode is about to go: say goodbye to the network, close sockets
  void (*loop)(unsigned long now);           // every ~10 ms: network RX/TX, timeouts
  void (*onModemFrame)(uint8_t cmd, const uint8_t *data, uint8_t len);   // RF frame from the modem
  void (*statusJson)(String &out);           // ",\"key\":value" pairs for /api/mode-core (optional)
};

void mmdvmRegisterMode(const MmdvmModeOps *ops);  // call from the mode's register function
const MmdvmModeOps *mmdvmModeOps(uint8_t mode);   // nullptr for DMR / unknown

bool    mmdvmModeImplemented(uint8_t mode);       // DMR always; others from ops.implemented()
uint16_t mmdvmImplementedMask();                  // mmdvmModeBit() of every implemented mode

// Boot: call right after loadSettings(). Reads the saved mode, picks the one to start and sets the
// old modeXxxEnabled flags to match (so setupMMDVM(), CW ID and POCSAG keep the right enable bits).
void mmdvmModeBoot();
void initModeCore();                              // starts the core task (after initModemTask)

// Switch the active mode (saved in NVS). Runs in the core task within a second; returns false for a
// mode this build does not implement. MMDVM_MODE_NONE = no voice mode (POCSAG only / idle).
bool mmdvmRequestMode(uint8_t mode, const char *from);
bool mmdvmModeSwitching();                        // a switch is queued or running
void mmdvmSaveBootMode(uint8_t mode);             // the mode for the next boot only (setup, before its reboot)
// TX level of the active mode as sent to the modem. own = true: it comes from the mode's own page, so the
// global level (Modem Settings) does not change it.
uint8_t mmdvmActiveTxLevel(bool &own);
void mmdvmReapplyConfig();                        // send SET_CONFIG again (a mode's level / hang changed)
// Reset the modem's radio chip the way a mode switch does (SET_CONFIG + SET_MODE of the active mode),
// right now, from the calling task. Used by the DMR task when the modem stops playing out frames.
bool mmdvmModemReinit();
// The DMR task keeps its network login although DMR is not the active mode: C4FM > DMR is active (it
// uses that login), or a switch into or out of C4FM > DMR is running (no logout / login in between).
// From fernandofatech's CE fork (5637ebf).
bool mmdvmDmrNetworkWanted();
// The DMR network settings changed the frequency / power / colour code: the next modem config sends
// SET_FREQ first. With another mode active the core does that now; DMR does it in its reconnect.
void mmdvmRadioSettingsChanged();

// TX queue (core task only): one frame = the payload of ops.txCmd, e.g. YSF [0x00 + 120 bytes];
// with txCmd 0 the first byte is the modem command, e.g. M17 [0x46, 0x00 + 48 bytes]
bool mmdvmTxEnqueue(const uint8_t *payload, uint8_t len);
void mmdvmTxClear();
int  mmdvmTxQueued();
int  mmdvmFillModemConfig(uint8_t mode, uint8_t state, uint8_t cfg[23]);   // SET_CONFIG of a mode; state 0xFF = the mode itself
bool mmdvmModemTransmitting();                    // queue not empty or modem still on the air

// Counters (/api/mode-core)
struct MmdvmCoreStats {
  uint32_t modemFrames;      // frames from the modem handed to the mode
  uint32_t txFrames;         // frames written to the modem
  uint32_t queueDrops;       // TX queue full
  uint32_t underruns;        // queue ran dry during a transmission
  uint32_t statusReplies;
  uint32_t switches;
  uint8_t  modemModes;       // enabled-modes byte of the last status reply
  uint8_t  modemState;
  uint8_t  modemSpace;       // free frames for the active mode
  char     lastSwitchError[64];   // "" = fine
};
extern MmdvmCoreStats mmdvmCoreStats;

// JSON for the web (/api/mode-core): {"active":"ysf","modes":[{"key":"dmr","name":"DMR","implemented":true},...],...}
String mmdvmModeStatusJson();
