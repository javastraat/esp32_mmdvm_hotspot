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
 * web_handlers_dmr_settings.h - DMR/Radio/Hotspot Settings Routes Registration
 *
 * Declares registerDmrSettingsRoutes() which registers HTTP routes for:
  *   /api/oled-framebuffer  - OLED framebuffer readout
  *   /api/mode-toggle       - enable/disable radio modes
  *   /api/save-callsign + reset
  *   /api/save-station + reset
  *   /api/save-rf-settings + reset
  *   /api/save-dmr-network + reset
  *   /api/save-hotspot + reset
 */

#ifndef WEB_HANDLERS_DMR_SETTINGS
#define WEB_HANDLERS_DMR_SETTINGS

void registerDmrSettingsRoutes();

#endif // WEB_HANDLERS_DMR_SETTINGS
