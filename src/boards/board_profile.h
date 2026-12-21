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
 * board_profile.h - Description of a supported hardware board
 *
 * Every supported board has one BoardProfile (src/boards/board_<name>.h) with its
 * capabilities and its default pins. The pins are defaults only: the firmware stores
 * the actual pins in NVS and they can be changed in the web UI (Hardware Settings).
 * See HARDWARE.md for the pinouts.
 */

#ifndef BOARD_PROFILE_H
#define BOARD_PROFILE_H

enum class BoardDisplay {
  None,
  OledSsd1306I2c,     // SSD1306 128x64 OLED on I2C
  TftSt7789Parallel   // ST7789 170x320 TFT on the 8-bit parallel (i80) bus
};

struct BoardProfile {
  // Identity
  const char*  id;              // short, stable ID, e.g. "eth-elite"
  const char*  name;            // human-readable name

  // Capabilities
  BoardDisplay display;
  bool         hasEthernet;     // W5500 SPI Ethernet
  bool         hasSdCard;
  bool         hasEncoder;      // rotary encoder
  bool         hasBattery;      // battery voltage measurement

  // Status LED and button
  int ledPin;
  int buttonPin;

  // OLED (I2C)
  int i2cSdaPin;
  int i2cSclPin;
  int oledI2cAddress;
  int oledWidth;
  int oledHeight;

  // SD card (SPI)
  int spiMisoPin;
  int spiMosiPin;
  int spiSclkPin;
  int sdCsPin;

  // Ethernet (W5500, SPI)
  int ethMisoPin;
  int ethMosiPin;
  int ethSclkPin;
  int ethCsPin;
  int ethIntPin;
  int ethRstPin;                // -1 = not connected
  int ethAddr;

  // MMDVM modem
  int mmdvmRxPin;               // ESP32 RX from modem TX
  int mmdvmTxPin;               // ESP32 TX to modem RX
  int mmdvmBootPin;             // STM32 BOOT0
  int mmdvmResetPin;            // STM32 NRST
  int mmdvmWakeupPin;

  // --- Added for TFT boards. -1 = not present. Every profile must set these explicitly
  //     (an omitted field would become 0, which is a real GPIO).
  int button2Pin;               // second button (next screen)
  int batteryPin;               // battery voltage ADC (1:2 divider)
  int encoderAPin;              // rotary encoder
  int encoderBPin;

  // TFT, 8-bit parallel (i80) bus
  int tftPowerPin;              // display power enable (HIGH = on)
  int tftBacklightPin;
  int tftRstPin;
  int tftCsPin;
  int tftDcPin;
  int tftWrPin;
  int tftRdPin;
  int tftDataPins[8];           // D0..D7
  int tftWidth;                 // native panel size (portrait)
  int tftHeight;
  int tftColOffset;             // panel column offset
  int tftRotation;              // Arduino_GFX rotation (1 = landscape)
  bool tftFlipDefault;          // default for NVS "tft_flip": true = panel mounted inverted
                                // (the commercial 1.9" board is). Omitted = false, safe here
                                // (unlike the int pin fields above).
};

#endif // BOARD_PROFILE_H
