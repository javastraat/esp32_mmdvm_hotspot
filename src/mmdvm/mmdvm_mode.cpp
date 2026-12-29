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
 * mmdvm_mode.cpp - Multi-mode core (see mmdvm_mode.h and src/mmdvm/MODES.md)
 *
 * The core task owns the modem serial port whenever the active mode is not DMR:
 *   - reads modem frames and gives them to the active mode (ops.onModemFrame)
 *   - asks GET_STATUS and paces queued network frames against the modem's free buffer space
 *   - runs the mode's network loop
 *   - switches modes: stop the old one, SET_CONFIG + SET_MODE for the new one, start it
 * While DMR is active the core only waits: the DMR task keeps doing everything as before.
 */
#include "src/mmdvm/mmdvm_mode.h"
#include "src/mmdvm/mmdvm_dmr.h"
#include "src/mmdvm/mmdvm_pocsag.h"
#include "src/mmdvm/mmdvm_ysf.h"
#include "src/mmdvm/mmdvm_m17.h"
#include "src/mmdvm/mmdvm_dstar.h"
#include "src/mmdvm/mmdvm_p25.h"
#include "src/mmdvm/mmdvm_nxdn.h"
#include "src/mmdvm/mmdvm_ysf2dmr.h"
#include "src/mmdvm/mmdvm_nxdn2dmr.h"
#include "src/mmdvm/mmdvm_dmr2nxdn.h"
#include "src/mmdvm/mmdvm_ysf2nxdn.h"
#include "src/mmdvm/mmdvm_nxdn2ysf.h"
#include "src/mmdvm/mmdvm_ysf2p25.h"
#include "src/mmdvm/mmdvm_p252ysf.h"
#include "src/mmdvm/mmdvm_dmr2ysf.h"
#include "src/system/system_modem.h"
#include "src/system/system_logger.h"
#include "src/system/system_power.h"
#include "include/config.h"
#include "src/boards/board.h"
#if BOARD_HAS_TFT
#include "src/display/tft_display.h"
#endif
#include <Preferences.h>
#include <esp_heap_caps.h>

extern bool modeDmrEnabled, modeDstarEnabled, modeYsfEnabled, modeP25Enabled, modeNxdnEnabled, modePocsagEnabled, modeM17Enabled;
extern uint8_t dmrColorCode;
extern uint32_t dmrRxFreq, dmrTxFreq;
extern uint8_t dmrRfPower;

volatile uint8_t mmdvmActiveMode = MMDVM_MODE_DMR;

// TX time limit (rf_tot.h), from fernandofatech's CE fork
uint16_t rfTotSeconds = 180;
uint32_t rfTotHits = 0;

bool rfTotPass(RfTot &t, const char *mode) {
  uint8_t r = rfTotCheck(t, millis(), rfTotSeconds);
  if (r == RF_TOT_EXPIRED) {
    rfTotHits++;
    addLogMessage(String("[") + mode + "] TX time limit (" + String(rfTotSeconds) +
                  " s): the rest of this transmission is not sent to the network");
#if BOARD_HAS_TFT
    tftNotify("TX time limit", mode, "Not sent to the network", 4000);
#endif
  }
  return r == RF_TOT_OK;
}
MmdvmCoreStats mmdvmCoreStats;

static const MmdvmModeOps *modeTable[MMDVM_MODE_COUNT] = {nullptr};
static volatile uint8_t requestedMode = 0xFF;      // 0xFF = no switch pending
static volatile bool switching = false;
static volatile bool reapplyWanted = false;
static volatile bool radioDirty = false;           // frequency / power changed: SET_FREQ before the next SET_CONFIG
static TaskHandle_t coreTaskHandle = nullptr;

static const char *NVS_NS = "mmode";               // own namespace: the main settings stay untouched
static const char *NVS_KEY = "active";

// ---------------------------------------------------------------------------------------------
// Registry
// ---------------------------------------------------------------------------------------------
void mmdvmRegisterMode(const MmdvmModeOps *ops) {
  if (ops && ops->mode < MMDVM_MODE_COUNT && ops->mode != MMDVM_MODE_DMR) modeTable[ops->mode] = ops;
}

const MmdvmModeOps *mmdvmModeOps(uint8_t mode) { return mode < MMDVM_MODE_COUNT ? modeTable[mode] : nullptr; }

