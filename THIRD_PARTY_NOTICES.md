# Third-Party Notices

The ESP32 MMDVM Hotspot software is licensed under the terms in [LICENSE](LICENSE).
The components below are **not** covered by that license. They remain under
their own licenses, and their copyright notices must be kept.

## Bundled in this repository

### MMDVM / MMDVM_HS modem firmware binaries — `firmware/mmdvm/*.bin`

Firmware for the separate MMDVM modem chip (STM32), offered for flashing to
the modem from the web interface. These are independent programs, not part of
the ESP32 firmware.

- Authors: Jonathan Naylor (G4KLX), Andy Uribe (CA6JAU) and contributors
- License: GNU General Public License v2.0 or later
- Source code:
  - https://github.com/juribeparada/MMDVM_HS
  - https://github.com/g4klx/MMDVM

### WireGuard for ESP32 — `src/wireguard/`

- Copyright (c) 2021 Daniel Hope (www.floorsense.nz)
- ESP32 Arduino port by Kenta Ida
- License: BSD 3-Clause (full text in the source file headers)

### X25519 — `src/wireguard/crypto/refc/x25519.*`

- Copyright (c) 2015-2016 Cryptography Research, Inc.
- License: MIT (see `src/wireguard/crypto/refc/x25519-license.txt`)

### Poly1305-donna — `src/wireguard/crypto/refc/poly1305-donna*`

- Andrew Moon
- License: MIT or public domain

### UniversalMesh — `lib/UniversalMesh/`, `lib/UniversalMeshCoordinator/`

ESP-NOW mesh networking library.

- Copyright 2026 johestephan
- License: Apache License 2.0 (https://www.apache.org/licenses/LICENSE-2.0)
- Source code: https://github.com/johestephan/UniversalMesh

### LilyGO T-Display-S3 pins and panel initialisation — `src/boards/board_tdisplay_s3.h`, `src/display/tft_display.cpp`, `test-sketches/tdisplay-s3-test/`

- Copyright (c) LilyGO (Xinyuan-LilyGO)
- License: MIT
- Source: https://github.com/Xinyuan-LilyGO/T-Display-S3 (`examples/factory/pin_config.h`,
  TFT_eSPI `ST7789_Init.h` INIT_SEQUENCE_3)

## Libraries used at build time (not stored in this repository)

| Library | License |
|---|---|
| Arduino core for ESP32 / ESP-IDF (Espressif) | LGPL-2.1 / Apache-2.0 |
| FreeRTOS | MIT |
| Adafruit GFX, Adafruit SSD1306 | BSD |
| GFX Library for Arduino (Arduino_GFX, moononournation) — TFT builds only | BSD |
| ArduinoJson (Benoît Blanchon) | MIT |
| PubSubClient (Nick O'Leary) | MIT |
| miniz | MIT |
| Sqlite3Esp32 (siara-cc) | Apache-2.0 |
| SQLite | Public domain |
| mbedTLS | Apache-2.0 |

Licenses for libraries not stored here are the ones published by their
authors; check the version you build with.
