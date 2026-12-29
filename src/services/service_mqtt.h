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
 * service_mqtt.h - MQTT Client for publishing system data
 */

#ifndef SERVICE_MQTT_H
#define SERVICE_MQTT_H

#include <Arduino.h>
#include <PubSubClient.h>

// MQTT status
extern bool mqttConnected;
extern unsigned long lastMqttAttempt;
extern bool mqtt112Forward;       // UniversalMesh 112 messages on MQTT_MESH_112_TOPIC

// Initialize MQTT task
void initMqttTask();

// MQTT switched on or off, or its settings changed (web page, TFT menu): start, stop or connect again. No reboot
void mqttApply();

// Publish functions: from any task, never wait. The MQTT task sends the messages, true = it will be sent
bool publishMqtt(const char *topic, const char *payload);
bool publishMqtt(const char *topic, String payload);

// Status check
bool isMqttConnected();

#endif
