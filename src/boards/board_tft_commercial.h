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
 * board_tft_commercial.h - Commercially sold 1.9" TFT hotspot (ESP32-S3, ST7789 170x320,
 *                           8-bit parallel), sold by third parties without our permission.
 *
 * A LilyGO T-Display-S3 design with an MMDVM modem and a rotary encoder added, GPIO 15 reused
 * for the modem wakeup line. See HARDWARE.md ("Commercially sold 1.9" TFT version") for the
 * full comparison against the bare LilyGO board (board_tdisplay_s3.h), which this file was
 * split out of: that board has no encoder and GPIO 15/1/2 are free pins there, so baking this
 * board's encoder/wakeup pins into the shared profile risked floating-pin interrupt noise on
 * a bare LilyGO.
 */

#ifndef BOARD_TFT_COMMERCIAL_H
#define BOARD_TFT_COMMERCIAL_H

#include "src/boards/board_profile.h"

inline constexpr BoardProfile BOARD_PROFILE_TFT_COMMERCIAL = {
  /* id             */ "tft-commercial",
  /* name           */ "1.9\" TFT Hotspot (commercial board)",

  /* display        */ BoardDisplay::TftSt7789Parallel,
  /* hasEthernet    */ false,
  /* hasSdCard      */ false,
  /* hasEncoder     */ true,
  /* hasBattery     */ true,

  /* ledPin         */ -1,     // no status LED (GPIO 38 is the backlight)
  /* buttonPin      */ 0,      // BOOT button / encoder push

  /* i2cSdaPin      */ -1,
  /* i2cSclPin      */ -1,
  /* oledI2cAddress */ 0x3C,
  /* oledWidth      */ 128,
  /* oledHeight     */ 64,

  /* spiMisoPin     */ -1,
  /* spiMosiPin     */ -1,
  /* spiSclkPin     */ -1,
  /* sdCsPin        */ -1,

  /* ethMisoPin     */ -1,
  /* ethMosiPin     */ -1,
  /* ethSclkPin     */ -1,
  /* ethCsPin       */ -1,
  /* ethIntPin      */ -1,
  /* ethRstPin      */ -1,
  /* ethAddr        */ 1,

  /* mmdvmRxPin     */ 44,
  /* mmdvmTxPin     */ 43,
  /* mmdvmBootPin   */ 17,
  /* mmdvmResetPin  */ 18,
  /* mmdvmWakeupPin */ 15,     // same net as tftPowerPin below (GPIO 15 does double duty on this board)

  /* button2Pin     */ 14,     // not wired on this board, kept for profile compatibility
  /* batteryPin     */ 4,
  /* encoderAPin    */ 2,
  /* encoderBPin    */ 1,

  /* tftPowerPin    */ 15,
  /* tftBacklightPin*/ 38,
  /* tftRstPin      */ 5,
  /* tftCsPin       */ 6,
  /* tftDcPin       */ 7,
  /* tftWrPin       */ 8,
  /* tftRdPin       */ 9,
  /* tftDataPins    */ {39, 40, 41, 42, 45, 46, 47, 48},
  /* tftWidth       */ 170,
  /* tftHeight      */ 320,
  /* tftColOffset   */ 35,
  /* tftRotation    */ 1,
  /* tftFlipDefault */ true,    // this board's panel is mounted inverted (fresh-NVS default)
};

#endif // BOARD_TFT_COMMERCIAL_H
