/*
 * ESP32 MMDVM Hotspot
 * Copyright (c) 2025-2026 PD2EMC and PD8JO
 *
 * Amateur Radio Non-Commercial License: free for licensed radio amateurs,
 * no commercial use without the written consent of the authors.
 * See LICENSE in the project root:
 * https://github.com/javastraat/esp32_mmdvm_hotspot
 */

// ── DMR screen ────────────────────────────────────────────────────────────────
#pragma once

static void drawDmrScreen() {
  ttgo->tft->fillScreen(TFT_BLACK);
  ttgo->tft->setTextDatum(TC_DATUM);

  ttgo->tft->setTextColor(TFT_GREEN, TFT_BLACK);
  ttgo->tft->setTextFont(2);
  ttgo->tft->drawString("DMR", 120, 18);
  ttgo->tft->drawFastHLine(50, 38, 140, TFT_DARKGREY);

  if (lastDmrSrc > 0) {
    ttgo->tft->setTextColor(TFT_WHITE, TFT_BLACK);
    ttgo->tft->setTextFont(4);
    ttgo->tft->drawString(String(lastDmrSrc), 120, 52);

    ttgo->tft->setTextColor(TFT_DARKGREY, TFT_BLACK);
    ttgo->tft->setTextFont(2);
    ttgo->tft->drawString("to", 120, 94);

    ttgo->tft->setTextColor(TFT_WHITE, TFT_BLACK);
    ttgo->tft->setTextFont(4);
    ttgo->tft->drawString(String(lastDmrDst), 120, 112);

    char info[16];
    snprintf(info, sizeof(info), "TS%u  %s", lastDmrSlot, lastDmrGroup ? "TG" : "PC");
    ttgo->tft->setTextColor(TFT_YELLOW, TFT_BLACK);
    ttgo->tft->setTextFont(2);
    ttgo->tft->drawString(info, 120, 162);
  } else {
    ttgo->tft->setTextColor(TFT_DARKGREY, TFT_BLACK);
    ttgo->tft->setTextFont(2);
    ttgo->tft->drawString("no data", 120, 110);
  }

  drawPageDots();
}
