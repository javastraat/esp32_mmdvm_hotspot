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
 * M17 Mode Configuration Page
 * Configure M17 protocol settings (placeholder; M17 needs MMDVM_HS firmware 1.6 or newer)
 */

#ifndef WEB_MODE_M17_H
#define WEB_MODE_M17_H

#include <Arduino.h>
#include "src/web/include/html_out.h"
#include "src/web/include/styles.h"
#include "src/web/include/navigation.h"
#include "src/web/include/utils.h"

String getModeM17PageHTML()
{
  HtmlOut html;
  html.reserve(28000);
  html = "<!DOCTYPE html><html lang='en'><head>";
  html += "<meta charset='UTF-8'>";
  html += "<meta name='viewport' content='width=device-width, initial-scale=1.0'>";
  html += "<title>M17 Configuration</title>";
  html += getSharedStyles();
  html += "</head><body>";
  html += getNavigation("mode-m17");

  html += "<div class='container'>";
  html += "<h1>M17 Configuration</h1>";
  html += "<p>Configure M17 digital voice mode settings</p>";

  html += "<div class='admin-grid'>";

  html += "<div class='card'>";
  html += "<h3>Mode Status</h3>";
  html += "<div class='metric'><span class='metric-label'>Status:</span><span class='metric-value'>Disabled</span></div>";
  html += "<div class='metric'>";
  html += "<span class='metric-label'>Enable M17 Mode:</span>";
  html += "<label class='switch'><input type='checkbox' disabled><span class='slider'></span></label>";
  html += "</div>";
  html += "</div>";

  html += "<div class='card'>";
  html += "<h3>Station Settings</h3>";
  html += "<div class='metric'>";
  html += "<span class='metric-label'>Your Callsign:</span>";
  html += "<input type='text' placeholder='Enter callsign' style='width: 120px; padding-right: 8px;' disabled>";
  html += "</div>";
  html += "<div class='metric'>";
  html += "<span class='metric-label'>Channel Access Number (CAN):</span>";
  html += "<input type='text' value='0' style='width: 120px; padding-right: 8px;' disabled>";
  html += "</div>";
  html += "</div>";

  html += "<div class='card'>";
  html += "<h3>Reflector Settings</h3>";
  html += "<div class='metric'>";
  html += "<span class='metric-label'>Startup Reflector:</span>";
  html += "<input type='text' placeholder='M17-XXX' style='width: 120px; padding-right: 8px;' disabled>";
  html += "</div>";
  html += "<div class='metric'>";
  html += "<span class='metric-label'>Module:</span>";
  html += "<input type='text' placeholder='A' style='width: 120px; padding-right: 8px;' disabled>";
  html += "</div>";
  html += "<div class='metric'>";
  html += "<span class='metric-label'>Reflector Port:</span>";
  html += "<input type='text' value='17000' style='width: 120px; padding-right: 8px;' disabled>";
  html += "</div>";
  html += "</div>";

  html += "</div>";

  html += "<div class='info' style='margin-top:20px'>";
  html += "<strong>Note:</strong> M17 mode configuration is a placeholder and will be implemented in a future update. M17 needs MMDVM_HS modem firmware 1.6 or newer.";
  html += "</div>";

  html += "</div>";
  html += getFooter();
  html += "</body></html>";
  return html;
}

#endif // WEB_MODE_M17_H
