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
 * system_espnow.h - ESP-NOW DMR frame relay
 *
 * Forwards raw BrandMeister DMRD UDP packets over ESP-NOW to a second
 * ESP32+modem running the same firmware. The receiver processes them
 * exactly as if they arrived from BrandMeister directly — full callsign
 * lookup, OLED display, web UI, and modem TX all work on the remote node.
 *
 * Runtime settings loaded from NVS. Compile-time defaults in include/config.h.
 *
 * Packet flow:
 *   BrandMeister → sender UDP → [ESP-NOW] → receiver queue → receiver DMR task → modem TX
 */

#ifndef SYSTEM_ESPNOW_H
#define SYSTEM_ESPNOW_H

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include "include/config.h"
#include "src/mmdvm/mmdvm_pocsag.h"

// Runtime variables — defined in esp32_mmdvm_hotspot.ino, loaded from NVS
extern bool   espnowSenderEnabled;
extern bool   espnowDebug;
extern bool   espnowDmrEnabled;
extern bool   espnowPocsagEnabled;
extern uint8_t espnowDmrHops;   // mesh TTL for DMR frames (0-4), read at every send

#if ESPNOW_SENDER

// ── Packet types ───────────────────────────────────────────────────────────
#define ESPNOW_TYPE_DMR_NET  0x10   // Raw DMRD Homebrew protocol packet
#define ESPNOW_TYPE_POCSAG   0x11   // POCSAG page (RIC + functional + message)
#define ESPNOW_TYPE_DMR_UP   0x12   // DMRD packet from a relay node's RF (node → sender → BrandMeister)

// DMR packet — 62 bytes total, must be identical on sender and receiver.
// data[] holds the raw DMRD UDP payload (header + 33-byte DMR frame, ~53-55 bytes).
struct __attribute__((packed)) EspNowDmrNetPacket {
  uint8_t type;       // ESPNOW_TYPE_DMR_NET
  uint8_t len;        // number of valid bytes in data[] (typically 53-55)
  uint8_t data[60];   // raw DMRD Homebrew packet bytes
};

// POCSAG packet — 87 bytes total.
struct __attribute__((packed)) EspNowPocsagPacket {
  uint8_t  type;                        // ESPNOW_TYPE_POCSAG
  uint32_t ric;
  uint8_t  functional;
  char     message[POCSAG_MSG_MAX_LEN + 1]; // 81 bytes
};

// Queues for received ESP-NOW packets — polled by DMR/DAPNET tasks
extern QueueHandle_t espnowDmrNetQueue;
extern QueueHandle_t espnowPocsagQueue;
extern QueueHandle_t espnowDmrUplinkQueue;   // sender: RF calls from relay nodes, drained by the DMR task

// ── Public API ─────────────────────────────────────────────────────────────
void initEspNow();
void espnowSendDmrNetPacket(const uint8_t* dmrdPacket, uint8_t len);
void espnowSendPocsagPacket(uint32_t ric, uint8_t functional, const String& message);
// Relay node: send a DMRD packet of the user's RF call back to the sender (forwards it to BrandMeister)
void espnowSendDmrUplink(const uint8_t* dmrdPacket, uint8_t len);
bool espnowUplinkReady();
// Relay node: DMR network of the sender ("BrandMeister", "TGIF", ...), "" = not told (yet)
const char* espnowDmrNetworkName();

#endif  // ESPNOW_SENDER

// ── Discovery responder (always compiled — lets transmitters find this device) ──
void initEspNowDiscovery();

// ── Per-peer status (always compiled — used by web status endpoint) ──────────
String espnowGetPeerStatusJson();

#endif  // SYSTEM_ESPNOW_H
