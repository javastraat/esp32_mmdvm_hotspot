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
 *   -DBOARD_ETH_ELITE   ETH-Elite ESP32-S3 + JumboSPOT + OLED (default)
 *
 * PlatformIO sets the flag per environment (platformio.ini). Builds without a flag
 * (Arduino IDE, arduino-cli, build-firmware.sh) use the default board.
 * Use BOARD everywhere in the firmware, e.g. BOARD.name, BOARD.hasEthernet.
 */

#ifndef BOARD_H
#define BOARD_H

#include "src/boards/board_profile.h"
#include "src/boards/board_eth_elite.h"

#if defined(BOARD_ETH_ELITE)
inline constexpr const BoardProfile& BOARD = BOARD_PROFILE_ETH_ELITE;
#else
// Default board
inline constexpr const BoardProfile& BOARD = BOARD_PROFILE_ETH_ELITE;
#endif

#endif // BOARD_H
