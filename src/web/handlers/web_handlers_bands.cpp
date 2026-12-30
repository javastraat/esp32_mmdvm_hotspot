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
 * web_handlers_bands.cpp - Band conditions, see web_handlers_bands.h
 */
#include "src/web/handlers/web_handlers_bands.h"
#include <time.h>
#include "src/system/system_bands.h"
#include "src/system/system_webserver.h"

void registerBandsRoutes() {
  server.on("/api/bands", HTTP_GET, []() {
    BandData d;
    bool have = bandsGet(d);
    String j;
    j.reserve(700);
    j = String("{\"on\":") + (bandsOn() ? "true" : "false") + ",\"have\":" + (have ? "true" : "false") + ",\"why\":\"" + bandsWhy() + "\"";
    if (have) {
      j += ",\"when\":\"" + bandsWhen(d) + "\",\"old\":" + (bandsOld(d, (uint32_t)time(nullptr)) ? "true" : "false") + ",\"noaa\":" + (d.noaa ? "true" : "false") + ",\"warn\":\"" + bandsWarning(d) + "\",\"day\":" + String(bandsDayNow()) + ",\"flux\":" + String(d.flux) +
           ",\"a\":" + String(d.a) + ",\"k\":" + String(d.k) + ",\"spots\":" + String(d.spots) + ",\"xray\":\"" + d.xray + "\",\"field\":\"" + d.field +
           "\",\"noise\":\"" + d.noise + "\",\"bands\":[";
      for (int i = 0; i < BANDS; i++)
        j += String(i ? "," : "") + "[\"" + BAND_NAMES[i] + "\",\"" + bandCondText(d.cond[i][0]) + "\",\"" + bandCondText(d.cond[i][1]) + "\"]";
      j += "]";
    }
    server.send(200, "application/json", j + "}");
  });

  server.on("/api/bands", HTTP_POST, []() {
    bool on = server.arg("on") == "1", ok = bandsSet(on);
    server.send(ok ? 200 : 500, "text/plain", !ok ? "Could not be saved (settings memory full?)" : on ? "Band conditions are on" : "Band conditions are off");
  });
}
