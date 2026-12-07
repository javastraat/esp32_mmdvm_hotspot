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
 * fw_board_check.h - Refuse firmware that was built for a different board (online update + upload)
 *
 * Every build contains the marker "MMDVM-BOARD:<board id>;" (board id from src/boards/). While an
 * update is written, FwBoardScanner looks for it in the data stream (also across chunk borders).
 * Before the new firmware is activated (Update.end), fwBoardCheckResult() decides:
 *   - own board id found          → OK
 *   - a different board id found  → refused ("this firmware is for <other board>")
 *   - no marker at all            → OK only on the ETH-Elite (all older releases were ETH-Elite
 *                                   builds without marker), refused on other boards
 * The ESP32 itself only checks the chip type, so without this a TFT board would happily install
 * the ETH-Elite firmware and end up with a black screen.
 */

#ifndef FW_BOARD_CHECK_H
#define FW_BOARD_CHECK_H

#include <Arduino.h>

class FwBoardScanner {
public:
  void reset();
  void feed(const uint8_t *data, size_t len);
  // board id found in the stream ("" = no marker seen); the first complete marker counts
  const String &foundBoard() const { return found; }
private:
  uint8_t matched = 0;     // characters of the prefix matched so far
  bool    capturing = false;
  String  capture;
  String  found;
};

// Empty string = OK to activate; otherwise the reason to refuse (for the log and the web page)
String fwBoardCheckResult(const FwBoardScanner &scanner);

// The marker of this build (kept in the binary)
const char *fwBoardMarker();

// The OTA URL for this board, except on a tdisplay-s3 build whose saved encoder pins already
// prove it's actually a commercial board - that one resolves to the tft-commercial file instead,
// so those devices migrate to the correct build on their own. See fwBoardCheckResult().
String otaBoardUpdateUrl(bool beta);

#endif // FW_BOARD_CHECK_H