const char *mmdvmActiveModeKey() { return mmdvmModeKey(mmdvmActiveMode); }

bool mmdvmModeImplemented(uint8_t mode) {
  if (mode == MMDVM_MODE_DMR) return true;
  const MmdvmModeOps *o = mmdvmModeOps(mode);
  return o && o->implemented && o->implemented();
}

uint16_t mmdvmImplementedMask() {
  uint16_t m = 0;
  for (uint8_t i = 1; i < MMDVM_MODE_COUNT; i++) if (mmdvmModeImplemented(i)) m |= mmdvmModeBit(i);
  return m;
}

static void registerBuiltinModes() {
  static bool done = false;
  if (done) return;
  done = true;
  ysfRegisterMode();
  m17RegisterMode();                // ported from fernandofatech's CE fork
  dstarRegisterMode();              // ported from fernandofatech's CE fork
  p25RegisterMode();                // ported from fernandofatech's CE fork
  nxdnRegisterMode();               // ported from fernandofatech's CE fork
  ysf2dmrRegisterMode();            // C4FM > DMR cross mode, ported from fernandofatech's CE fork
  dmr2ysfRegisterMode();            // DMR > YSF cross mode (the DMR task keeps the modem)
  nxdn2dmrRegisterMode();           // NXDN > DMR cross mode (built like C4FM > DMR)
  dmr2nxdnRegisterMode();           // DMR > NXDN cross mode (the DMR task keeps the modem)
  ysf2nxdnRegisterMode();           // C4FM > NXDN cross mode (modem in YSF, the NXDN mode's network)
  nxdn2ysfRegisterMode();           // NXDN > YSF cross mode (modem in NXDN, the YSF mode's network)
  ysf2p25RegisterMode();            // C4FM > P25 cross mode (modem in YSF, the P25 mode's network)
  p252ysfRegisterMode();            // P25 > YSF cross mode (modem in P25, the YSF mode's network)
  // Next modes plug in here (see MODES.md)
}

// The old per-mode "enabled" flags follow the active mode, so the code that builds SET_CONFIG on its
// own (setupMMDVM, CW ID restore, POCSAG restore) sets exactly the right enable bits. Only the modes
// the core runs are touched: the flags of modes without an implementation stay as the user set them.
static void syncLegacyFlags(uint8_t mode) {
  modeDmrEnabled = mmdvmModemMode(mode) == MMDVM_MODE_DMR;   // the modem runs DMR for DMR > YSF / NXDN
  if (mmdvmModeImplemented(MMDVM_MODE_YSF))
    modeYsfEnabled = mmdvmModemMode(mode) == MMDVM_MODE_YSF;    // the modem runs YSF for C4FM > DMR / NXDN / P25
  if (mmdvmModeImplemented(MMDVM_MODE_DSTAR)) modeDstarEnabled = mode == MMDVM_MODE_DSTAR;
  if (mmdvmModeImplemented(MMDVM_MODE_P25))
    modeP25Enabled = mmdvmModemMode(mode) == MMDVM_MODE_P25;    // the modem runs P25 for P25 > YSF
  if (mmdvmModeImplemented(MMDVM_MODE_NXDN))
    modeNxdnEnabled = mmdvmModemMode(mode) == MMDVM_MODE_NXDN;  // the modem runs NXDN for NXDN > DMR / YSF
  if (mmdvmModeImplemented(MMDVM_MODE_M17)) modeM17Enabled = mode == MMDVM_MODE_M17;
}

void mmdvmModeBoot() {
  registerBuiltinModes();
  Preferences p;
  uint8_t saved = 0xFF;
  if (p.begin(NVS_NS, true)) {
    saved = p.getUChar(NVS_KEY, 0xFF);
    p.end();
  }
  // Settings from before the mode selector: YSF switched on alone counts as "YSF active"
  if (saved == 0xFF && !modeDmrEnabled && modeYsfEnabled && mmdvmModeImplemented(MMDVM_MODE_YSF)) saved = MMDVM_MODE_YSF;
  uint8_t mode = mmdvmChooseBootMode(saved, modeDmrEnabled, mmdvmImplementedMask());
  mmdvmActiveMode = mode;
  syncLegacyFlags(mode);
  addLogMessage(String("[MODE] Active mode at boot: ") + mmdvmModeName(mode));
}

