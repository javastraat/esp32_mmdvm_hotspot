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
 * mmdvm_mode_logic.h - Pure helpers of the multi-mode core (no Arduino, so they can be tested on a
 * host). See src/mmdvm/MODES.md for the whole picture.
 * The cross mode number (YSF2DMR) and mmdvmModemMode() come from fernandofatech's CE fork (5637ebf).
 */
#pragma once
#include <stdint.h>
#include <string.h>
#include <ctype.h>

// Mode numbers = the MMDVM modem's own mode numbers (SET_MODE, status byte "state"): 1-5 and M17 = 7.
// Cross modes use the free numbers: the modem runs one of the real modes (mmdvmModemMode) and the
// network side is another one. YSF2DMR (6): a C4FM radio in DN on a DMR talkgroup (modem in YSF, DMR
// network). 6 is POCSAG's state in the modem, which is never a voice mode here. DMR2YSF (8): a DMR radio
// on a YSF reflector (modem in DMR, YSF network); 8 is no modem mode at all. NXDN2DMR (9): an NXDN radio
// on a DMR talkgroup (modem in NXDN, DMR network); 9 is no modem mode either. DMR2NXDN (10): a DMR radio
// on an NXDN reflector (modem in DMR, NXDN network). YSF2NXDN (11): a C4FM radio in DN on an NXDN reflector
// (modem in YSF, NXDN network). NXDN2YSF (12): an NXDN radio on a YSF reflector (modem in NXDN, YSF network).
// YSF2P25 (13): a C4FM radio in VW on a P25 reflector (modem in YSF, P25 network). P252YSF (14): a P25 radio
// on a YSF reflector (modem in P25, YSF network).
enum : uint8_t {
  MMDVM_MODE_NONE = 0, MMDVM_MODE_DSTAR = 1, MMDVM_MODE_DMR = 2, MMDVM_MODE_YSF = 3,
  MMDVM_MODE_P25 = 4, MMDVM_MODE_NXDN = 5, MMDVM_MODE_YSF2DMR = 6, MMDVM_MODE_M17 = 7,
  MMDVM_MODE_DMR2YSF = 8, MMDVM_MODE_NXDN2DMR = 9, MMDVM_MODE_DMR2NXDN = 10,
  MMDVM_MODE_YSF2NXDN = 11, MMDVM_MODE_NXDN2YSF = 12, MMDVM_MODE_YSF2P25 = 13, MMDVM_MODE_P252YSF = 14,
  MMDVM_MODE_COUNT = 15
};

// The mode the modem itself runs for a (cross) mode: SET_CONFIG enable bit and SET_MODE
inline uint8_t mmdvmModemMode(uint8_t mode) {
  return mode == MMDVM_MODE_YSF2DMR    ? MMDVM_MODE_YSF
         : mode == MMDVM_MODE_DMR2YSF  ? MMDVM_MODE_DMR
         : mode == MMDVM_MODE_DMR2NXDN ? MMDVM_MODE_DMR
         : mode == MMDVM_MODE_NXDN2DMR ? MMDVM_MODE_NXDN
         : mode == MMDVM_MODE_YSF2NXDN ? MMDVM_MODE_YSF
         : mode == MMDVM_MODE_NXDN2YSF ? MMDVM_MODE_NXDN
         : mode == MMDVM_MODE_YSF2P25  ? MMDVM_MODE_YSF
         : mode == MMDVM_MODE_P252YSF  ? MMDVM_MODE_P25
                                       : mode;
}

