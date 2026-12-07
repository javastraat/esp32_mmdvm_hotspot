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
 * board_tdisplay_s3.h - LilyGO T-Display-S3 (ESP32-S3, 1.9" ST7789 170x320, 8-bit parallel)
 *                       with an MMDVM_HS modem on the header
 *
 * Display, button, battery and power pins from LilyGO's official T-Display-S3 repository
 * (https://github.com/Xinyuan-LilyGO/T-Display-S3, examples/factory/pin_config.h, MIT license),
 * verified on hardware 2026-12-04 (test-sketches/tdisplay-s3-test). See HARDWARE.md.
 * Modem BOOT0/RESET on 17/18: same as the commercially sold 1.9" TFT devices.
 *
 * This is the BARE board only - no rotary encoder, GPIO 1/2/15 are free. The commercially sold
 * 1.9" TFT hotspot looks identical but wires a rotary encoder to GPIO 1/2 and reuses GPIO 15 for
 * the modem wakeup line: see board_tft_commercial.h for that board's own profile. Sharing one
 * profile between both used to bite us here - a fix for the commercial board's encoder once
 * leaked into this file's own defaults, which would have made a bare LilyGO drive interrupts on
 * two floating pins.
 */

#ifndef BOARD_TDISPLAY_S3_H
#define BOARD_TDISPLAY_S3_H

#include "src/boards/board_profile.h"

inline constexpr BoardProfile BOARD_PROFILE_TDISPLAY_S3 = {
  /* id             */ "tdisplay-s3",
  /* name           */ "LilyGO T-Display-S3 (TFT)",

  /* display        */ BoardDisplay::TftSt7789Parallel,
  /* hasEthernet    */ false,
  /* hasSdCard      */ false,
  /* hasEncoder     */ false,
  /* hasBattery     */ true,

  /* ledPin         */ -1,     // no status LED (GPIO 38 is the backlight)
  /* buttonPin      */ 0,      // BOOT button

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
  /* mmdvmWakeupPin */ -1,     // GPIO 15 is the display power on this board

  /* button2Pin     */ 14,
  /* batteryPin     */ 4,
  /* encoderAPin    */ -1,     // no encoder on a bare LilyGO - see board_tft_commercial.h
  /* encoderBPin    */ -1,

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
};

#endif // BOARD_TDISPLAY_S3_H
