# Hardware

This document describes the hardware this firmware runs on, with all GPIO assignments.

1. [Reference hardware: ETH-Elite + JumboSPOT](#1-reference-hardware-eth-elite--jumbospot), the setup this project is developed and tested on.
2. [Commercially sold 1.9" TFT version](#2-commercially-sold-19-tft-version), sold by third parties without our permission. The standard (OLED) firmware does not work on it; fully supported with its own dedicated build.
3. [GPIO comparison](#3-gpio-comparison), side by side, with the conflicts.
4. [Generic ESP32-S3 devkit + MMDVM board](#4-generic-esp32-s3-devkit--mmdvm-board), a bare devkit wired to a separate MMDVM modem board yourself — experimental, tested with both Quad and Octal PSRAM on 16 MB flash boards.

Which firmware goes on which board:

| Board | Web flasher choice | Update file (Firmware page) |
|---|---|---|
| ETH-Elite + JumboSPOT | ETH-Elite | `firmware/update.bin` |
| LilyGO T-Display-S3 + MMDVM_HS modem (bare board, no encoder) | LilyGO | `firmware/update_tft.bin` |
| Commercially sold 1.9" TFT hotspot | 1.9" TFT hotspot | `firmware/update_tft_commercial.bin` |
| Generic ESP32-S3 devkit + MMDVM board, 16 MB flash | ESP32-S3 devkit, 16 MB, Quad PSRAM | `firmware/update_s3_oled_16mb.bin` |
| Generic ESP32-S3 devkit + MMDVM board, 16 MB flash, Octal PSRAM | ESP32-S3 devkit, 16 MB, Octal PSRAM | `firmware/update_s3_oled_16mb_opi.bin` |
| Generic ESP32-S3 devkit + MMDVM board, 8 MB flash | ESP32-S3 devkit, 8 MB, Quad PSRAM | `firmware/update_s3_oled_8mb.bin` |
| Generic ESP32-S3 devkit + MMDVM board, 8 MB flash, Octal PSRAM | ESP32-S3 devkit, 8 MB, Octal PSRAM | `firmware/update_s3_oled_8mb_opi.bin` |

Install over USB with the [web flasher](https://javastraat.github.io/esp32_mmdvm_hotspot/); the written guide is [FLASH-TFT.md](FLASH-TFT.md).

All pins in the official firmware can be changed in the web interface (**Hardware Settings**). The values below are the defaults from [include/config.h](include/config.h).

---

## 1. Reference hardware: ETH-Elite + JumboSPOT

### Components

| Part | Details |
|---|---|
| ESP32 board | ETH-Elite ESP32-S3 board |
| MCU | ESP32-S3, dual-core Xtensa LX7, 240 MHz |
| Flash / PSRAM | 16 MB flash, OPI PSRAM |
| Ethernet | W5500 (SPI), optional; can run alongside WiFi |
| Modem | JumboSPOT MMDVM_HS-compatible hotspot board, ADF7021 RF chip, STM32 MCU, 14.7456 MHz clock |
| Modem firmware | MMDVM_HS_Hat v1.6.1 or v1.6.6 (GPL, see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)); v1.5.2 is also supported |
| Display | SSD1306 OLED, 128×64, I2C (address 0x3C) |
| Storage | microSD card (SPI), optional |

### Build settings

| Setting | Value |
|---|---|
| Board (FQBN) | `esp32:esp32:mmdvm` (custom board, installed with `install-boards.sh`) |
| Arduino core | arduino-esp32 3.3.x (ESP-IDF 5.5). Not compatible with 4.0 |
| Partition scheme | `ethelite_16MB`: 2 × 7.9 MB OTA app slots + 192 KB SPIFFS ([boards/ethelite_16MB.csv](boards/ethelite_16MB.csv)) |
| Flash mode | DIO, 80 MHz |
| PSRAM | OPI |

### GPIO assignment

| GPIO | Function | Direction | Notes |
|---|---|---|---|
| 0 | Button | in (pull-up) | OLED on/off, long press = CW ID, triple-press at boot = recovery reset |
| 4 | MMDVM BOOT0 | out | Puts the modem's STM32 into its bootloader (modem firmware flashing) |
| 9 | SD MISO | in | SPI bus for the SD card |
| 10 | SD SCLK | out | |
| 11 | SD MOSI | out | |
| 12 | SD CS | out | |
| 13 | MMDVM RESET / wakeup | out | Modem reset; also used as wake-up line |
| 14 | ETH INT | in | W5500 interrupt |
| 17 | OLED SDA | I2C | |
| 18 | OLED SCL | I2C | |
| 21 | ETH MOSI | out | W5500 SPI |
| 38 | Status LED | out | |
| 43 | MMDVM TX | out | ESP32 → modem RX (UART, Serial2) |
| 44 | MMDVM RX | in | Modem TX → ESP32 (UART, Serial2) |
| 45 | ETH CS | out | W5500 SPI |
| 47 | ETH MISO | in | W5500 SPI |
| 48 | ETH SCLK | out | W5500 SPI |
| – | ETH RESET | – | Not connected (`-1`) |

### Modem connection

| Signal | ESP32 GPIO | Modem side | Raspberry Pi header (MMDVM_HS hat) |
|---|---|---|---|
| UART TX → modem RX | 43 | STM32 USART RX | pin 8 (GPIO14 / TXD) |
| UART RX ← modem TX | 44 | STM32 USART TX | pin 10 (GPIO15 / RXD) |
| BOOT0 | 4 | STM32 BOOT0 | pin 38 (GPIO20) |
| RESET | 13 | STM32 NRST | pin 40 (GPIO21) |
| 3.3 V / 5 V, GND | – | power | pins 1/2/4 and 6 |

The Raspberry Pi column is the standard MMDVM_HS hat wiring, for reference when connecting a hat to the ESP32.

UART settings: 115200 baud, 8N1. RX, TX and PTT inversion are off by default.

### Radio defaults

| Setting | Default |
|---|---|
| DMR RX / TX frequency | 434.000 MHz (simplex) |
| POCSAG frequency | 439.9875 MHz |
| RF power | 100 % |
| TX delay / RX level / TX level | 20 / 128 / 128 |

---

## 2. Commercially sold 1.9" TFT version

> **Sold by third parties without our permission**, but now fully supported with its own dedicated build (`board_tft_commercial.h`, env `tft-commercial`) - correct knob, modem and screen pins out of the box. Installing the *standard (OLED)* official firmware, also through the update button in the web interface, still makes the display go dark, because that build assigns the display's GPIOs to other functions - use the TFT-commercial build instead. See [MANUFACTURER-NOTE.md](MANUFACTURER-NOTE.md). How to install it over USB is in [FLASH-TFT.md](FLASH-TFT.md).

The details below were determined from the device's factory settings (NVS) and the factory firmware `20260801_DMR_BETA`. Physical details of the board have not been verified by us.

### Components

| Part | Details |
|---|---|
| Board marking | "JumboSPOT ESP32 V1.0" |
| Module | ESP32-S3-WROOM-1 N16R8: 16 MB flash, 8 MB OPI PSRAM |
| Layout | Same pinout as the LilyGO T-Display-S3 |
| Display | 1.9" ST7789 colour TFT, 170×320, **8-bit parallel (Intel 8080)** interface, not SPI |
| Modem | MMDVM_HS_Hat-compatible, simplex, firmware v1.5.2 |
| Input | Rotary encoder with push button |
| Power | Built-in lithium battery, voltage measured on GPIO 4 |
| Storage | No SD card (disabled in the factory firmware) |
| Ethernet | None (disabled in the factory settings) |

### Build of the factory firmware

| Setting | Value |
|---|---|
| Arduino core | arduino-esp32 3.3.3 (ESP-IDF 5.5.1) |
| Display library | TFT_eSPI, 8-bit parallel ST7789 driver |
| Partition scheme | app0 6 MB + app1 6 MB (OTA), ~3.9 MB SPIFFS, 64 KB coredump (`tft_16MB.csv`) |

### GPIO assignment

| GPIO | Function | Direction | Notes |
|---|---|---|---|
| 0 | Encoder push button | in (pull-up) | Interrupt on change; also the BOOT button |
| 1 | Encoder B | in (pull-up) | Interrupt on change |
| 2 | Encoder A | in (pull-up) | Interrupt on change |
| 4 | Battery voltage | analog in | |
| 5 | LCD RESET | out | |
| 6 | LCD CS | out | |
| 7 | LCD DC (RS) | out | |
| 8 | LCD WR | out | |
| 9 | LCD RD | out | Held high |
| 15 | MMDVM wakeup | out | (On a LilyGO T-Display-S3 this pin switches the LCD power) |
| 17 | MMDVM BOOT0 | out | |
| 18 | MMDVM RESET | out | |
| 38 | LCD backlight | out | Also set as "LED pin" in the settings |
| 39 | LCD D0 | out | |
| 40 | LCD D1 | out | |
| 41 | LCD D2 | out | |
| 42 | LCD D3 | out | |
| 43 | MMDVM TX | out | ESP32 → modem RX, 115200 baud |
| 44 | MMDVM RX | in | Modem TX → ESP32 |
| 45 | LCD D4 | out | |
| 46 | LCD D5 | out | |
| 47 | LCD D6 | out | |
| 48 | LCD D7 | out | |

### Display initialisation (ST7789, 170×320)

Reset: HIGH, 5 ms, LOW, 20 ms, HIGH, 150 ms. Then:

| Command | Data | Meaning |
|---|---|---|
| 0x11 | – | Sleep out, wait 120 ms |
| 0x13 | – | Normal display mode |
| 0x36 | 0x00 | Memory access control |
| 0x3A | 0x55 | 16-bit colour (RGB565), wait 10 ms |
| 0xB2 | 0B 0B 00 33 33 | Porch control |
| 0xB7 | 75 | Gate control |
| 0xBB | 28 | VCOM |
| 0xC0 | 2C | LCM control |
| 0xC2 | 01 | VDV/VRH enable |
| 0xC3 | 1F | VRH |
| 0xC6 | 13 | Frame rate |
| 0xD0 | A7 | Power control |
| 0xD0 | A4 A1 | Power control |
| 0xD6 | A1 | |
| 0xE0 | F0 05 0A 06 06 03 2B 32 43 36 11 10 2B 32 | Positive gamma |
| 0xE1 | F0 08 0C 0B 09 24 2B 22 43 38 15 16 2F 37 | Negative gamma |
| 0x29 | – | Display on, wait 120 ms; backlight on (GPIO 38) |
| 0x21 | – | Display inversion on |

Rotation 3 (landscape).

### Comparison with the LilyGO T-Display-S3

Checked on 2026-12-04 against LilyGO's official repository
[Xinyuan-LilyGO/T-Display-S3](https://github.com/Xinyuan-LilyGO/T-Display-S3) (MIT license):
`examples/factory/pin_config.h`, `lib/TFT_eSPI/User_Setups/Setup206_LilyGo_T_Display_S3.h` and
`lib/TFT_eSPI/TFT_Drivers/ST7789_Init.h` (`INIT_SEQUENCE_3`, "TTGO ESP32 S3 T-Display").

- **Display pins:** identical (D0–D7, CS, DC, WR, RD, RESET, backlight).
- **Display init sequence:** identical, command for command, including all values and delays. The commercial
  firmware uses LilyGO's TFT_eSPI setup unchanged.

Differences are outside the display:

| GPIO | LilyGO T-Display-S3 | Commercial 1.9" TFT device |
|---|---|---|
| 1, 2 | free | Rotary encoder B, A |
| 14 | Button 2 | not used |
| 15 | `PIN_POWER_ON`: must be HIGH for the display on battery power | MMDVM wakeup |
| 16, 21 | Touch INT / RESET (touch version) | not used |
| 17, 18 | I2C SCL / SDA (touch version) | MMDVM BOOT0 / RESET |
| 11, 12, 13 | SD card on the expansion header (CLK, D0, CMD) | not used |

So the commercial device is a T-Display-S3 design with an MMDVM modem and a rotary encoder added, and
GPIO 15 reused for the modem.

### Factory settings

| Setting | Value |
|---|---|
| Firmware | `20260801_DMR_BETA` |
| Callsign / DMR ID | `NOCALL` / 0 |
| Frequency | 434.000 MHz |
| WiFi AP | `MMDVM-Setup` / `mmdvm1234` |
| Web login | `admin` / `pi-star` |
| OLED / SD / Ethernet | off / off / off |

---

## 3. GPIO comparison

| GPIO | Reference hardware (ETH-Elite + JumboSPOT) | 1.9" TFT version | Conflict |
|---|---|---|---|
| 0 | Button | Encoder push | – (both a button) |
| 1 | – | Encoder B | – |
| 2 | – | Encoder A | – |
| 4 | MMDVM BOOT0 | Battery voltage | **yes** |
| 5 | – | LCD RESET | – |
| 6 | – | LCD CS | – |
| 7 | – | LCD DC | – |
| 8 | – | LCD WR | – |
| 9 | SD MISO | LCD RD | **yes** |
| 10 | SD SCLK | – | – |
| 11 | SD MOSI | – | – |
| 12 | SD CS | – | – |
| 13 | MMDVM RESET / wakeup | – | – |
| 14 | ETH INT | – | – |
| 15 | – | MMDVM wakeup | – |
| 17 | OLED SDA | MMDVM BOOT0 | **yes** |
| 18 | OLED SCL | MMDVM RESET | **yes** |
| 21 | ETH MOSI | – | – |
| 38 | Status LED | LCD backlight | – (both just switched on) |
| 39–42 | – | LCD D0–D3 | – |
| 43 | MMDVM TX | MMDVM TX | – (same) |
| 44 | MMDVM RX | MMDVM RX | – (same) |
| 45 | ETH CS | LCD D4 | **yes** |
| 46 | – | LCD D5 | – |
| 47 | ETH MISO | LCD D6 | **yes** |
| 48 | ETH SCLK | LCD D7 | **yes** |

**What this means:** with the official firmware on a TFT device, the modem's BOOT0/RESET lines (17/18) are driven as I2C for an OLED that isn't there, GPIO 4 (battery) is driven as modem BOOT0, and nothing drives the display, so it stays dark. Supporting the TFT version needs a separate hardware profile with its own pin set, display driver and OTA update files.

---

## 4. Generic ESP32-S3 devkit + MMDVM board

> **Experimental.** The 16 MB Quad build booted on a LilyGO T8-S3, sold as N16R8 but with Quad PSRAM.
> A contributor (wendells01) successfully tested the `s3-oled-16mb-opi` build on an ESP32-S3 N16R8 with
> 16 MB flash and 8 MB Octal PSRAM.
> The new OPI update path still needs a hardware test. Both 8 MB flash variants remain untested.

For a ham who has a bare ESP32-S3 devkit (no integrated display/modem/Ethernet like ETH-Elite) and
wires it to a separate MMDVM hotspot board themselves. Same OLED and modem UART/BOOT0/RESET pins as
ETH-Elite, since it's the same module/pin layout with the W5500 Ethernet chip and SD card just not
populated.

### Components

| Part | Details |
|---|---|
| ESP32 board | Generic ESP32-S3 devkit (two USB ports: native USB + UART bridge), e.g. diymore ESP32-S3 DevKitC-1 |
| MCU | ESP32-S3, dual-core Xtensa LX7, 240 MHz |
| Flash / PSRAM | 16 or 8 MB flash, with Quad or Octal PSRAM |
| Ethernet | None |
| Modem | MMDVM_HS-compatible hotspot board, wired externally (not on the same PCB) |
| Display | SSD1306 OLED, 128×64, I2C (address 0x3C) |
| Storage | None (no SD card) |

### Build settings

| Setting | Value |
|---|---|
| Board (FQBN) | `esp32:esp32:mmdvm` (same custom board definition as ETH-Elite) |
| PlatformIO env | `s3-oled-16mb` or `s3-oled-8mb` (Quad), `s3-oled-16mb-opi` or `s3-oled-8mb-opi` (Octal) |
| Partition scheme | `s3_oled_16MB.csv` / `s3_oled_8MB.csv`: 16 MB: 6 MB + 6 MB OTA app slots, ~3.9 MB LittleFS; 8 MB: 3 MB + 3 MB, ~1.9 MB LittleFS; 64 KB coredump on both ([boards/](boards/)) |
| Flash mode | QIO for Quad PSRAM builds, DIO for the Octal PSRAM builds, 80 MHz |
| PSRAM | Quad (QSPI) or Octal (OPI) |

### GPIO assignment

Identical to [ETH-Elite's](#1-reference-hardware-eth-elite--jumbospot) OLED and modem pins; no Ethernet or SD pins are used.

| GPIO | Function | Direction | Notes |
|---|---|---|---|
| 0 | Button | in (pull-up) | OLED on/off, long press = CW ID, triple-press at boot = recovery reset |
| 4 | MMDVM BOOT0 | out | Puts the modem's STM32 into its bootloader (modem firmware flashing) |
| 13 | MMDVM RESET / wakeup | out | Modem reset; also used as wake-up line |
| 17 | OLED SDA | I2C | |
| 18 | OLED SCL | I2C | |
| 38 | Status LED | out | Carried over from ETH-Elite as a starting default; confirm against your devkit's actual onboard LED |
| 43 | MMDVM TX | out | ESP32 → modem RX (UART, Serial2) |
| 44 | MMDVM RX | in | Modem TX → ESP32 (UART, Serial2) |

### Modem connection

Same as [ETH-Elite's](#modem-connection): UART TX→RX crossed on 43/44, BOOT0 on 4, RESET on 13, shared GND, modem powered from its own regulated 5V supply (not from the ESP32's 5V rail). 115200 baud, 8N1.

### Choosing the firmware and updating it

Check the module specifications for both flash size and PSRAM type. Boards sold as
N16R8 can have Quad or Octal PSRAM: the name alone does not tell, we have seen both. A board with
16 MB flash and **Octal** PSRAM needs `s3-oled-16mb-opi`, one with **Quad** PSRAM needs `s3-oled-16mb`.
With 8 MB flash that is `s3-oled-8mb-opi` (Octal, usually sold as N8R8) or `s3-oled-8mb` (Quad, usually sold as N8R2).
The flash mode alone does not tell you how the PSRAM is connected. If the board does not start, or reports
`PSRAM chip is not connected, or wrong PSRAM line mode`, install the other build for the same flash size. Running without PSRAM can leave too little internal RAM for TLS and UniversalMesh.

The 8 MB and 16 MB flash builds use different flash/cache driver settings and are not interchangeable.
Each web flasher choice has its own OTA file and board marker. Earlier local 16 MB OPI builds shared
the Quad marker (`s3-oled-16mb`) and could download Quad firmware. Save your settings and install the
16 MB Octal build over USB once to get the `s3-oled-16mb-opi` marker. Subsequent stable and beta updates
use the dedicated OPI files.

The first 8 MB builds (December 2026) called themselves `s3-oled-16mb` and refuse their own updates. Save your settings
and install the 8 MB build over USB once. **Do not** upload a 16 MB file on such a board: it is accepted, but it is
for another flash size. Later updates work over Wi-Fi again.
