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
 * system_origin.cpp - Copyright, license and origin information
 */

#include "src/system/system_origin.h"
#include "src/system/fw_board_check.h"
#include "src/system/system_logger.h"
#include "src/boards/board.h"
#include "src/system/build_info.h"

extern String firmwareVersion;

// Watermark compiled into the firmware binary. It is referenced by the
// functions below, so the compiler and linker always keep it.
static const char ORIGIN_WATERMARK[] =
    "[" ORIGIN_FINGERPRINT "] "
    ORIGIN_PROJECT " | " ORIGIN_COPYRIGHT " | " ORIGIN_LICENSE
    " - free for licensed radio amateurs, no commercial use without written consent | "
    ORIGIN_URL;

const char* getOriginWatermark() {
  return ORIGIN_WATERMARK;
}

void logOriginBanner() {
  addLogMessage(ORIGIN_PROJECT " - " ORIGIN_COPYRIGHT);
  addLogMessage(ORIGIN_LICENSE " - " ORIGIN_URL);
}

String getOriginJson() {
  String json = "{";
  json += "\"project\":\"" ORIGIN_PROJECT "\",";
  json += "\"authors\":\"" ORIGIN_AUTHORS "\",";
  json += "\"copyright\":\"" ORIGIN_COPYRIGHT "\",";
  json += "\"license\":\"" ORIGIN_LICENSE "\",";
  json += "\"url\":\"" ORIGIN_URL "\",";
  json += "\"firmware\":\"" + firmwareVersion + "\",";
  json += "\"board\":\"" + String(BOARD.id) + "\",";
  json += "\"board_name\":\"" + String(BOARD.name) + "\",";
  json += "\"board_marker\":\"" + String(fwBoardMarker()) + "\",";   // also keeps the marker in the binary (update check)
  json += "\"build\":\"";
  json += firmwareBuildDate();
  json += "\",";
  json += "\"fingerprint\":\"" ORIGIN_FINGERPRINT "\",";
  json += "\"watermark\":\"" + String(getOriginWatermark()) + "\"";
  json += "}";
  return json;
}

// Hidden serial command. Prints straight to Serial (not to the web log),
// so it never shows up in the web interface. Fed byte by byte by the serial task (system_improv.cpp).
void originSerialByte(char c) {
  static char line[24];
  static uint8_t len = 0;

  {
    if (c == '\r' || c == '\n') {
      line[len] = '\0';
      if (len > 0 && strcasecmp(line, ORIGIN_SERIAL_COMMAND) == 0) {
        Serial.println();
        Serial.println("==========================================");
        Serial.println(ORIGIN_PROJECT);
        Serial.println(ORIGIN_COPYRIGHT);
        Serial.println(ORIGIN_LICENSE);
        Serial.println("Free for licensed radio amateurs.");
        Serial.println("No commercial use without written consent of the authors.");
        Serial.println(ORIGIN_URL);
        Serial.println("Firmware:    " + firmwareVersion);
        Serial.println(String("Build:       ") + firmwareBuildDate());
        Serial.println("Fingerprint: " ORIGIN_FINGERPRINT);
        Serial.println("==========================================");
      }
      len = 0;
    } else if (len < sizeof(line) - 1) {
      line[len++] = c;
    } else {
      len = 0;  // too long to be the command; start over
    }
  }
}