static void saveMode(uint8_t mode) {
  Preferences p;
  if (p.begin(NVS_NS, false)) {
    p.putUChar(NVS_KEY, mode);
    p.end();
  }
}

bool mmdvmRequestMode(uint8_t mode, const char *from) {
  if (mode != MMDVM_MODE_NONE && !mmdvmModeImplemented(mode)) return false;
  addLogMessage(String("[MODE] Switch to ") + mmdvmModeName(mode) + " requested (" + (from ? from : "?") + ")");
  requestedMode = mode;
  if (coreTaskHandle) xTaskNotifyGive(coreTaskHandle);
  return true;
}

bool mmdvmModeSwitching() { return switching || requestedMode != 0xFF; }

void mmdvmSaveBootMode(uint8_t mode) { saveMode(mode); }

uint8_t mmdvmActiveTxLevel(bool &own) {
  MmdvmConfigInput in;
  const MmdvmModeOps *ops = mmdvmModeOps(mmdvmActiveMode);
  if (ops && ops->configure) ops->configure(in);   // only fills in the mode's settings
  uint8_t l = 0;
  switch (mmdvmModemMode(mmdvmActiveMode)) {
    case MMDVM_MODE_DSTAR: l = in.dstarLevel; break;
    case MMDVM_MODE_DMR:   l = in.dmrLevel;   break;
    case MMDVM_MODE_YSF:   l = in.ysfLevel;   break;
    case MMDVM_MODE_P25:   l = in.p25Level;   break;
    case MMDVM_MODE_NXDN:  l = in.nxdnLevel;  break;
    case MMDVM_MODE_M17:   l = in.m17Level;   break;
    default: break;
  }
  own = l != 0;
  return own ? l : modemTxLevelByte();
}

void mmdvmReapplyConfig() {
  reapplyWanted = true;
  if (coreTaskHandle) xTaskNotifyGive(coreTaskHandle);
}

void mmdvmRadioSettingsChanged() {
  radioDirty = true;
  mmdvmReapplyConfig();                            // another mode active: the core sends it now
}

// ---------------------------------------------------------------------------------------------
// TX queue (PSRAM when there is some). Only the core task touches it.
// ---------------------------------------------------------------------------------------------
static const int TXQ_SLOTS = 40;                   // 4 s of YSF
static const int TXQ_FRAME = 224;                  // room for the largest modem payload of any mode
static uint8_t *txq = nullptr;
static uint8_t txqLen[TXQ_SLOTS];
static int txqHead = 0, txqTail = 0;
static unsigned long txqFirstMs = 0;               // when the oldest waiting frame was queued

static bool txqAlloc() {
  if (txq) return true;
  txq = (uint8_t *)heap_caps_malloc(TXQ_SLOTS * TXQ_FRAME, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!txq) txq = (uint8_t *)malloc(TXQ_SLOTS * TXQ_FRAME);
  return txq != nullptr;
}

int mmdvmTxQueued() { return (txqHead - txqTail + TXQ_SLOTS) % TXQ_SLOTS; }

bool mmdvmTxEnqueue(const uint8_t *payload, uint8_t len) {
  powerActivity();                   // voice to the radio: full CPU clock (system_power.cpp)
  if (!txqAlloc() || len > TXQ_FRAME) return false;
  int next = (txqHead + 1) % TXQ_SLOTS;
  if (next == txqTail) { mmdvmCoreStats.queueDrops++; return false; }
  if (txqHead == txqTail) txqFirstMs = millis();
  memcpy(txq + txqHead * TXQ_FRAME, payload, len);
  txqLen[txqHead] = len;
  txqHead = next;
  return true;
}

void mmdvmTxClear() { txqHead = txqTail = 0; }

// ---------------------------------------------------------------------------------------------
// Modem serial: frames, status, pacing
// ---------------------------------------------------------------------------------------------
static uint8_t rxBuf[300];
static int rxPtr = 0;
static unsigned long lastStatusReqMs = 0, lastStatusRxMs = 0;
static int statusSpace = -1;                       // -1 = no status reply yet
static int sentSinceStatus = 0;
static bool modemTx = false;
static bool txStarted = false;
static unsigned long lastFrameSentMs = 0;

bool mmdvmModemTransmitting() {
  return mmdvmTxQueued() > 0 || modemTx || (lastFrameSentMs && millis() - lastFrameSentMs < 300);
}

