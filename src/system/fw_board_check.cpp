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
 * fw_board_check.cpp - Refuse firmware for a different board, see fw_board_check.h
 */

#include "src/system/fw_board_check.h"
#include "src/boards/board.h"
#include "include/config.h"

// The marker of this build. "used" + referenced from fwBoardMarker() so the linker keeps it.
#define MARKER_TEXT_(id) "MMDVM-BOARD:" id ";"
__attribute__((used)) static constexpr char BOARD_MARKER[] =
#if defined(BOARD_TDISPLAY_S3)
  MARKER_TEXT_("tdisplay-s3");
#elif defined(BOARD_TFT_COMMERCIAL)
  MARKER_TEXT_("tft-commercial");
#elif defined(BOARD_S3_OLED) && defined(BOARD_S3_OLED_8MB_OPI)
  MARKER_TEXT_("s3-oled-8mb-opi");
#elif defined(BOARD_S3_OLED) && defined(BOARD_S3_OLED_8MB)
  MARKER_TEXT_("s3-oled-8mb");
#elif defined(BOARD_S3_OLED) && defined(BOARD_S3_OLED_16MB_OPI)
  MARKER_TEXT_("s3-oled-16mb-opi");
#elif defined(BOARD_S3_OLED)
  MARKER_TEXT_("s3-oled-16mb");
#else
  MARKER_TEXT_("eth-elite");
#endif

// The marker must be "MMDVM-BOARD:<BOARD.id>;". If they differ, a board refuses its own updates and accepts
// those of another board (the 8 MB devkit did, until 2026-12-31).
static constexpr bool markerIsBoardId(const char *marker, const char *id) {
  for (const char *p = "MMDVM-BOARD:"; *p; p++, marker++) if (*marker != *p) return false;
  for (; *id; id++, marker++) if (*marker != *id) return false;
  return marker[0] == ';' && marker[1] == 0;
}
static_assert(markerIsBoardId(BOARD_MARKER, BOARD.id), "BOARD.id (src/boards/) and the board marker differ");

const char *fwBoardMarker() { return BOARD_MARKER; }

String otaBoardUpdateUrl(bool beta) {
#if defined(BOARD_TDISPLAY_S3)
  extern int encoderAPin, encoderBPin;
  if (encoderAPin == 2 && encoderBPin == 1) {
    return beta
      ? "https://raw.githubusercontent.com/javastraat/esp32_mmdvm_hotspot/refs/heads/main/firmware/update_tft_commercial_beta.bin"
      : "https://raw.githubusercontent.com/javastraat/esp32_mmdvm_hotspot/refs/heads/main/firmware/update_tft_commercial.bin";
  }
#endif
  return beta ? String(OTA_BOARD_UPDATE_BETA_URL) : String(OTA_BOARD_UPDATE_URL);
}

// The scanner's own prefix is stored XOR-encoded: a plain "MMDVM-BOARD:" here would itself be
// found in the binary (followed by unrelated bytes) and look like a foreign marker.
static const uint8_t PREFIX_X[] = {'M' ^ 0x5A, 'M' ^ 0x5A, 'D' ^ 0x5A, 'V' ^ 0x5A, 'M' ^ 0x5A, '-' ^ 0x5A,
                                   'B' ^ 0x5A, 'O' ^ 0x5A, 'A' ^ 0x5A, 'R' ^ 0x5A, 'D' ^ 0x5A, ':' ^ 0x5A};
static const uint8_t PREFIX_LEN = sizeof(PREFIX_X);
static const uint8_t MAX_ID_LEN = 24;
// KMP failure function of "MMDVM-BOARD:" (length of the longest proper prefix that is also a suffix)
static const uint8_t PREFIX_FAIL[PREFIX_LEN] = {0, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0};

void FwBoardScanner::reset() {
  matched = 0;
  capturing = false;
  capture = "";
  found = "";
}

void FwBoardScanner::feed(const uint8_t *data, size_t len) {
  if (found.length()) return;                       // first complete marker counts
  for (size_t i = 0; i < len; i++) {
    uint8_t c = data[i];
    if (capturing) {
      if (c == ';') {                               // complete: "<prefix><id>;"
        if (capture.length()) { found = capture; return; }
        capturing = false; matched = 0;
      } else if (capture.length() < MAX_ID_LEN && ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-')) {
        capture += (char)c;
      } else {                                      // not a marker after all: this byte may start a new one
        capturing = false; matched = 0; capture = "";
      }
      if (capturing || c == ';') continue;
    }
    // KMP: on a mismatch fall back to the longest prefix that is also a suffix ("MMMDVM" still matches)
    while (matched > 0 && c != (PREFIX_X[matched] ^ 0x5A)) matched = PREFIX_FAIL[matched - 1];
    if (c == (PREFIX_X[matched] ^ 0x5A) && ++matched == PREFIX_LEN) { capturing = true; capture = ""; }
  }
}

String fwBoardCheckResult(const FwBoardScanner &scanner) {
  const String &f = scanner.foundBoard();
  if (f == BOARD.id) return "";
#if defined(BOARD_TDISPLAY_S3)
  // One-time migration: a device currently running the old shared tdisplay-s3 build can move to
  // the dedicated tft-commercial build IF its own saved pins already prove it's that board (the
  // encoder preset was selected, or an earlier build's fallback already set them). A bare LilyGO
  // never has these saved, so this can't misfire onto one by chance.
  if (f == "tft-commercial") {
    extern int encoderAPin, encoderBPin;
    if (encoderAPin == 2 && encoderBPin == 1) return "";
  }
#endif
  if (f.length()) return "this firmware is for board '" + f + "', this device is '" + String(BOARD.id) + "'";
#if defined(BOARD_S3_OLED_8MB_OPI) || defined(BOARD_S3_OLED_8MB)
  return "no board marker in this firmware - cannot verify that it is for 8 MB flash";
#elif defined(BOARD_S3_OLED_16MB_OPI)
  return "no board marker in this firmware - cannot verify Octal PSRAM support";
#elif defined(BOARD_TDISPLAY_S3) || defined(BOARD_TFT_COMMERCIAL)
  return "no board marker in this firmware (older or ETH-Elite build) - not installed on a TFT board";
#else
  return "";                                        // older ETH-Elite releases have no marker
#endif
}