// Enable bit of a mode in SET_CONFIG byte 1 (MMDVM_HS: D-Star 0x01 ... NXDN 0x10, POCSAG 0x20, M17
// 0x40). A cross mode has its own bit above the byte (0x100) only for the masks of implemented modes:
// it is never sent to the modem, SET_CONFIG uses mmdvmModeBit(mmdvmModemMode(mode)).
inline uint16_t mmdvmModeBit(uint8_t mode) {
  switch (mode) {
    case MMDVM_MODE_DSTAR: return 0x01;
    case MMDVM_MODE_DMR:   return 0x02;
    case MMDVM_MODE_YSF:   return 0x04;
    case MMDVM_MODE_P25:   return 0x08;
    case MMDVM_MODE_NXDN:  return 0x10;
    case MMDVM_MODE_M17:   return 0x40;   // MMDVM_HS 1.6+ (SerialPort.cpp: data[1] & 0x40)
    case MMDVM_MODE_YSF2DMR: return 0x100;
    case MMDVM_MODE_DMR2YSF: return 0x200;
    case MMDVM_MODE_NXDN2DMR: return 0x400;
    case MMDVM_MODE_DMR2NXDN: return 0x800;
    case MMDVM_MODE_YSF2NXDN: return 0x1000;
    case MMDVM_MODE_NXDN2YSF: return 0x2000;
    case MMDVM_MODE_YSF2P25: return 0x4000;
    case MMDVM_MODE_P252YSF: return 0x8000;   // the last free bit of the uint16 masks
    default:               return 0x00;
  }
}
static const uint8_t MMDVM_POCSAG_BIT = 0x20;

// Bit of a modem mode in the "enabled modes" byte (3) of the GET_STATUS reply. Same as SET_CONFIG
// except M17, which MMDVM_HS reports as 0x80 (SerialPort.cpp getStatus). From fernandofatech's CE fork.
inline uint8_t mmdvmStatusModeBit(uint8_t modemMode) {
  return modemMode == MMDVM_MODE_M17 ? 0x80 : (uint8_t)(mmdvmModeBit(modemMode) & 0xFF);
}

inline const char *mmdvmModeName(uint8_t mode) {    // shown to the user
  static const char *const N[] = {"OFF", "D-STAR", "DMR", "YSF", "P25", "NXDN", "C4FM > DMR", "M17", "DMR > YSF",
                                     "NXDN > DMR", "DMR > NXDN", "C4FM > NXDN", "NXDN > YSF", "C4FM > P25",
                                     "P25 > YSF"};
  return mode < MMDVM_MODE_COUNT ? N[mode] : "?";
}

inline const char *mmdvmModeKey(uint8_t mode) {     // web and JSON
  static const char *const K[] = {"off", "dstar", "dmr", "ysf", "p25", "nxdn", "ysf2dmr", "m17", "dmr2ysf", "nxdn2dmr",
                                  "dmr2nxdn", "ysf2nxdn", "nxdn2ysf", "ysf2p25", "p252ysf"};
  return mode < MMDVM_MODE_COUNT ? K[mode] : "?";
}

// "ysf", "Fusion", "D-Star", "off" ... -> mode number, MMDVM_MODE_NONE when unknown
inline uint8_t mmdvmModeFromName(const char *s) {
  char k[12];
  int n = 0;
  for (; s && *s && n < (int)sizeof(k) - 1; s++)
    if (*s != '-' && *s != '_' && *s != ' ' && *s != '>') k[n++] = (char)tolower((unsigned char)*s);
  k[n] = 0;
  if (!strcmp(k, "dmr")) return MMDVM_MODE_DMR;
  if (!strcmp(k, "ysf") || !strcmp(k, "fusion") || !strcmp(k, "c4fm")) return MMDVM_MODE_YSF;
  if (!strcmp(k, "dstar")) return MMDVM_MODE_DSTAR;
  if (!strcmp(k, "p25")) return MMDVM_MODE_P25;
  if (!strcmp(k, "nxdn")) return MMDVM_MODE_NXDN;
  if (!strcmp(k, "ysf2dmr") || !strcmp(k, "c4fmdmr") || !strcmp(k, "c4fm2dmr")) return MMDVM_MODE_YSF2DMR;
  if (!strcmp(k, "dmr2ysf") || !strcmp(k, "dmrysf") || !strcmp(k, "dmr2c4fm")) return MMDVM_MODE_DMR2YSF;
  if (!strcmp(k, "nxdn2dmr") || !strcmp(k, "nxdndmr")) return MMDVM_MODE_NXDN2DMR;
  if (!strcmp(k, "dmr2nxdn") || !strcmp(k, "dmrnxdn")) return MMDVM_MODE_DMR2NXDN;
  if (!strcmp(k, "ysf2nxdn") || !strcmp(k, "c4fmnxdn") || !strcmp(k, "c4fm2nxdn")) return MMDVM_MODE_YSF2NXDN;
  if (!strcmp(k, "nxdn2ysf") || !strcmp(k, "nxdnysf") || !strcmp(k, "nxdn2c4fm")) return MMDVM_MODE_NXDN2YSF;
  if (!strcmp(k, "ysf2p25") || !strcmp(k, "c4fmp25") || !strcmp(k, "c4fm2p25")) return MMDVM_MODE_YSF2P25;
  if (!strcmp(k, "p252ysf") || !strcmp(k, "p25ysf") || !strcmp(k, "p252c4fm")) return MMDVM_MODE_P252YSF;
  if (!strcmp(k, "m17")) return MMDVM_MODE_M17;
  return MMDVM_MODE_NONE;
}

