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
 * web_handlers_mqtt_settings.h - MQTT Settings Routes Registration
 *
 * Declares registerMqttSettingsRoutes() which registers HTTP routes for:
  *   /api/save-mqtt-service + reset
  *   /api/save-mqtt-broker + reset
  *   /api/save-mqtt-auth + reset
  *   /api/save-mqtt-topics + reset
  *   /api/save-mqtt-advanced + reset
 *   /api/get-mqtt-token
 *   /api/save-mqtt-token
 */

#ifndef WEB_HANDLERS_MQTT_SETTINGS
#define WEB_HANDLERS_MQTT_SETTINGS

void registerMqttSettingsRoutes();

#endif // WEB_HANDLERS_MQTT_SETTINGS
