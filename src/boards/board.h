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
 * board.h - Selects the board profile for this build
 *
 * Pick the board with a build flag:
 *   -DBOARD_ETH_ELITE       ETH-Elite ESP32-S3 + JumboSPOT + OLED (default)
 *   -DBOARD_TDISPLAY_S3     LilyGO T-Display-S3 (1.9" TFT) + MMDVM_HS modem (bare board, no encoder)
 *   -DBOARD_TFT_COMMERCIAL  Commercially sold 1.9" TFT hotspot (same display, has a rotary encoder)
 *   -DBOARD_S3_OLED         Generic ESP32-S3 devkit + MMDVM hotspot board (OLED, no Ethernet/SD)
 *
 * PlatformIO sets the flag per environment (platformio.ini). Builds without a flag
 * (Arduino IDE, arduino-cli, build-firmware.sh) use the default board.
 * Use BOARD everywhere in the firmware, e.g. BOARD.name, BOARD.hasEthernet.
 * BOARD_HAS_TFT (0/1) is for #if around code that needs the TFT library.
 * BOARD_HAS_SQLITE (0/1): the DMR user database on the SD card, only on boards with an SD card (hasSdCard).
 * Without it the firmware is about 390 KB smaller and has 6 KB more internal RAM; callsign lookup over the
 * internet stays. A board with 0 also needs lib_ignore = Sqlite3Esp32 in platformio.ini.
 */

#ifndef BOARD_H
#define BOARD_H

#include "src/boards/board_profile.h"

#if defined(BOARD_TDISPLAY_S3)
  #include "src/boards/board_tdisplay_s3.h"
  inline constexpr const BoardProfile& BOARD = BOARD_PROFILE_TDISPLAY_S3;
  #define BOARD_HAS_TFT 1
  #define BOARD_HAS_SQLITE 0
#elif defined(BOARD_TFT_COMMERCIAL)
  #include "src/boards/board_tft_commercial.h"
  inline constexpr const BoardProfile& BOARD = BOARD_PROFILE_TFT_COMMERCIAL;
  #define BOARD_HAS_TFT 1
  #define BOARD_HAS_SQLITE 0
#elif defined(BOARD_S3_OLED)
  #include "src/boards/board_s3_oled.h"
  inline constexpr const BoardProfile& BOARD = BOARD_PROFILE_S3_OLED;
  #define BOARD_HAS_TFT 0
  #define BOARD_HAS_SQLITE 0
#else
  // BOARD_ETH_ELITE, also the default board
  #include "src/boards/board_eth_elite.h"
  inline constexpr const BoardProfile& BOARD = BOARD_PROFILE_ETH_ELITE;
  #define BOARD_HAS_TFT 0
  #define BOARD_HAS_SQLITE 1
#endif

#endif // BOARD_H
