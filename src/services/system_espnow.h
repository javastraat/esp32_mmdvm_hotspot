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
extern String espnowCoordinator;   // "" = automatic, else "<MAC> <name>" (web task only, see espnowChooseCoordinator())
extern String meshHomeName, meshHomeSalt, meshHomeKey;   // Home channel, no name = off (web task only, see espnowSetHome())
extern bool   meshHomeNotice;   // Home messages on the screen
extern bool   meshCh1Notice;    // Ch 1 messages on the screen (112 always shows); read at every message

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

// ── Which coordinator (always compiled, web task) ────────────────────────────
// The coordinators heard and the choice, as JSON. The mesh task also asks who is there (at most every 20 s)
String espnowGetCoordinatorsJson();
// "auto" or a MAC address: at once, and in espnowCoordinator (the caller saves the settings). false = no valid address
bool   espnowChooseCoordinator(const String &mac);
void   processCoordinatorChoice();              // web task, every loop: a choice from the device menu

// ── Home channel (always compiled, web task) ─────────────────────────────────
// An encrypted channel of your own: name, salt and key must be the same as on the coordinator. At once, and in
// meshHomeName / Salt / Key (the caller saves the settings). Empty key = keep the saved one, empty name = Home channel
// off (all three forgotten). Returns nullptr when set, else why not.
const char *espnowSetHome(const String &name, const String &salt, const String &key);
// {"on":bool,"name":"...","salt":"...","heard":n,"ago":s}: never the key. heard: messages and sensor readings
// received on it since the start (0 = nothing yet: other name, salt or key, or nobody sends)
String espnowGetHomeJson();
bool   espnowHomeReady();                       // a Home channel is set and in use (any task)

// ── Mesh inbox: Channel 1 chat and 112 emergency messages (UniversalMesh v2) ──
// Always compiled. JSON for the web page (newest first); markRead = what is listed counts as seen.
// Kept across a reboot in /mesh_inbox.bin on LittleFS (saved a few seconds after each change).
#define MESH_INBOX_SIZE 20
struct MeshInboxMsg {
  uint32_t id;            // running number since boot
  uint32_t ms;            // millis() when received
  uint32_t epoch;         // Unix time when received, 0 = clock not set
  uint8_t  src[6];        // sending client / node
  uint8_t  wijk[6];       // its Wijk (origin coordinator)
  char     wijkName[20];  // Wijk name from the Wijk discovery, "" = unknown
  bool     is112;         // emergency channel 112
  bool     out;           // sent by this hotspot (src = us)
  bool     allWijks;      // sent: to all Wijks (else own Wijk only)
  bool     restored;      // from before the last reboot (loaded from flash): ms is meaningless then
  int8_t   slot;          // channel slot: 0 = public channel 1, 1 = 112, 2 = Home, 3-4 = custom, -1 = unknown
  char     text[189];     // printable text (max payload 188 bytes)
};
#define MESH_SLOT_HOME 2
// "112", "1", "Home" or the number of the slot
static inline String meshChannelName(const MeshInboxMsg &m) {
  return m.is112 ? String("112") : m.slot == 0 ? String("1") : m.slot == MESH_SLOT_HOME ? String("Home") : String(m.slot);
}
String espnowGetInboxJson(bool markRead);
void   espnowClearInbox();
// For the device menu (UniversalMesh screen). Safe from any task.
bool   espnowMeshReady();                       // UniversalMesh on and started
int    espnowInboxCount();                      // messages kept (max MESH_INBOX_SIZE)
int    espnowInboxUnread();
bool   espnowInboxUnread112();                  // an unread 112 among them (top bar envelope red)
bool   espnowInboxUnreadHome();                 // an unread Home message among them (envelope blue)
bool   espnowInboxGet(int newest, MeshInboxMsg &out);   // 0 = newest
void   espnowInboxMarkRead();
bool   espnowInboxDelete(uint32_t id, uint32_t key = 0);   // one message, by MeshInboxMsg.id; key (web): its "k" must match

struct MeshInfo {
  bool     coordFound;
  uint8_t  coordMac[6];
  bool     registered;           // registered in a Wijk
  char     wijkName[20];         // its name, "" = none / unknown
  char     nodeName[24];         // the name we are registered under
  uint32_t tx, rx, relayed, e112;
  int      wijks;                // known Wijks (Wijk discovery)
};
bool espnowMeshInfo(MeshInfo &out);             // false = UniversalMesh off

// Which coordinator, for the device menu (any task)
struct MeshCoordInfo {
  uint8_t  mac[6];
  char     name[20];             // "" = unknown
  int16_t  rssi;                 // 0 = unknown
  bool     heard;                // in the last 10 minutes
  uint32_t ageS;                 // since last heard
  bool     used;                 // the one in use now
  bool     chosen;               // only this one is used (none chosen = automatic)
};
#define MESH_COORD_MAX 9                        // the ones heard + a chosen one that is not
int  espnowMeshCoordinators(MeshCoordInfo *out, int maxN);   // by address, number copied. Also asks who is there
void espnowMeshCoordinatorSet(const uint8_t *mac);           // nullptr = automatic. At once, saved by the web task

struct MeshWijkInfo {
  char     name[20];
  uint8_t  mac[6];
  uint8_t  hops;                 // 0 = local (ESP-NOW), 1 = direct LoRa, 2-3 = via other Wijks
  int16_t  rssi;
  float    lat, lon;             // 0, 0 = unknown
  uint8_t  clients;
  uint32_t ageS;                 // since last heard
};
int espnowMeshWijks(MeshWijkInfo *out, int maxN);   // known Wijks, number copied

// Sending (web page, device menu). The mesh task sends it within ~10 ms; the message then also goes
// into the inbox (marked as sent). 112 always goes to every Wijk; Ch 1 to the own Wijk or to all;
// home: encrypted on the Home channel, to the own Wijk.
// Returns a request number (> 0), or 0 when refused at once (see espnowMeshSendError()).
#define MESH_SEND_MAX 160                       // bytes of text (the payload limit is 188)
int  espnowMeshSend(bool is112, bool allWijks, const char *text, bool home = false);
int  espnowMeshSendResult(int req);             // 0 = still sending, 1 = sent, -1 = not sent
const char *espnowMeshSendError();              // why the last one was refused / not sent

#endif  // SYSTEM_ESPNOW_H