// Mode at boot. saved = value from NVS (0xFF = never saved), dmrEnabled = the old "DMR on" setting,
// implementedMask = mmdvmModeBit() of every mode this build can run.
inline uint8_t mmdvmChooseBootMode(uint8_t saved, bool dmrEnabled, uint16_t implementedMask) {
  if (saved == MMDVM_MODE_NONE) return MMDVM_MODE_NONE;
  if (saved < MMDVM_MODE_COUNT && (implementedMask & mmdvmModeBit(saved))) return saved;
  return dmrEnabled && (implementedMask & mmdvmModeBit(MMDVM_MODE_DMR)) ? MMDVM_MODE_DMR : MMDVM_MODE_NONE;
}

// Everything SET_CONFIG needs. Per-mode level 0 = use the global TX level.
struct MmdvmConfigInput {
  uint8_t mode = MMDVM_MODE_DMR;   // the one active voice mode (NONE = POCSAG only / idle)
  bool pocsag = false;
  uint8_t txDelay = 10;
  uint8_t colorCode = 1;
  uint8_t globalLevel = 128;
  uint8_t dstarLevel = 0, dmrLevel = 0, ysfLevel = 0, p25Level = 0, nxdnLevel = 0, m17Level = 0, pocsagLevel = 0;
  uint8_t ysfHang = 4, p25Hang = 5, nxdnHang = 5;
  bool ysfLowDev = false;
  uint8_t state = 0xFF;            // modem state to request; 0xFF = the active mode
};

// Fills the 23 data bytes of SET_CONFIG (protocol 1, MMDVM_HS). Returns the length.
inline int mmdvmBuildConfig(const MmdvmConfigInput &in, uint8_t c[23]) {
  memset(c, 0, 23);
  uint8_t g = in.globalLevel;
  c[0] = 0x80 | (in.ysfLowDev ? 0x08 : 0);         // simplex, YSF low deviation
  c[1] = (uint8_t)(mmdvmModeBit(mmdvmModemMode(in.mode)) & 0xFF) | (in.pocsag ? MMDVM_POCSAG_BIT : 0);
  c[2] = in.txDelay;
  c[3] = in.state == 0xFF ? mmdvmModemMode(in.mode) : in.state;
  c[4] = 0xFF;                                     // RX level
  c[5] = 0xFF;                                     // CW ID level
  c[6] = in.colorCode;
  c[7] = 0;                                        // DMR delay
  c[8] = 0;                                        // oscillator offset (not used by MMDVM_HS)
  c[9] = in.dstarLevel ? in.dstarLevel : g;
  c[10] = in.dmrLevel ? in.dmrLevel : g;
  c[11] = in.ysfLevel ? in.ysfLevel : g;
  c[12] = in.p25Level ? in.p25Level : g;
  c[15] = in.nxdnLevel ? in.nxdnLevel : g;
  c[16] = in.ysfHang;
  c[17] = in.pocsagLevel ? in.pocsagLevel : g;
  c[19] = in.p25Hang;
  c[20] = in.nxdnHang;
  c[21] = in.m17Level ? in.m17Level : g;
  return 23;
}

// May one more frame go to the modem? space = free frames from the last status reply,
// sentSince = frames we wrote after that reply, minSpace = keep this many slots free.
inline bool mmdvmPaceAllowed(int space, int sentSince, int minSpace) {
  return space - sentSince >= minSpace;
}
