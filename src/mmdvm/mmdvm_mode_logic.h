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
 */
#pragma once
#include <stdint.h>
#include <string.h>
#include <ctype.h>

// Mode numbers = the MMDVM modem's own mode numbers (SET_MODE, status byte "state")
enum : uint8_t {
  MMDVM_MODE_NONE = 0, MMDVM_MODE_DSTAR = 1, MMDVM_MODE_DMR = 2, MMDVM_MODE_YSF = 3,
  MMDVM_MODE_P25 = 4, MMDVM_MODE_NXDN = 5,
  // 6 is POCSAG in the modem (not a voice mode, it runs next to one), so M17 is 7 like STATE_M17
  MMDVM_MODE_M17 = 7, MMDVM_MODE_COUNT = 8
};

// Enable bit of a mode in SET_CONFIG byte 1 (and in the "modes" byte of the status reply)
inline uint8_t mmdvmModeBit(uint8_t mode) {
  switch (mode) {
    case MMDVM_MODE_DSTAR: return 0x01;
    case MMDVM_MODE_DMR:   return 0x02;
    case MMDVM_MODE_YSF:   return 0x04;
    case MMDVM_MODE_P25:   return 0x08;
    case MMDVM_MODE_NXDN:  return 0x10;
    case MMDVM_MODE_M17:   return 0x40;   // MMDVM_HS 1.6+ (SerialPort.cpp: data[1] & 0x40)
    default:               return 0x00;
  }
}
static const uint8_t MMDVM_POCSAG_BIT = 0x20;

// Bit of a mode in the "enabled modes" byte (3) of the GET_STATUS reply. Same as SET_CONFIG except
// M17, which MMDVM_HS reports as 0x80 (SerialPort.cpp getStatus). From fernandofatech's CE fork.
inline uint8_t mmdvmStatusModeBit(uint8_t mode) {
  return mode == MMDVM_MODE_M17 ? 0x80 : mmdvmModeBit(mode);
}

inline const char *mmdvmModeName(uint8_t mode) {    // shown to the user
  static const char *const N[] = {"OFF", "D-STAR", "DMR", "YSF", "P25", "NXDN", "?", "M17"};
  return mode < MMDVM_MODE_COUNT ? N[mode] : "?";
}

inline const char *mmdvmModeKey(uint8_t mode) {     // web and JSON
  static const char *const K[] = {"off", "dstar", "dmr", "ysf", "p25", "nxdn", "?", "m17"};
  return mode < MMDVM_MODE_COUNT ? K[mode] : "?";
}

// "ysf", "Fusion", "D-Star", "off" ... -> mode number, MMDVM_MODE_NONE when unknown
inline uint8_t mmdvmModeFromName(const char *s) {
  char k[12];
  int n = 0;
  for (; s && *s && n < (int)sizeof(k) - 1; s++)
    if (*s != '-' && *s != '_' && *s != ' ') k[n++] = (char)tolower((unsigned char)*s);
  k[n] = 0;
  if (!strcmp(k, "dmr")) return MMDVM_MODE_DMR;
  if (!strcmp(k, "ysf") || !strcmp(k, "fusion") || !strcmp(k, "c4fm")) return MMDVM_MODE_YSF;
  if (!strcmp(k, "dstar")) return MMDVM_MODE_DSTAR;
  if (!strcmp(k, "p25")) return MMDVM_MODE_P25;
  if (!strcmp(k, "nxdn")) return MMDVM_MODE_NXDN;
  if (!strcmp(k, "m17")) return MMDVM_MODE_M17;
  return MMDVM_MODE_NONE;
}

// Mode at boot. saved = value from NVS (0xFF = never saved), dmrEnabled = the old "DMR on" setting,
// implementedMask = mmdvmModeBit() of every mode this build can run.
inline uint8_t mmdvmChooseBootMode(uint8_t saved, bool dmrEnabled, uint8_t implementedMask) {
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
  uint8_t dstarLevel = 0, dmrLevel = 0, ysfLevel = 0, p25Level = 0, nxdnLevel = 0, pocsagLevel = 0, m17Level = 0;
  uint8_t ysfHang = 4, p25Hang = 5, nxdnHang = 5;
  bool ysfLowDev = false;
  uint8_t state = 0xFF;            // modem state to request; 0xFF = the active mode
};

// Fills the 23 data bytes of SET_CONFIG (protocol 1, MMDVM_HS). Returns the length.
inline int mmdvmBuildConfig(const MmdvmConfigInput &in, uint8_t c[23]) {
  memset(c, 0, 23);
  uint8_t g = in.globalLevel;
  c[0] = 0x80 | (in.ysfLowDev ? 0x08 : 0);         // simplex, YSF low deviation
  c[1] = mmdvmModeBit(in.mode) | (in.pocsag ? MMDVM_POCSAG_BIT : 0);
  c[2] = in.txDelay;
  c[3] = in.state == 0xFF ? in.mode : in.state;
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
  c[21] = in.m17Level ? in.m17Level : g;           // M17
  return 23;
}

// May one more frame go to the modem? space = free frames from the last status reply,
// sentSince = frames we wrote after that reply, minSpace = keep this many slots free.
inline bool mmdvmPaceAllowed(int space, int sentSince, int minSpace) {
  return space - sentSince >= minSpace;
}