static void handleModemFrame(const MmdvmModeOps *ops, const uint8_t *f, int len) {
  uint8_t cmd = f[2];
  modemPresent = true;
  if (cmd == CMD_GET_STATUS) {
    if (len > 5) {
      mmdvmCoreStats.modemModes = f[3];
      mmdvmCoreStats.modemState = f[4];
      modemTx = (f[5] & 0x01) != 0;
    }
    if (ops && len > ops->spaceIndex) {
      statusSpace = f[ops->spaceIndex];
      mmdvmCoreStats.modemSpace = (uint8_t)statusSpace;
    }
    sentSinceStatus = 0;
    lastStatusRxMs = millis();
    mmdvmCoreStats.statusReplies++;
    return;
  }
  if (cmd == CMD_ACK || cmd == CMD_NAK || cmd == CMD_GET_VERSION) return;
  if (ops && ops->onModemFrame) {
    mmdvmCoreStats.modemFrames++;
    powerActivity();                 // voice from the radio
    ops->onModemFrame(cmd, f + 3, (uint8_t)(len - 3));
  }
}

static void readModem(const MmdvmModeOps *ops) {
  while (MMDVM_SERIAL.available()) {
    uint8_t b = MMDVM_SERIAL.read();
    if (rxPtr == 0 && b != MMDVM_FRAME_START) continue;
    if (rxPtr == 1 && b < 3) { rxPtr = 0; continue; }
    rxBuf[rxPtr++] = b;
    if (rxPtr >= 2 && rxPtr >= rxBuf[1]) {
      handleModemFrame(ops, rxBuf, rxBuf[1]);
      rxPtr = 0;
    }
    if (rxPtr >= (int)sizeof(rxBuf)) rxPtr = 0;
  }
}

static void requestStatus() {
  sendMMDVMCommand(CMD_GET_STATUS, nullptr, 0);
  lastStatusReqMs = millis();
}

static void paceTx(const MmdvmModeOps *ops, unsigned long now) {
  int queued = mmdvmTxQueued();
  if (queued == 0) {
    if (txStarted && !modemTx && now - lastFrameSentMs > 500) txStarted = false;
  } else if (!txStarted) {
    if (queued >= ops->prebuffer || now - txqFirstMs >= 250) txStarted = true;
  }
  if (txStarted && queued > 0) {
    bool fresh = statusSpace >= 0 && now - lastStatusRxMs < 300;
    int budget = 0;
    if (fresh) {
      while (budget < queued && mmdvmPaceAllowed(statusSpace, sentSinceStatus + budget, ops->minSpace)) budget++;
    } else if (now - lastFrameSentMs >= ops->frameMs) {
      budget = 1;                                  // no status: one frame per frame time
    }
    for (int i = 0; i < budget; i++) {
      uint8_t *frame = txq + txqTail * TXQ_FRAME;
      if (ops->txCmd) sendMMDVMCommand(ops->txCmd, frame, txqLen[txqTail]);
      else if (txqLen[txqTail]) sendMMDVMCommand(frame[0], frame + 1, txqLen[txqTail] - 1);   // txCmd 0: command first
      txqTail = (txqTail + 1) % TXQ_SLOTS;
      lastFrameSentMs = now;
      mmdvmCoreStats.txFrames++;
    }
    sentSinceStatus += budget;
    if (budget && mmdvmTxQueued() == 0) txqFirstMs = now;
  } else if (txStarted && queued == 0 && modemTx && statusSpace >= 0 && now - lastFrameSentMs > 2 * ops->frameMs &&
             now - lastFrameSentMs < 4 * ops->frameMs) {
    // still on the air but nothing to send: the network fell behind (counted once per gap)
    static unsigned long lastUnderrun = 0;
    if (lastFrameSentMs != lastUnderrun) { lastUnderrun = lastFrameSentMs; mmdvmCoreStats.underruns++; }
  }
  bool busy = txStarted || queued > 0 || modemTx;
  unsigned long every = busy ? 40 : 1000;
  if (now - lastStatusReqMs >= every) requestStatus();
}

// ---------------------------------------------------------------------------------------------
// SET_CONFIG for one mode
// ---------------------------------------------------------------------------------------------
static bool takeModem(unsigned long timeoutMs) {
  unsigned long t0 = millis();
  while (pocsagTxInProgress) {
    if (millis() - t0 > timeoutMs) return false;
    vTaskDelay(50 / portTICK_PERIOD_MS);
  }
  pocsagTxInProgress = true;
  return true;
}

