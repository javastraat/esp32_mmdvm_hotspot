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
 * web_handlers_setup.h - Setup wizard routes
 *
 *   (/setup, the page itself, is served by system_webserver.cpp: src/web/pages/system_setup.h)
 *   /api/setup              - POST: save everything, reboot
 *   /api/setup/lookup       - GET ?callsign=: DMR IDs for a callsign (radioid.net)
 */

#ifndef WEB_HANDLERS_SETUP_H
#define WEB_HANDLERS_SETUP_H

void registerSetupRoutes();

// true while the hotspot still has the default callsign (not set up yet)
bool setupNeeded();

#endif // WEB_HANDLERS_SETUP_H
