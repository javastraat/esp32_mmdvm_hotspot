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
 * board_s3_oled.h - Generic ESP32-S3 devkit + MMDVM_HS hotspot board (with OLED), no Ethernet/SD
 *
 * Same OLED (17/18 I2C), modem UART (43/44) AND BOOT0/RESET (4/13) pins as ETH-Elite, since this
 * is the same module/pin layout with the W5500 Ethernet chip just not populated. An early wiring
 * diagram for this board only showed the 4-wire UART (5V0/RXD/TXD/GND), but ETH-Elite and the
 * eBay/commercial TFT boards have both shown BOOT0/RESET need to be actually connected, not left
 * floating — so this profile follows that, not the diagram. Pins are NVS defaults only and can be
 * changed in Hardware Settings if your wiring differs.
 */

#ifndef BOARD_S3_OLED_H
#define BOARD_S3_OLED_H

#include "src/boards/board_profile.h"

inline constexpr BoardProfile BOARD_PROFILE_S3_OLED = {
// The same id as the marker in the update files (src/system/fw_board_check.cpp checks that at compile time)
#if defined(BOARD_S3_OLED_8MB_OPI)
  /* id             */ "s3-oled-8mb-opi",
#elif defined(BOARD_S3_OLED_8MB)
  /* id             */ "s3-oled-8mb",
#elif defined(BOARD_S3_OLED_16MB_OPI)
  /* id             */ "s3-oled-16mb-opi",
#else
  /* id             */ "s3-oled-16mb",
#endif
  /* name           */ "ESP32-S3 DevKit + MMDVM Hotspot (OLED, no Ethernet/SD)",

  /* display        */ BoardDisplay::OledSsd1306I2c,
  /* hasEthernet    */ false,
  /* hasSdCard      */ false,
  /* hasEncoder     */ false,
  /* hasBattery     */ false,

  /* ledPin         */ 38,
  /* buttonPin      */ 0,

  /* i2cSdaPin      */ 17,
  /* i2cSclPin      */ 18,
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

#endif // BOARD_S3_OLED_H
