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
 * web_handlers_wg_settings.h - WireGuard VPN Settings Routes Registration
 *
 * Declares registerWgSettingsRoutes() which registers HTTP routes for:
  *   /api/save-wg-service + reset
  *   /api/save-wg-config + reset
 */

#ifndef WEB_HANDLERS_WG_SETTINGS
#define WEB_HANDLERS_WG_SETTINGS

void registerWgSettingsRoutes();

#endif // WEB_HANDLERS_WG_SETTINGS
