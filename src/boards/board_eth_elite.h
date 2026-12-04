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
 * board_eth_elite.h - Reference hardware: ETH-Elite ESP32-S3 + JumboSPOT (MMDVM_HS) + SSD1306 OLED
 * Pinout: HARDWARE.md, section 1.
 */

#ifndef BOARD_ETH_ELITE_H
#define BOARD_ETH_ELITE_H

#include "src/boards/board_profile.h"

inline constexpr BoardProfile BOARD_PROFILE_ETH_ELITE = {
  /* id             */ "eth-elite",
  /* name           */ "ETH-Elite ESP32-S3 + JumboSPOT (OLED)",

  /* display        */ BoardDisplay::OledSsd1306I2c,
  /* hasEthernet    */ true,
  /* hasSdCard      */ true,
  /* hasEncoder     */ false,
  /* hasBattery     */ false,

  /* ledPin         */ 38,
  /* buttonPin      */ 0,

  /* i2cSdaPin      */ 17,
  /* i2cSclPin      */ 18,
  /* oledI2cAddress */ 0x3C,
  /* oledWidth      */ 128,
  /* oledHeight     */ 64,

  /* spiMisoPin     */ 9,
  /* spiMosiPin     */ 11,
  /* spiSclkPin     */ 10,
  /* sdCsPin        */ 12,

  /* ethMisoPin     */ 47,
  /* ethMosiPin     */ 21,
  /* ethSclkPin     */ 48,
  /* ethCsPin       */ 45,
  /* ethIntPin      */ 14,
  /* ethRstPin      */ -1,
  /* ethAddr        */ 1,

  /* mmdvmRxPin     */ 44,
  /* mmdvmTxPin     */ 43,
  /* mmdvmBootPin   */ 4,
  /* mmdvmResetPin  */ 13,
  /* mmdvmWakeupPin */ 13,

  /* button2Pin     */ -1,
  /* batteryPin     */ -1,
  /* encoderAPin    */ -1,
  /* encoderBPin    */ -1,

  /* tftPowerPin    */ -1,
  /* tftBacklightPin*/ -1,
  /* tftRstPin      */ -1,
  /* tftCsPin       */ -1,
  /* tftDcPin       */ -1,
  /* tftWrPin       */ -1,
  /* tftRdPin       */ -1,
  /* tftDataPins    */ {-1, -1, -1, -1, -1, -1, -1, -1},
  /* tftWidth       */ 0,
  /* tftHeight      */ 0,
  /* tftColOffset   */ 0,
  /* tftRotation    */ 0,
};

#endif // BOARD_ETH_ELITE_H