static void releaseModem() { pocsagTxInProgress = false; }

// Waits for a status reply and returns the enabled-modes byte, -1 on timeout
static int readStatusModes(unsigned long timeoutMs) {
  while (MMDVM_SERIAL.available()) MMDVM_SERIAL.read();
  rxPtr = 0;
  sendMMDVMCommand(CMD_GET_STATUS, nullptr, 0);
  unsigned long t0 = millis();
  uint32_t before = mmdvmCoreStats.statusReplies;
  while (millis() - t0 < timeoutMs) {
    readModem(nullptr);
    if (mmdvmCoreStats.statusReplies != before) return mmdvmCoreStats.modemModes;
    vTaskDelay(5 / portTICK_PERIOD_MS);
  }
  return -1;
}

int mmdvmFillModemConfig(uint8_t mode, uint8_t state, uint8_t cfg[23]) {
  MmdvmConfigInput in;
  in.mode = mode;
  in.state = state;
  in.pocsag = modePocsagEnabled;
  in.txDelay = MMDVM_TX_DELAY;
  in.colorCode = dmrColorCode;
  in.globalLevel = modemTxLevelByte();
  const MmdvmModeOps *ops = mmdvmModeOps(mode);
  if (ops && ops->configure) ops->configure(in);
  return mmdvmBuildConfig(in, cfg);
}

static bool applyModemConfig(uint8_t mode, bool verify) {
  if (!takeModem(15000)) {
    strlcpy(mmdvmCoreStats.lastSwitchError, "modem busy (POCSAG / CW ID)", sizeof(mmdvmCoreStats.lastSwitchError));
    return false;
  }
  if (radioDirty) {                                // new frequency / power from the DMR network settings
    radioDirty = false;
    while (MMDVM_SERIAL.available()) MMDVM_SERIAL.read();
    sendFrequency(dmrRxFreq, dmrTxFreq, dmrRfPower);
    bool fack = waitForModemAck(1000);
    vTaskDelay(30 / portTICK_PERIOD_MS);
    addLogMessage(String("[MODE] Modem frequency ") + String(dmrRxFreq) + "/" + String(dmrTxFreq) + ", power " +
                  String(dmrRfPower) + " (" + (fack ? "ACK" : "no ACK") + ")");
  }
  uint8_t cfg[23];
  int n = mmdvmFillModemConfig(mode, 0xFF, cfg);
  while (MMDVM_SERIAL.available()) MMDVM_SERIAL.read();
  sendMMDVMCommand(CMD_SET_CONFIG, cfg, (uint8_t)n);
  bool ack = waitForModemAck(1000);
  vTaskDelay(30 / portTICK_PERIOD_MS);
  uint8_t st = mmdvmModemMode(mode);               // MMDVM_MODE_NONE = modem idle; cross modes: the modem's mode
  while (MMDVM_SERIAL.available()) MMDVM_SERIAL.read();
  sendMMDVMCommand(CMD_SET_MODE, &st, 1);
  bool ack2 = waitForModemAck(500);
  bool ok = true;
  if (verify && modemPresent && mode != MMDVM_MODE_NONE) {
    int modes = readStatusModes(500);
    if (modes >= 0 && !(modes & mmdvmStatusModeBit(mmdvmModemMode(mode)))) {
      snprintf(mmdvmCoreStats.lastSwitchError, sizeof(mmdvmCoreStats.lastSwitchError), "the modem firmware has no %s", mmdvmModeName(mode));
      ok = false;
    }
  }
  releaseModem();
  addLogMessage(String("[MODE] Modem set to ") + mmdvmModeName(mode) + " (config " + (ack ? "ACK" : "no ACK") +
                ", mode " + (ack2 ? "ACK" : "no ACK") + (ok ? String("") : String(", ") + mmdvmCoreStats.lastSwitchError) + ")");
  return ok;
}

// The switch in progress (for mmdvmDmrNetworkWanted). From fernandofatech's CE fork.
static volatile uint8_t switchFrom = 0xFF, switchTo = 0xFF;

// Cross modes whose network side is the DMR task's login (C4FM > DMR, NXDN > DMR)
static bool dmrNetBridge(uint8_t m) { return m == MMDVM_MODE_YSF2DMR || m == MMDVM_MODE_NXDN2DMR; }

bool mmdvmDmrNetworkWanted() {
  if (dmrNetBridge(mmdvmActiveMode)) return true;
  if (!switching) return false;
  uint8_t f = switchFrom, t = switchTo;
  // into or out of such a cross mode: the login stays until the switch is over (the last bursts and
  // the terminator of a call still go out; DMR afterwards keeps it, any other mode logs out then)
  return dmrNetBridge(t) || dmrNetBridge(f);
}

bool mmdvmModemReinit() {
  if (mmdvmModeSwitching()) return false;          // a switch is resetting it anyway
  return applyModemConfig(mmdvmActiveMode, false);
}

// ---------------------------------------------------------------------------------------------
// Switching
// ---------------------------------------------------------------------------------------------
// A mode whose modem side is DMR (DMR, DMR > YSF): the DMR task owns the modem serial port, the core
// only runs the mode's loop (DMR > YSF: the YSF network)
static bool dmrTaskOwnsModem(uint8_t mode) { return mmdvmModemMode(mode) == MMDVM_MODE_DMR; }

static void stopMode(uint8_t mode) {
  if (dmrTaskOwnsModem(mode)) {
    const MmdvmModeOps *xo = mmdvmModeOps(mode);   // DMR > YSF: say goodbye to the reflector first
    if (xo && xo->stop) xo->stop();
    mmdvmActiveMode = MMDVM_MODE_NONE;             // the DMR task parks itself on its next pass
    unsigned long t0 = millis();
    while (!dmrParked && millis() - t0 < 3000) vTaskDelay(20 / portTICK_PERIOD_MS);
    return;
  }
  const MmdvmModeOps *ops = mmdvmModeOps(mode);
  mmdvmActiveMode = MMDVM_MODE_NONE;
  if (ops && ops->stop) ops->stop();
  mmdvmTxClear();
  txStarted = false;
  dmrTxActive = false;
  dmrRfRxActive = false;
}

static void startMode(uint8_t mode) {
  statusSpace = -1;
  sentSinceStatus = 0;
  rxPtr = 0;
  syncLegacyFlags(mode);
  mmdvmActiveMode = mode;                          // DMR: its task unparks and logs in
  const MmdvmModeOps *ops = mmdvmModeOps(mode);
  if (ops && ops->start) ops->start();
}

static void doSwitch(uint8_t to) {
  uint8_t from = mmdvmActiveMode;
  if (to == from) return;
  switchFrom = from;
  switchTo = to;
  switching = true;
  mmdvmCoreStats.lastSwitchError[0] = 0;
  addLogMessage(String("[MODE] Switching ") + mmdvmModeName(from) + " -> " + mmdvmModeName(to));
  stopMode(from);
  bool ok = applyModemConfig(to, true);
  if (!ok && to != MMDVM_MODE_DMR) {
    addLogMessage(String("[MODE] Switch failed: ") + mmdvmCoreStats.lastSwitchError + " - back to DMR");
    to = MMDVM_MODE_DMR;
    applyModemConfig(to, false);
  }
  saveMode(to);
  startMode(to);
  mmdvmCoreStats.switches++;
  switching = false;
}

// ---------------------------------------------------------------------------------------------
// Task
// ---------------------------------------------------------------------------------------------
static void modeCoreTask(void *) {
  while (!mmdvmReady) vTaskDelay(100 / portTICK_PERIOD_MS);
  txqAlloc();
  uint8_t mode = mmdvmActiveMode;
  if (mode != MMDVM_MODE_DMR) {
    // setupMMDVM() already put the modem in this mode from the legacy flags; send the full config once
    // more for the per-mode level, hang and deviation (not when the DMR task owns the modem)
    if (!dmrTaskOwnsModem(mode)) applyModemConfig(mode, true);
    startMode(mode);
  }
  bool lastUartBusy = false;
  while (true) {
    uint8_t want = requestedMode;
    if (want != 0xFF) {
      requestedMode = 0xFF;
      doSwitch(want);
    }
    mode = mmdvmActiveMode;
    const MmdvmModeOps *ops = mmdvmModeOps(mode);
    bool dmrModem = dmrTaskOwnsModem(mode);          // DMR > YSF: loop only, the DMR task has the modem
    if (dmrModem) reapplyWanted = false;             // the DMR task sends new radio settings itself
    if (reapplyWanted) {
      reapplyWanted = false;
      if (ops && !mmdvmModemTransmitting()) { applyModemConfig(mode, false); statusSpace = -1; }
      else if (ops) reapplyWanted = true;            // after this transmission
    }
    unsigned long now = millis();
    bool uartBusy = pocsagTxInProgress || !mmdvmReady;   // POCSAG / CW ID / modem flasher own the port
    if (ops && !dmrModem && lastUartBusy && !uartBusy) {
      // CW ID or POCSAG restored the modem with the plain config: put this mode's settings back
      applyModemConfig(mode, false);
      statusSpace = -1;
    }
    lastUartBusy = uartBusy;
    if (ops && dmrModem) {
      if (ops->loop) ops->loop(millis());
    } else if (ops) {
      if (!uartBusy) {
        readModem(ops);
        paceTx(ops, now);
      }
      // A fresh time: readModem() just set the mode's rfLastMs to millis(), and an older now would make
      // now - rfLastMs wrap around to a huge number (the radio call "timed out" after every frame)
      if (ops->loop) ops->loop(millis());
      if (!uartBusy) paceTx(ops, millis());         // frames the loop just queued go out at once
      // The modem busy flags carry the historic DMR names: CW ID, POCSAG and the power profile read
      // them for every mode
      dmrTxActive = mmdvmModemTransmitting();
    }
    ulTaskNotifyTake(pdTRUE, (ops ? 5 : 50) / portTICK_PERIOD_MS);
  }
}

void initModeCore() {
  registerBuiltinModes();
  xTaskCreatePinnedToCore(modeCoreTask, "Mode Core", 8192, NULL, MMDVM_DMR_PRIORITY, &coreTaskHandle, 1);
}

// ---------------------------------------------------------------------------------------------
// Status
// ---------------------------------------------------------------------------------------------
String mmdvmModeStatusJson() {
  String j = "{\"active\":\"";
  j += mmdvmModeKey(mmdvmActiveMode);
  j += "\",\"active_name\":\"";
  j += mmdvmModeName(mmdvmActiveMode);
  j += "\",\"switching\":";
  j += mmdvmModeSwitching() ? "true" : "false";
  j += ",\"error\":\"";
  j += mmdvmCoreStats.lastSwitchError;
  j += "\",\"modes\":[";
  static const uint8_t ORDER[] = {MMDVM_MODE_DMR, MMDVM_MODE_YSF, MMDVM_MODE_P25, MMDVM_MODE_NXDN, MMDVM_MODE_DSTAR, MMDVM_MODE_M17,
                                  MMDVM_MODE_YSF2DMR, MMDVM_MODE_DMR2YSF, MMDVM_MODE_NXDN2DMR,
                                  MMDVM_MODE_DMR2NXDN, MMDVM_MODE_YSF2NXDN, MMDVM_MODE_NXDN2YSF,
                                  MMDVM_MODE_YSF2P25, MMDVM_MODE_P252YSF};
  for (size_t i = 0; i < sizeof(ORDER); i++) {
    if (i) j += ',';
    j += "{\"key\":\"";
    j += mmdvmModeKey(ORDER[i]);
    j += "\",\"name\":\"";
    j += mmdvmModeName(ORDER[i]);
    j += "\",\"implemented\":";
    j += mmdvmModeImplemented(ORDER[i]) ? "true" : "false";
    j += "}";
  }
  j += "],\"core\":{\"modem_frames\":" + String(mmdvmCoreStats.modemFrames) +
       ",\"tx_frames\":" + String(mmdvmCoreStats.txFrames) +
       ",\"queue_drops\":" + String(mmdvmCoreStats.queueDrops) +
       ",\"underruns\":" + String(mmdvmCoreStats.underruns) +
       ",\"status_replies\":" + String(mmdvmCoreStats.statusReplies) +
       ",\"modem_modes\":" + String(mmdvmCoreStats.modemModes) +
       ",\"modem_space\":" + String(mmdvmCoreStats.modemSpace) +
       ",\"switches\":" + String(mmdvmCoreStats.switches) + "}";
  const MmdvmModeOps *ops = mmdvmModeOps(mmdvmActiveMode);
  if (ops && ops->statusJson) ops->statusJson(j);
  j += "}";
  return j;
}
