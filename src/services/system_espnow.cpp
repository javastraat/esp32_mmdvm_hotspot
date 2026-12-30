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
 * system_espnow.cpp - ESP-NOW DMR/POCSAG relay via UniversalMesh
 *
 * Uses the UniversalMesh library (lib/UniversalMesh) for coordinator
 * discovery, deduplication, auto-relay, and heartbeat.
 *
 * Roles (runtime):
 *   Coordinator  (espnowSenderEnabled = true)
 *     Broadcasts DMR/POCSAG to all mesh nodes.
 *     Library auto-responds to PING with PONG(appId=0xFF).
 *     Tracks node announcements for the status endpoint.
 *     Sends periodic announce broadcast so nodes can refresh last-seen.
 *
 *   Node  (dmrServerEspNow || pocsagServerEspNow)
 *     Broadcasts PING, waits for PONG(appId=0xFF) to find coordinator.
 *     Enqueues received DMR/POCSAG to espnowDmrNetQueue / espnowPocsagQueue.
 *     Sends heartbeat + announce to coordinator every 60 s.
 *
 * Payload layout (all <= 200 bytes — MeshPacket payload limit):
 *   MESH_APP_TEXT      (0x01): JSON {"ric":<uint32>,"func":<uint8>,"msg":"<string>"}
 *   MESH_APP_RAW       (0x02): raw DMRD bytes (max 60, DMRD frames are fixed ~53-55 bytes)
 *   MESH_APP_DMR_UP    (0x03): raw DMRD bytes of a node's RF call (node → sender → BrandMeister)
 *   MESH_APP_HEARTBEAT (0x05): byte[0]=0x01
 *   MESH_APP_ANNOUNCE  (0x06): node name string
 *   MESH_APP_DMR_NET   (0x07): sender's DMR network name ("BrandMeister", "TGIF", ... or "?" = unknown),
 *                              sent before the first frame of every call
 */

#include "src/services/system_espnow.h"
#include <WiFi.h>
#include <WiFiUdp.h>
#include <esp_wifi.h>
#include <esp_heap_caps.h>
#include <new>
#include <ArduinoJson.h>
#include <UniversalMesh.h>   // PD8JO UniversalMesh v2, pulled in by lib_deps / build-firmware.sh
#include "src/system/system_logger.h"
#include "src/system/system_eth.h"
#include "src/system/system_wifi.h"
#include "src/system/system_dmrhostdir.h"   // dmrNetworkName(): told to the nodes at every call
#include <time.h>
#include <algorithm>                          // std::rotate (inbox delete)
#include "src/services/service_telegram.h"   // sendTelegramMessage(): 112 forwarded to Telegram
#include "src/services/service_mqtt.h"       // publishMqtt(): 112 on MQTT_MESH_112_TOPIC
#include "src/system/psram_task.h"
#include "src/services/mesh_coordinator.h"
#include <LittleFS.h>                        // the inbox is kept across a reboot
#include "src/system/system_quiet.h"
#include "src/system/time_mark.h"
#if BOARD_HAS_TFT
#include "src/display/tft_display.h"        // tftNotify(): 112 alerts on the screen
#else
#include "src/system/system_oled.h"         // oledNotify(): 112 alerts on the screen
#endif

extern String   userCallsign;
extern uint8_t  userDmrSsid;
extern String   hotspotLatitude;    // station location (settings), also sent to BrandMeister
extern String   hotspotLongitude;
extern bool     dmrServerEspNow;
extern bool     pocsagServerEspNow;

// ── UDP Discovery responder ─────────────────────────────────────────────────
// Listens on UDP port 3491 for "ESPNOW_DISCOVER" broadcast pings (sent by
// external transmitter sketches) and replies with MAC + callsign so those
// devices can find this hotspot automatically.

#define ESPNOW_DISCOVERY_PORT 3491

static void espnowDiscoveryTask(void* param) {
  while (WiFi.status() != WL_CONNECTED && !ethConnected && !softAPActive) {
    vTaskDelay(500 / portTICK_PERIOD_MS);
  }
  WiFiUDP udp;
  if (!udp.begin(ESPNOW_DISCOVERY_PORT)) {
    addLogMessage("[MESH] Discovery: failed to bind UDP port " + String(ESPNOW_DISCOVERY_PORT));
    endPsramTask();
    return;
  }
  addLogMessage("[MESH] Discovery responder on UDP port " + String(ESPNOW_DISCOVERY_PORT));
  for (;;) {
    int len = udp.parsePacket();
    if (len > 0) {
      char buf[64] = {};
      udp.read(buf, min(len, 63));
      if (strstr(buf, "ESPNOW_DISCOVER")) {
        String mac  = WiFi.macAddress();
        String name = userCallsign;
        if (userDmrSsid > 0) name += "-" + String(userDmrSsid);
        String resp = "{\"mac\":\"" + mac + "\""
                    + ",\"name\":\"" + name + "\""
                    + ",\"dmr_relay\":"    + (dmrServerEspNow    ? "true" : "false")
                    + ",\"pocsag_relay\":" + (pocsagServerEspNow ? "true" : "false")
                    + "}";
        udp.beginPacket(udp.remoteIP(), udp.remotePort());
        udp.write((const uint8_t*)resp.c_str(), resp.length());
        udp.endPacket();
        addLogMessage("[MESH] Discovery: replied to " + udp.remoteIP().toString()
                    + " (" + name + ")");
      }
    }
    vTaskDelay(10 / portTICK_PERIOD_MS);
  }
}

void initEspNowDiscovery() {
  // Stack in PSRAM: this task may not use the flash (psram_task.h)
  startPsramTask(espnowDiscoveryTask, "espnow_disc", 4096, nullptr, 1, nullptr, 0);
}

// ============================================================================
#if ESPNOW_SENDER
// ============================================================================

// AppId assignments (per UniversalMesh protocol reference):
//   0x01  Text      POCSAG: human-readable  "P:<ric>,<func>,<message>"
//   0x02  Raw Hex   DMR:    raw DMRD bytes  (payloadLen = byte count)
//   0x05  Heartbeat node → coordinator alive ping
//   0x06  Announce  node broadcasts its name
#define MESH_APP_TEXT       0x01
#define MESH_APP_RAW        0x02
#define MESH_APP_DMR_UP     0x03   // node RF → sender (uplink)
#define MESH_APP_HEARTBEAT  0x05
#define MESH_APP_ANNOUNCE   0x06
#define MESH_APP_DMR_NET    0x07   // sender → nodes: name of its DMR network ("BrandMeister", "TGIF", ...)

// POCSAG JSON payload: {"ric":<uint32>,"func":<uint8>,"msg":"<string>"}
// Message capped at POCSAG_MSG_MAX_LEN before serialization.
#define MESH_POCSAG_MSG_MAX POCSAG_MSG_MAX_LEN

#define ESPNOW_MESH_CHANNEL  0      // 0 = follow current WiFi channel
#define HEARTBEAT_INTERVAL   120000  // ms: node → coordinator announce interval


// The v2 mesh object is ~12.7 KB (client/Wijk directories, seen-cache, send queue). It is created only
// when UniversalMesh starts, and in PSRAM when the board has it, so it costs no internal RAM otherwise.
static UniversalMesh* meshObj = nullptr;
static bool          _meshReady = false;

// Node mode: which coordinator we use. _coord belongs to the mesh task; the web page and the menu read the
// copies below, and hand over a choice, under _coordMux
typedef MeshCoordinator<UniversalMesh> Coordinator;
static Coordinator*      _coord = nullptr;             // with _coordSeen in PSRAM, made before _meshReady
static portMUX_TYPE      _coordMux = portMUX_INITIALIZER_UNLOCKED;
static uint8_t           _coordinatorMac[6] = {};
static volatile bool     _coordinatorFound  = false;
static Coordinator::Seen* _coordSeen = nullptr;         // MAX_SEEN of them
static const size_t      COORD_SEEN_BYTES = Coordinator::MAX_SEEN * sizeof(Coordinator::Seen);
static uint8_t           _coordWanted[6]    = {};       // zeros = automatic
static volatile bool     _coordChosen       = false;    // _coordWanted is new
static volatile bool     _coordScan         = false;    // the web page or the menu wants to know who is there
static char              _coordWantedName[20] = {};     // of _coordWanted, "" = unknown
static uint8_t           _coordMenu[6]      = {};       // choice from the device menu, zeros = automatic
static volatile bool     _coordMenuNew      = false;    // _coordMenu waits for the web task (it owns espnowCoordinator)

static String macText(const uint8_t m[6]) {
  char t[18];
  snprintf(t, sizeof(t), "%02X:%02X:%02X:%02X:%02X:%02X", m[0], m[1], m[2], m[3], m[4], m[5]);
  return t;
}

// Receiver: where the DMR frames come from (the sender hotspot), for the Mesh Status page
static uint8_t  _dmrFromMac[6]   = {};
static uint32_t _dmrFromRptId    = 0;
static uint32_t _dmrFromLastSeen = 0;   // 0 = nothing received yet
// Receiver: the DMR network of the sender (MESH_APP_DMR_NET, sent at the start of every call), so a node
// knows BrandMeister talkgroup names apply. Empty = unknown (older sender, XLX, ...)
static char     _dmrNetName[24]  = {};
// Sender: stream ID of the last call forwarded, to send the network name once per call
static uint32_t _dmrLastStreamId = 0;

QueueHandle_t espnowDmrNetQueue  = nullptr;
QueueHandle_t espnowPocsagQueue  = nullptr;
QueueHandle_t espnowDmrUplinkQueue = nullptr;

extern bool espnowPocsagEnabled;

// ── Mesh receive callback ──────────────────────────────────────────────────
static void onMeshReceive(MeshPacket* packet, uint8_t* senderMac) {
  // A PONG with appId 0xFF is a coordinator; which one we use is decided in coordinatorTick()
  _coord->heard(packet->srcMac, packet->type == MESH_TYPE_PONG && packet->appId == 0xFF, millis());

  if (packet->type != MESH_TYPE_DATA) return;

  // 0x02 Raw Hex → DMR: payload is raw DMRD bytes
  if (packet->appId == MESH_APP_RAW) {
    if (!dmrServerEspNow || espnowDmrNetQueue == nullptr) return;
    if (packet->payloadLen < 1) return;
    memcpy(_dmrFromMac, packet->srcMac, 6);
    if (packet->payloadLen >= 15)   // DMRD: bytes 11-14 = repeater ID of the sending hotspot
      _dmrFromRptId = ((uint32_t)packet->payload[11] << 24) | ((uint32_t)packet->payload[12] << 16) |
                      ((uint32_t)packet->payload[13] << 8)  |  (uint32_t)packet->payload[14];
    _dmrFromLastSeen = timeMark(millis());
    EspNowDmrNetPacket pkt = {};
    pkt.type = ESPNOW_TYPE_DMR_NET;
    pkt.len  = packet->payloadLen;
    if (pkt.len > 60) pkt.len = 60;
    memcpy(pkt.data, packet->payload, pkt.len);
    xQueueSend(espnowDmrNetQueue, &pkt, 0);
  }

  // 0x07 → the sender's DMR network name (printable text, max 23 chars)
  else if (packet->appId == MESH_APP_DMR_NET) {
    if (!dmrServerEspNow) return;
    char name[sizeof(_dmrNetName)] = {};
    int len = packet->payloadLen < (int)sizeof(name) - 1 ? packet->payloadLen : (int)sizeof(name) - 1;
    for (int i = 0; i < len; i++) {
      char c = (char)packet->payload[i];
      if (c < 0x20 || c > 0x7E) return;            // not text: ignore the packet
      name[i] = c;
    }
    if (!strcmp(name, "?")) name[0] = 0;            // the sender does not know its network
    if (strcmp(name, _dmrNetName) != 0) {
      memcpy(_dmrNetName, name, sizeof(_dmrNetName));
      addLogMessage(String("[MESH] DMR network of the sender: ") + (name[0] ? name : "unknown"));
    }
  }

  // 0x03 → DMR uplink: a relay node's RF call, forwarded to BrandMeister by the sender
  else if (packet->appId == MESH_APP_DMR_UP) {
    if (!espnowSenderEnabled || !espnowDmrEnabled || dmrServerEspNow || espnowDmrUplinkQueue == nullptr) return;
    if (packet->payloadLen < 55) return;
    EspNowDmrNetPacket pkt = {};
    pkt.type = ESPNOW_TYPE_DMR_UP;
    pkt.len  = packet->payloadLen > 60 ? 60 : packet->payloadLen;
    memcpy(pkt.data, packet->payload, pkt.len);
    xQueueSend(espnowDmrUplinkQueue, &pkt, 0);
  }

  // 0x01 Text → POCSAG: JSON {"ric":<uint32>,"func":<uint8>,"msg":"<string>"}
  else if (packet->appId == MESH_APP_TEXT) {
    if (!pocsagServerEspNow || espnowPocsagQueue == nullptr) return;
    if (packet->payloadLen < 2) return;
    char buf[201] = {};
    int len = packet->payloadLen > 200 ? 200 : packet->payloadLen;
    memcpy(buf, packet->payload, len);
    JsonDocument doc;
    if (deserializeJson(doc, buf) != DeserializationError::Ok) return;
    EspNowPocsagPacket pkt = {};
    pkt.type       = ESPNOW_TYPE_POCSAG;
    pkt.ric        = doc["ric"].as<uint32_t>();
    pkt.functional = doc["func"].as<uint8_t>();
    const char* msg = doc["msg"] | "";
    strncpy(pkt.message, msg, POCSAG_MSG_MAX_LEN);
    pkt.message[POCSAG_MSG_MAX_LEN] = '\0';
    xQueueSend(espnowPocsagQueue, &pkt, 0);
  }

  // Announces go to the coordinator; we only see one addressed to us or to everyone
  else if (packet->appId == MESH_APP_ANNOUNCE) {
    if (espnowDebug && packet->payloadLen > 0) {
      char name[65] = {};
      int len = packet->payloadLen > 64 ? 64 : packet->payloadLen;
      memcpy(name, packet->payload, len);
      addLogMessage(String("[MESH] Node: ") + name);
    }
  }
}

// ── Mesh inbox: Channel 1 chat and 112 emergency messages (v2) ─────────────
// The library hands every v2 message for this node to onReceiveV2 (112 always, chat when addressed to
// our Wijk and to everyone or us), after its own 112 repeat/flood guard. We keep the last
// MESH_INBOX_SIZE chat / 112 messages in RAM (PSRAM when the board has it; lost at reboot). The mesh
// task logs new ones and puts 112 alerts on the screen; the web page reads them (/api/mesh/inbox).
// A node never repeats 112 (library default), so the hotspot adds nothing to a 112 storm.
static MeshInboxMsg*     _inbox      = nullptr;      // ring buffer, MESH_INBOX_SIZE entries
static SemaphoreHandle_t _inboxMutex = nullptr;
static uint32_t          _inboxSeq   = 0;            // messages received so far (id of the next one)
static uint32_t          _inboxRead  = 0;            // ids below this were seen on the web page
static uint32_t          _inboxLogged = 0;           // ids below this were logged / shown by the mesh task
static volatile uint32_t _inboxDirtyMs = 0;          // changed at (timeMark); 0 = saved
static void inboxDirty() { _inboxDirtyMs = timeMark(millis()); }

// Sending: requests from the web / TFT tasks go through a queue, so only the mesh task talks to the
// library. One result is kept: the last request handled.
struct MeshSendReq { uint32_t req; bool is112; bool all; bool home; char text[MESH_SEND_MAX + 1]; };
static QueueHandle_t     _sendQ = nullptr;
static volatile uint32_t _sendReqSeq = 0;           // last request number handed out
static volatile uint32_t _sendDone = 0;             // last request number handled
static volatile bool     _sendOk = false;           // its result
static char              _sendErr[64] = "";

static bool inboxIsText(uint8_t t) { return t == UM_PAYLOAD_CHAT_TEXT || t == UM_PAYLOAD_EMERGENCY_TEXT; }

// Home channel: what the web page wants (under _coordMux), set in the library by the mesh task
struct HomeChannel { char name[24]; char salt[32]; char key[33]; };   // the sizes of UMChannelSlot
static HomeChannel       _homeWanted = {};
static volatile bool     _homeChanged = false;
static volatile bool     _homeOn = false;           // set in the library
static volatile uint32_t _homeHeard = 0;            // packets received on it since then
static volatile uint32_t _homeHeardMs = 0;

static void onMeshReceiveV2(const MeshPacketV2* pkt, const uint8_t* plain, size_t plainLen,
                            bool is112, const uint8_t* senderMac) {
  if (_homeOn && meshObj->findChannelSlotByHash(pkt->channelHash) == MESH_SLOT_HOME) {   // readings count too
    _homeHeardMs = millis();
    _homeHeard = _homeHeard + 1;
  }
  // Chat and 112 only (sensor data and the like have their own users)
  if (!_inbox || !(is112 || inboxIsText(pkt->payloadType))) return;
  if (xSemaphoreTake(_inboxMutex, pdMS_TO_TICKS(20)) != pdTRUE) return;
  MeshInboxMsg& m = _inbox[_inboxSeq % MESH_INBOX_SIZE];
  memset(&m, 0, sizeof(m));
  m.id    = _inboxSeq;
  m.ms    = millis();
  time_t now = time(nullptr);
  m.epoch = now > 1700000000 ? (uint32_t)now : 0;     // 0 = clock not set (no NTP yet)
  memcpy(m.src, pkt->srcMac, 6);
  memcpy(m.wijk, pkt->originWijkMac, 6);
  m.is112 = is112;
  m.slot  = is112 ? 1 : (int8_t)meshObj->findChannelSlotByHash(pkt->channelHash);
  // Wijk name, when the Wijk discovery knows it
  const UMWijkEntry* w = meshObj->wijkDirectory().find(pkt->originWijkMac);
  if (w && w->wijkName[0]) strlcpy(m.wijkName, w->wijkName, sizeof(m.wijkName));
  // Text: printable only (a binary payload, e.g. a biometric 112, shows as its size)
  if (inboxIsText(pkt->payloadType)) {
    size_t n = 0;
    for (size_t i = 0; i < plainLen && n < sizeof(m.text) - 1; i++) {
      uint8_t c = plain[i];
      if (c >= 0x20 && c != 0x7F) m.text[n++] = (char)c;   // UTF-8 bytes (>= 0x80) are kept
      else if (c == '\n' || c == '\t') m.text[n++] = ' ';
    }
  } else {
    snprintf(m.text, sizeof(m.text), "[%u bytes, type 0x%02X]", (unsigned)plainLen, pkt->payloadType);
  }
  _inboxSeq++;
  inboxDirty();
  xSemaphoreGive(_inboxMutex);
}

// "A1:40:21" (last 3 bytes), the short form the UniversalMesh pages use
static void meshShortMac(const uint8_t* mac, char* out) {
  snprintf(out, 9, "%02X:%02X:%02X", mac[3], mac[4], mac[5]);
}

// 112 to MQTT (received and sent) and Telegram (received only), when those services are on and their
// "forward 112" setting is (Telegram / MQTT pages).
// MQTT: {"dir":"in"|"out","from":"A1:40:21","wijk":"Roof-East","text":"...","time":1766586145,"by":"PD2EMC-99"}
static void forward112(const MeshInboxMsg& m, const String& from) {
  String by = meshObj->nodeName();
  if (mqtt112Forward && isMqttConnected()) {
    JsonDocument doc;
    char src[9], wijk[9];
    meshShortMac(m.src, src);
    meshShortMac(m.wijk, wijk);
    doc["dir"]  = m.out ? "out" : "in";
    doc["from"] = src;
    doc["wijk"] = m.wijkName[0] ? m.wijkName : wijk;
    doc["text"] = m.text;
    if (m.epoch) doc["time"] = m.epoch;
    doc["by"]   = by;
    String payload;
    serializeJson(doc, payload);
    publishMqtt(MQTT_MESH_112_TOPIC, payload);
  }
  if (!m.out && telegramEnabled && telegram112Forward) {
    char when[24] = "";
    if (m.epoch) {
      time_t t = m.epoch;
      struct tm tm;
      localtime_r(&t, &tm);
      strftime(when, sizeof(when), "%d-%m-%Y %H:%M", &tm);
    }
    String msg = String("\xF0\x9F\x9A\xA8 112 EMERGENCY (UniversalMesh)\n") + m.text +
                 "\n\nFrom: " + from + (when[0] ? String("\nTime: ") + when : String("")) +
                 "\nReceived by: " + by;
    if (!sendTelegramMessage(msg, true)) addLogMessage("[MESH] 112 not forwarded to Telegram (queue full)");
  }
}

// Mesh task: log new messages, 112 on the screen
static void inboxAnnounceNew() {
  while (_inbox && _inboxLogged < _inboxSeq) {
    MeshInboxMsg m;
    if (xSemaphoreTake(_inboxMutex, pdMS_TO_TICKS(20)) != pdTRUE) return;
    if (_inboxSeq - _inboxLogged > MESH_INBOX_SIZE) _inboxLogged = _inboxSeq - MESH_INBOX_SIZE;   // overwritten
    m = _inbox[_inboxLogged % MESH_INBOX_SIZE];
    _inboxLogged++;
    xSemaphoreGive(_inboxMutex);
    if (m.out) continue;                              // sent by us: logged when it was sent
    char src[9], wijk[9];
    meshShortMac(m.src, src);
    meshShortMac(m.wijk, wijk);
    String from = String(src) + " @ " + (m.wijkName[0] ? String(m.wijkName) : String(wijk));
    bool home = !m.is112 && m.slot == MESH_SLOT_HOME;
    String ch = meshChannelName(m);
    // Home is private: who sent it, not the text (the log goes to Serial, the web page and files)
    if (home) addLogMessage("[MESH] Home message from " + from + ", " + String((unsigned)strlen(m.text)) + " characters");
    else addLogMessage(String(m.is112 ? "[MESH] 112 ALERT " : "[MESH] Chat Ch ") + (m.is112 ? "" : ch + " ") +
                       "from " + from + ": " + m.text);
    if (m.is112) forward112(m, from);
    // On the screen: 112 = red alarm screen until a button push; Ch 1 / Home = short notice when no call is on
    if (!m.is112 && !(home ? meshHomeNotice : meshCh1Notice)) continue;   // switched off (still logged / in the inbox)
    if (!m.is112 && quietHoursNow()) continue;                            // the same in the quiet hours
#if BOARD_HAS_TFT
    tftMeshMessage(m.is112, ch.c_str(), from.c_str(), m.text);
#else
    if (m.is112) oledNotify("112 EMERGENCY", m.text, ("from " + from).c_str(), 120000, true);
    else         oledNotify((home ? String("Mesh Home") : "Mesh Ch " + ch).c_str(), m.text, from.c_str(), 8000, false);
#endif
  }
}

// ── Inbox on flash: /mesh_inbox.bin ─────────────────────────────────────────
// Header "MIB1", uint16 entry size, uint16 count, uint16 unread, then the entries oldest first.
// Written by the mesh task a few seconds after a change (messages are rare: little flash wear), to a
// temp file renamed over the old one. A file from another firmware (other entry size) is ignored.
static const char* INBOX_FILE = "/mesh_inbox.bin";
static const char* INBOX_TMP  = "/mesh_inbox.tmp";

static void inboxLoad() {
  File f = LittleFS.open(INBOX_FILE, "r");
  if (!f) return;
  uint8_t hdr[10];
  uint16_t size = 0, count = 0, unread = 0;
  bool ok = f.read(hdr, sizeof(hdr)) == sizeof(hdr) && memcmp(hdr, "MIB1", 4) == 0;
  if (ok) {
    size = hdr[4] | (hdr[5] << 8);
    count = hdr[6] | (hdr[7] << 8);
    unread = hdr[8] | (hdr[9] << 8);
    ok = size == sizeof(MeshInboxMsg) && count <= MESH_INBOX_SIZE && unread <= count &&
         f.size() == sizeof(hdr) + (size_t)count * size;
  }
  int n = 0;
  if (ok) {
    for (; n < count; n++) {
      MeshInboxMsg& m = _inbox[n];
      if (f.read((uint8_t*)&m, sizeof(m)) != sizeof(m)) break;
      m.id = n;
      m.ms = 0;
      m.restored = true;
      m.text[sizeof(m.text) - 1] = 0;
      m.wijkName[sizeof(m.wijkName) - 1] = 0;
    }
  }
  f.close();
  if (!ok || n != count) {
    memset(_inbox, 0, MESH_INBOX_SIZE * sizeof(MeshInboxMsg));
    addLogMessage("[MESH] Saved inbox not readable (other firmware?) - starting empty");
    return;
  }
  _inboxSeq = _inboxLogged = n;                       // not announced again
  _inboxRead = n - unread;                            // the unread ones stay new
  addLogMessage("[MESH] Inbox: " + String(n) + " message(s) from before the reboot" +
                (unread ? ", " + String(unread) + " new" : String("")));
}

static void inboxSaveIfDirty() {
  uint32_t d = _inboxDirtyMs;
  if (!d || millis() - d < 3000) return;              // wait for a quiet moment (several changes = one write)
  if (xSemaphoreTake(_inboxMutex, pdMS_TO_TICKS(20)) != pdTRUE) return;
  uint32_t seq = _inboxSeq, first = seq > MESH_INBOX_SIZE ? seq - MESH_INBOX_SIZE : 0;
  uint16_t count = seq - first;
  uint16_t unread = seq - max(_inboxRead, first);
  size_t bytes = (size_t)count * sizeof(MeshInboxMsg);
  // copy out under the lock, write without it (the receive callback must not wait for the flash)
  uint8_t* buf = bytes ? (uint8_t*)heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) : nullptr;
  if (bytes && !buf) buf = (uint8_t*)malloc(bytes);
  if (bytes && !buf) { xSemaphoreGive(_inboxMutex); return; }   // try again next time
  for (uint32_t id = first, i = 0; id < seq; id++, i++)
    memcpy(buf + i * sizeof(MeshInboxMsg), &_inbox[id % MESH_INBOX_SIZE], sizeof(MeshInboxMsg));
  if (_inboxDirtyMs == d) _inboxDirtyMs = 0;          // a change after this copy keeps it dirty
  xSemaphoreGive(_inboxMutex);

  if (!count) {
    LittleFS.remove(INBOX_FILE);
    return;
  }
  uint8_t hdr[10] = {'M', 'I', 'B', '1',
                     (uint8_t)(sizeof(MeshInboxMsg) & 0xFF), (uint8_t)(sizeof(MeshInboxMsg) >> 8),
                     (uint8_t)(count & 0xFF), (uint8_t)(count >> 8), (uint8_t)(unread & 0xFF), (uint8_t)(unread >> 8)};
  File f = LittleFS.open(INBOX_TMP, "w");
  bool ok = f && f.write(hdr, sizeof(hdr)) == sizeof(hdr) && f.write(buf, bytes) == bytes;
  if (f) f.close();
  free(buf);
  if (ok) {
    LittleFS.remove(INBOX_FILE);
    ok = LittleFS.rename(INBOX_TMP, INBOX_FILE);
  }
  if (!ok) {
    LittleFS.remove(INBOX_TMP);
    addLogMessage("[MESH] Could not save the inbox (LittleFS full?)");
  }
}

// Mesh task: send what the web page / device menu asked for, and keep it in the inbox
static void meshSendPending() {
  MeshSendReq r;
  if (!_sendQ || xQueueReceive(_sendQ, &r, 0) != pdTRUE) return;
  size_t len = strlen(r.text);
  bool ok;
  if (r.is112) {
    ok = meshObj->sendEmergency112(UM_PAYLOAD_EMERGENCY_TEXT, (const uint8_t*)r.text, len, 0x01);
  } else if (r.home) {
    ok = _homeOn && meshObj->sendHome(UM_PAYLOAD_CHAT_TEXT, 0x01, (const uint8_t*)r.text, len);   // false = never sent unencrypted
  } else {
    uint8_t target[6];
    memset(target, r.all ? 0xFF : 0x00, 6);         // FF..FF = all Wijks, 00..00 = own Wijk only
    ok = meshObj->sendV2Dial(UM_CHANNEL_1_NAME, target, nullptr, UM_PAYLOAD_CHAT_TEXT, 0x01,
                             (const uint8_t*)r.text, len, false, 4);
  }
  if (!ok) {
    strlcpy(_sendErr, r.is112 ? "not sent: the same 112 was sent less than a minute ago"
                              : "not sent: the mesh refused it", sizeof(_sendErr));
    addLogMessage(String("[MESH] ") + (r.is112 ? "112" : r.home ? "Home" : "Ch 1") + " " + _sendErr);
  } else {
    if (r.home) addLogMessage("[MESH] Home message sent, " + String((unsigned)len) + " characters");
    else addLogMessage(String(r.is112 ? "[MESH] 112 SENT to all Wijks: " : (r.all ? "[MESH] Ch 1 sent to all Wijks: " : "[MESH] Ch 1 sent to own Wijk: ")) + r.text);
    if (_inbox && xSemaphoreTake(_inboxMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
      bool allRead = _inboxRead == _inboxSeq;
      MeshInboxMsg& m = _inbox[_inboxSeq % MESH_INBOX_SIZE];
      memset(&m, 0, sizeof(m));
      m.id = _inboxSeq;
      m.ms = millis();
      time_t now = time(nullptr);
      m.epoch = now > 1700000000 ? (uint32_t)now : 0;
      memcpy(m.src, meshObj->localMac(), 6);
      memcpy(m.wijk, meshObj->homeWijkMac(), 6);
      strlcpy(m.wijkName, meshObj->homeWijkName(), sizeof(m.wijkName));
      m.is112 = r.is112;
      m.slot = r.is112 ? 1 : r.home ? MESH_SLOT_HOME : 0;
      m.out = true;
      m.allWijks = r.is112 || (r.all && !r.home);
      strlcpy(m.text, r.text, sizeof(m.text));
      _inboxSeq++;
      if (allRead) _inboxRead = _inboxSeq;          // our own message is never "new"
      inboxDirty();
      MeshInboxMsg copy = m;
      xSemaphoreGive(_inboxMutex);
      if (copy.is112) forward112(copy, "this hotspot");   // MQTT only (Telegram: received ones)
    }
  }
  _sendOk = ok;
  _sendDone = r.req;
}

// ── Coordinator: choice, found, lost (mesh task, after every update()) ─────
static void coordinatorTick(const String &nodeName) {
  uint32_t now = millis();
  static uint32_t shownMs = 0, scanMs = 0;

  if (_coordChosen) {
    uint8_t want[6];
    portENTER_CRITICAL(&_coordMux);
    memcpy(want, _coordWanted, 6);
    _coordChosen = false;
    portEXIT_CRITICAL(&_coordMux);
    _coord->choose(*meshObj, want, now);
  }
  if (_coordScan && now - scanMs >= 20000) {
    _coordScan = false;
    scanMs = now;
    meshObj->scanLocalWijks();
  }

  Coordinator::Event ev = _coord->tick(*meshObj, now);
  if (ev != Coordinator::NONE || _coord->found() != _coordinatorFound || now - shownMs >= 500) {
    shownMs = now;
    portENTER_CRITICAL(&_coordMux);
    memcpy(_coordinatorMac, _coord->mac(), 6);
    memcpy(_coordSeen, _coord->seen(), COORD_SEEN_BYTES);
    _coordinatorFound = _coord->found();
    portEXIT_CRITICAL(&_coordMux);
  }
  if (ev == Coordinator::FOUND) {
    addLogMessage("[MESH] Coordinator found: " + macText(_coord->mac()));
    // As the sensor nodes: heartbeat + our name at once
    uint8_t heartbeat = 0x01, to[6];
    memcpy(to, _coord->mac(), 6);
    meshObj->send(to, MESH_TYPE_DATA, MESH_APP_HEARTBEAT, &heartbeat, 1, 4);
    meshObj->send(to, MESH_TYPE_DATA, MESH_APP_ANNOUNCE,
                  (const uint8_t*)nodeName.c_str(), nodeName.length(), 4);
  } else if (ev == Coordinator::LOST) {
    addLogMessage("[MESH] Coordinator " + macText(_coord->mac()) + " is silent, " +
                  (_coord->fixed() ? "waiting for it" : "searching for another one"));
  }
  if (_coord->pingDue(now)) {
    uint8_t ALL[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    meshObj->send(ALL, MESH_TYPE_PING, 0x00, nullptr, 0, 4);
  }
}

// ── Home channel (mesh task: the library's channels are only used there) ─────
// configureFromConfig() sets more than the channels: everything else gets the value it has now.
static void homeApply(const String &nodeName, float lat, float lon) {
  static_assert(MESH_SLOT_HOME == UM_WIJK_CHANNEL_SLOT, "Home channel slot");
  static_assert(sizeof(HomeChannel::name) == sizeof(UMChannelSlot::channelId) && sizeof(HomeChannel::salt) == sizeof(UMChannelSlot::salt) &&
                sizeof(HomeChannel::key) == sizeof(UMChannelSlot::key), "Home channel sizes");
  UMNodeConfig *cfg = (UMNodeConfig*)heap_caps_calloc(1, sizeof(UMNodeConfig), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!cfg) cfg = (UMNodeConfig*)calloc(1, sizeof(UMNodeConfig));
  if (!cfg) return;                                  // no memory now: tried again, _homeChanged stays set
  UMConfig::loadDefaults(*cfg);                      // as the library's constructor
  strlcpy(cfg->nodeName, nodeName.c_str(), sizeof(cfg->nodeName));
  cfg->latitude = lat;
  cfg->longitude = lon;
  if (!umMacIsZero(meshObj->preferredWijkMac())) umMacToString(meshObj->preferredWijkMac(), cfg->preferredWijkMac);
  UMChannelSlot &s = cfg->channels[MESH_SLOT_HOME];
  portENTER_CRITICAL(&_coordMux);
  memcpy(s.channelId, _homeWanted.name, sizeof(s.channelId));
  memcpy(s.salt, _homeWanted.salt, sizeof(s.salt));
  memcpy(s.key, _homeWanted.key, sizeof(s.key));
  _homeChanged = false;
  portEXIT_CRITICAL(&_coordMux);
  s.enabled = s.channelId[0] && s.key[0];            // without a key the library takes one that every board knows
  meshObj->configureFromConfig(*cfg);
  _homeHeard = 0;
  _homeOn = meshObj->channelAt(MESH_SLOT_HOME).valid;
  addLogMessage(_homeOn ? "[MESH] Home channel on: " + String(s.channelId) : String("[MESH] Home channel off"));
  memset(cfg, 0, sizeof(*cfg));
  free(cfg);
}

// ── Background mesh task ───────────────────────────────────────────────────
static void espnowMeshTask(void* param) {
  uint8_t tmpMac[6];
  int waitMs = 0;
  // 20 s: the Wi-Fi task waits up to 10 s for the modem init before it starts the radio, so a
  // 10 s wait here could run out just as the driver comes up.
  while (esp_wifi_get_mac(WIFI_IF_STA, tmpMac) != ESP_OK && waitMs < 20000) {
    vTaskDelay(100 / portTICK_PERIOD_MS);
    waitMs += 100;
  }
  if (waitMs >= 20000) {
    addLogMessage("[MESH] WiFi driver not ready — aborting");
    vTaskDelete(nullptr);
    return;
  }

  void* mem = heap_caps_malloc(sizeof(UniversalMesh), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  bool inPsram = (mem != nullptr);
  if (!mem) mem = heap_caps_malloc(sizeof(UniversalMesh), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!mem) {
    addLogMessage("[MESH] Not enough memory for UniversalMesh (" + String((unsigned)sizeof(UniversalMesh)) + " bytes)");
    vTaskDelete(nullptr);
    return;
  }
  void* cm = heap_caps_calloc(1, sizeof(Coordinator) + COORD_SEEN_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!cm) cm = heap_caps_calloc(1, sizeof(Coordinator) + COORD_SEEN_BYTES, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!cm) {
    addLogMessage("[MESH] Not enough memory for UniversalMesh");
    heap_caps_free(mem);
    vTaskDelete(nullptr);
    return;
  }
  _coord = new (cm) Coordinator();
  _coordSeen = (Coordinator::Seen*)((uint8_t*)cm + sizeof(Coordinator));
  meshObj = new (mem) UniversalMesh();
  addLogMessage("[MESH] UniversalMesh " UM_VERSION ", " + String((unsigned)sizeof(UniversalMesh) / 1024.0f, 1) +
                " KB in " + (inPsram ? "PSRAM" : "internal RAM"));

  // Name and location for the Wijk: the coordinator lists us under this name (v2 default: "UM-Client").
  // Sent with every registration (every 60 s), so a changed callsign shows up there within a minute.
  String nodeName = userCallsign;
  if (userDmrSsid > 0) nodeName += "-" + String(userDmrSsid);
  meshObj->setNodeName(nodeName.c_str());
  float lat = atof(hotspotLatitude.c_str()), lon = atof(hotspotLongitude.c_str());
  if (lat != 0.0f || lon != 0.0f) meshObj->setLocation(lat, lon);
  if (_homeWanted.name[0]) homeApply(nodeName, lat, lon);
  else _homeChanged = false;

  // Always a node — the coordinator is a separate dedicated device
  if (!meshObj->begin(ESPNOW_MESH_CHANNEL, MESH_NODE)) {
    addLogMessage("[MESH] Init failed");
    vTaskDelete(nullptr);
    return;
  }
  meshObj->onReceive(onMeshReceive);
  // Chat / 112 inbox (v2): PSRAM when the board has it
  _inboxMutex = xSemaphoreCreateMutex();
  _inbox = (MeshInboxMsg*)heap_caps_calloc(MESH_INBOX_SIZE, sizeof(MeshInboxMsg), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!_inbox) _inbox = (MeshInboxMsg*)heap_caps_calloc(MESH_INBOX_SIZE, sizeof(MeshInboxMsg), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (_inbox && _inboxMutex) inboxLoad();            // messages from before the reboot
  if (_inbox && _inboxMutex) meshObj->onReceiveV2(onMeshReceiveV2);
  else addLogMessage("[MESH] Not enough memory for the chat / 112 inbox");
  _sendQ = xQueueCreate(2, sizeof(MeshSendReq));     // Ch 1 / 112 sending (web page, device menu)
  _meshReady = true;

  uint8_t broadcast[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

  _coordChosen = false;
  _coord->begin(*meshObj, _coordWanted);

  // The node name in the PING: every coordinator that hears it lists us. With a chosen one: without the name
  addLogMessage("[MESH] Ready — node (" + nodeName + "), " +
                (_coord->fixed() ? "waiting for coordinator " + macText(_coordWanted) : String("searching for coordinator")) + "...");
  meshObj->send(broadcast, MESH_TYPE_PING, 0x00, _coord->fixed() ? nullptr : (const uint8_t*)nodeName.c_str(),
                _coord->fixed() ? 0 : nodeName.length(), 4);

  unsigned long lastHeartbeat = 0;

  for (;;) {
    meshObj->update();
    if (_homeChanged) homeApply(nodeName, lat, lon);
    coordinatorTick(nodeName);                       // before anything is sent
    inboxAnnounceNew();
    meshSendPending();
    if (_inbox) inboxSaveIfDirty();
    unsigned long now = millis();

    // All nodes (sender and receiver) announce themselves once coordinator is known
    if (_coordinatorFound && now - lastHeartbeat >= HEARTBEAT_INTERVAL) {
      lastHeartbeat = now;
      meshObj->send(_coordinatorMac, MESH_TYPE_DATA, MESH_APP_ANNOUNCE,
                (const uint8_t*)nodeName.c_str(), nodeName.length(), 4);
    }

    vTaskDelay(10 / portTICK_PERIOD_MS);
  }
}

// ── Public API ─────────────────────────────────────────────────────────────

static void homeWant() {                             // the settings, for the mesh task
  HomeChannel h = {};
  strlcpy(h.name, meshHomeName.c_str(), sizeof(h.name));
  strlcpy(h.salt, meshHomeSalt.c_str(), sizeof(h.salt));
  strlcpy(h.key,  meshHomeKey.c_str(),  sizeof(h.key));
  portENTER_CRITICAL(&_coordMux);
  _homeWanted = h;
  _homeChanged = true;
  portEXIT_CRITICAL(&_coordMux);
}

void initEspNow() {
  if (!umParseMacString(espnowCoordinator.substring(0, 17).c_str(), _coordWanted)) memset(_coordWanted, 0, 6);
  strlcpy(_coordWantedName, espnowCoordinator.substring(18).c_str(), sizeof(_coordWantedName));
  homeWant();
  espnowDmrNetQueue = xQueueCreate(8, sizeof(EspNowDmrNetPacket));
  if (!espnowDmrNetQueue) {
    addLogMessage("[MESH] Failed to create DMR queue");
    return;
  }
  espnowDmrUplinkQueue = xQueueCreate(16, sizeof(EspNowDmrNetPacket));
  espnowPocsagQueue = xQueueCreate(8, sizeof(EspNowPocsagPacket));
  if (!espnowPocsagQueue) {
    addLogMessage("[MESH] Failed to create POCSAG queue");
    return;
  }
  xTaskCreatePinnedToCore(espnowMeshTask, "espnow_mesh", 8192, nullptr, 1, nullptr, 0);
}

void espnowSendDmrNetPacket(const uint8_t* dmrdPacket, uint8_t len) {
  if (!_meshReady || !espnowSenderEnabled) return;
  if (len > 60) len = 60;
  uint8_t broadcast[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
  // A new call (DMRD bytes 16-19 = stream ID): first tell the nodes which network it comes from
  if (len >= 20) {
    uint32_t sid = ((uint32_t)dmrdPacket[16] << 24) | ((uint32_t)dmrdPacket[17] << 16) |
                   ((uint32_t)dmrdPacket[18] << 8)  |  (uint32_t)dmrdPacket[19];
    if (sid != _dmrLastStreamId) {
      _dmrLastStreamId = sid;
      String net = dmrNetworkName();
      if (!net.length()) net = "?";                 // unknown (XLX, custom server): never an empty payload
      if (net.length() > sizeof(_dmrNetName) - 1) net = net.substring(0, sizeof(_dmrNetName) - 1);
      meshObj->send(broadcast, MESH_TYPE_DATA, MESH_APP_DMR_NET, (const uint8_t*)net.c_str(), net.length(), espnowDmrHops);
    }
  }
  // appId 0x02 Raw Hex: raw DMRD bytes
  meshObj->send(broadcast, MESH_TYPE_DATA, MESH_APP_RAW, dmrdPacket, len, espnowDmrHops);
}

const char* espnowDmrNetworkName() { return _dmrNetName; }

void espnowSendDmrUplink(const uint8_t* dmrdPacket, uint8_t len) {
  if (!_meshReady || !dmrServerEspNow) return;
  if (len > 60) len = 60;
  uint8_t broadcast[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
  meshObj->send(broadcast, MESH_TYPE_DATA, MESH_APP_DMR_UP, dmrdPacket, len, espnowDmrHops);
}

bool espnowUplinkReady() {
  return _meshReady && dmrServerEspNow;
}

void espnowSendPocsagPacket(uint32_t ric, uint8_t functional, const String& message) {
  if (!_meshReady || !espnowSenderEnabled || !espnowPocsagEnabled) return;
  // appId 0x01 Text: JSON {"ric":<uint32>,"func":<uint8>,"msg":"<string>"}
  JsonDocument doc;
  doc["ric"]  = ric;
  doc["func"] = functional;
  doc["msg"]  = message.length() > MESH_POCSAG_MSG_MAX
                  ? message.substring(0, MESH_POCSAG_MSG_MAX)
                  : message;
  String payload;
  serializeJson(doc, payload);
  uint8_t broadcast[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
  meshObj->send(broadcast, MESH_TYPE_DATA, MESH_APP_TEXT,
            (const uint8_t*)payload.c_str(), (uint8_t)payload.length(), 4);
}

#endif  // ESPNOW_SENDER

// ── Mesh status JSON ─────────────────────────────────────────────────────────
// Always compiled. [{mac, status}, ...]: the coordinator, plus on a receiver where its DMR comes from.
#if ESPNOW_SENDER
// Names from the mesh (Wijk name) go into JSON: keep printable characters, drop quotes and backslashes
static String meshJsonText(const char* s) {
  String out;
  for (; *s; s++) if (*s >= 0x20 && *s < 0x7F && *s != '"' && *s != '\\') out += *s;
  return out;
}
#endif

String espnowGetPeerStatusJson() {
  #if ESPNOW_SENDER
  // The hotspot is always a mesh node; the coordinator (a separate device) keeps the list of nodes.
  // Line 1: the coordinator. Green = found, orange = still searching, grey = UniversalMesh off.
  // Line 2: the Wijk (v2): registered under our callsign = green, not (yet) = orange.
  // Line 3 (receiver only): where the DMR frames come from. Green = now, orange = earlier / nothing yet.
  // Last line: library version and packet counters (no dot).
  char mac[18];
  String json = "[";
  if (!_meshReady) {
    json += "{\"mac\":\"UniversalMesh off (sender and relays off)\",\"status\":\"none\"}";
  } else if (_coordinatorFound) {
    json += "{\"mac\":\"coordinator " + macText(_coordinatorMac) + "\",\"status\":\"ok\"}";
  } else if (espnowCoordinator.length()) {
    json += "{\"mac\":\"no answer from coordinator " + meshJsonText(espnowCoordinator.c_str()) + "\",\"status\":\"idle\"}";
  } else {
    json += "{\"mac\":\"searching for the coordinator\",\"status\":\"idle\"}";
  }
  if (_meshReady) {
    if (meshObj->isRegisteredWithWijk()) {
      const char* wn = meshObj->homeWijkName();
      json += ",{\"mac\":\"Wijk " + (wn[0] ? meshJsonText(wn) : String("(no name)")) + ", registered as " +
              meshJsonText(meshObj->nodeName()) + "\",\"status\":\"ok\"}";
    } else {
      json += ",{\"mac\":\"Wijk: not registered yet (as " + meshJsonText(meshObj->nodeName()) + ")\",\"status\":\"idle\"}";
    }
  }
  if (_meshReady && dmrServerEspNow) {
    if (_dmrFromLastSeen == 0) {
      json += ",{\"mac\":\"DMR from: nothing received yet\",\"status\":\"idle\"}";
    } else {
      snprintf(mac, sizeof(mac), "%02X:%02X:%02X:%02X:%02X:%02X",
               _dmrFromMac[0], _dmrFromMac[1], _dmrFromMac[2],
               _dmrFromMac[3], _dmrFromMac[4], _dmrFromMac[5]);
      uint32_t ago = (millis() - _dmrFromLastSeen) / 1000;
      String when = ago < 120 ? String(ago) + " s ago" : String(ago / 60) + " min ago";
      String line = "DMR from " + String(mac);
      if (_dmrFromRptId) line += " (ID " + String(_dmrFromRptId) + ")";
      line += ", " + when;
      json += ",{\"mac\":\"" + line + "\",\"status\":\"" + (ago < 10 ? "ok" : "idle") + "\"}";
    }
  }
  if (_meshReady) {
    const UMMeshStats& st = meshObj->stats();
    json += ",{\"mac\":\"UniversalMesh " UM_VERSION " - TX " + String(st.txPackets) + ", RX " + String(st.rxPackets) +
            ", relayed " + String(st.forwardedMesh) + "\",\"status\":\"info\"}";
  }
  json += "]";
  return json;
  #else
  return "[]";
  #endif
}

// ── Which coordinator: list and choice (web task) ────────────────────────────
// {"on":bool,"choice":"" or MAC,"name":its name,"list":[{mac,name,rssi,age,used}]}
String espnowGetCoordinatorsJson() {
  #if ESPNOW_SENDER
  String json = "{\"on\":" + String(_meshReady ? "true" : "false") +
                ",\"choice\":\"" + meshJsonText(espnowCoordinator.substring(0, 17).c_str()) +
                "\",\"name\":\"" + meshJsonText(espnowCoordinator.substring(18).c_str()) + "\",\"list\":[";
  if (_meshReady) {
    Coordinator::Seen seen[Coordinator::MAX_SEEN];
    uint8_t mac[6];
    portENTER_CRITICAL(&_coordMux);
    memcpy(seen, _coordSeen, COORD_SEEN_BYTES);
    memcpy(mac, _coordinatorMac, 6);
    bool found = _coordinatorFound;
    portEXIT_CRITICAL(&_coordMux);
    _coordScan = true;
    uint32_t now = millis();
    bool first = true;
    for (const auto &s : seen) {
      if (!s.used || now - s.ms > 600000) continue;   // not heard for 10 minutes: left out
      json += String(first ? "" : ",") + "{\"mac\":\"" + macText(s.mac) + "\",\"name\":\"" + meshJsonText(s.name) +
              "\",\"rssi\":" + String(s.rssi) + ",\"age\":" + String((now - s.ms) / 1000) +
              ",\"used\":" + (found && Coordinator::same(s.mac, mac) ? "true" : "false") + "}";
      first = false;
    }
  }
  return json + "]}";
  #else
  return "{\"on\":false,\"choice\":\"\",\"name\":\"\",\"list\":[]}";
  #endif
}

bool espnowChooseCoordinator(const String &mac) {
  #if ESPNOW_SENDER
  uint8_t want[6] = {};
  String keep;
  if (mac != "auto") {
    if (mac.length() != 17 || !umParseMacString(mac.c_str(), want) || Coordinator::zero(want) || (want[0] & 1)) return false;
    keep = macText(want);
    String name = espnowCoordinator.startsWith(keep) ? espnowCoordinator.substring(18) : String();
    portENTER_CRITICAL(&_coordMux);
    char heard[20] = {};
    for (int i = 0; _coordSeen && i < Coordinator::MAX_SEEN; i++)
      if (_coordSeen[i].used && Coordinator::same(_coordSeen[i].mac, want)) memcpy(heard, _coordSeen[i].name, sizeof(heard));
    portEXIT_CRITICAL(&_coordMux);
    if (heard[0]) name = meshJsonText(heard);
    if (name.length()) keep += " " + name;             // shown while it does not answer
  }
  espnowCoordinator = keep;
  char keepName[sizeof(_coordWantedName)];
  strlcpy(keepName, keep.substring(18).c_str(), sizeof(keepName));
  portENTER_CRITICAL(&_coordMux);
  memcpy(_coordWanted, want, 6);
  memcpy(_coordWantedName, keepName, sizeof(keepName));
  _coordChosen = true;
  portEXIT_CRITICAL(&_coordMux);
  addLogMessage("[MESH] Coordinator: " + (keep.length() ? keep : String("automatic")));
  return true;
  #else
  return false;
  #endif
}

// ── Which coordinator: the device menu ───────────────────────────────────────
void espnowMeshCoordinatorSet(const uint8_t *mac) {
  #if ESPNOW_SENDER
  portENTER_CRITICAL(&_coordMux);
  if (mac) memcpy(_coordMenu, mac, 6);
  else     memset(_coordMenu, 0, 6);
  _coordMenuNew = true;
  portEXIT_CRITICAL(&_coordMux);
  #else
  (void)mac;
  #endif
}

void processCoordinatorChoice() {
  #if ESPNOW_SENDER
  if (!_coordMenuNew) return;
  uint8_t mac[6];
  portENTER_CRITICAL(&_coordMux);
  memcpy(mac, _coordMenu, 6);
  portEXIT_CRITICAL(&_coordMux);
  bool ok = espnowChooseCoordinator(Coordinator::zero(mac) ? String("auto") : macText(mac));
  portENTER_CRITICAL(&_coordMux);
  if (Coordinator::same(mac, _coordMenu)) _coordMenuNew = false;   // else: another choice meanwhile, next loop
  portEXIT_CRITICAL(&_coordMux);
  extern void saveSettings();
  if (ok) saveSettings();
  #endif
}

int espnowMeshCoordinators(MeshCoordInfo *out, int maxN) {
  #if ESPNOW_SENDER
  if (!_meshReady) return 0;
  Coordinator::Seen seen[Coordinator::MAX_SEEN];
  uint8_t mac[6], want[6];
  char wantName[sizeof(_coordWantedName)];
  portENTER_CRITICAL(&_coordMux);
  memcpy(seen, _coordSeen, COORD_SEEN_BYTES);
  memcpy(mac, _coordinatorMac, 6);
  bool found = _coordinatorFound;
  memcpy(want, _coordMenuNew ? _coordMenu : _coordWanted, 6);
  bool nameFits = Coordinator::same(want, _coordWanted);
  memcpy(wantName, _coordWantedName, sizeof(wantName));
  portEXIT_CRITICAL(&_coordMux);
  _coordScan = true;
  uint32_t now = millis();
  bool fixed = !Coordinator::zero(want), listed = false;
  int n = 0;
  auto add = [&](const uint8_t *m, const char *name) -> MeshCoordInfo * {
    if (n >= maxN) return nullptr;
    int at = n++;                                    // by address, so that the rows stay where they are
    while (at > 0 && memcmp(out[at - 1].mac, m, 6) > 0) { out[at] = out[at - 1]; at--; }
    MeshCoordInfo &c = out[at];
    memset(&c, 0, sizeof(c));
    memcpy(c.mac, m, 6);
    strlcpy(c.name, meshJsonText(name).c_str(), sizeof(c.name));
    c.used = found && Coordinator::same(m, mac);
    c.chosen = fixed && Coordinator::same(m, want);
    return &c;
  };
  for (const auto &s : seen) {
    if (!s.used || now - s.ms > 600000) continue;    // as on the web page
    MeshCoordInfo *c = add(s.mac, s.name);
    if (!c) break;
    if (!c->name[0] && c->chosen && nameFits) strlcpy(c->name, wantName, sizeof(c->name));
    c->heard = true;
    c->rssi = s.rssi;
    c->ageS = (now - s.ms) / 1000;
    if (c->chosen) listed = true;
  }
  if (fixed && !listed) add(want, nameFits ? wantName : "");
  return n;
  #else
  (void)out; (void)maxN;
  return 0;
  #endif
}

// ── Home channel ─────────────────────────────────────────────────────────────
const char *espnowSetHome(const String &name, const String &salt, const String &key) {
  #if ESPNOW_SENDER
  if (!name.length()) {                              // off
    meshHomeName = meshHomeSalt = meshHomeKey = "";
    homeWant();
    return nullptr;
  }
  // The rules of the coordinator (UniversalMesh, UniversalMeshGUI): lengths in bytes
  if (name.length() > 23) return "the name is too long (23 characters at most)";
  if (name == "1" || name == "112") return "channel 1 and 112 already exist, use the name of your Home channel";
  if (salt.length() > 31) return "the salt is too long (31 characters at most)";
  if (!key.length() && !meshHomeKey.length()) return "the key is missing";
  if (key.length() && (key.length() < 16 || key.length() > 32)) return "the key must be 16 to 32 characters";
  for (const String *s : {&name, &salt, &key})
    for (size_t i = 0; i < s->length(); i++) if ((uint8_t)(*s)[i] < 0x20 || (*s)[i] == 0x7F) return "a character that cannot be used";
  meshHomeName = name;
  meshHomeSalt = salt;
  if (key.length()) meshHomeKey = key;
  homeWant();
  return nullptr;
  #else
  (void)name; (void)salt; (void)key;
  return "UniversalMesh is not built in";
  #endif
}

// ── Mesh inbox JSON ──────────────────────────────────────────────────────────
// {"on":bool,"unread":n,"msgs":[{id,ago,t,from,wijk,ch,e,text}, ...]} newest first. markRead: everything
// listed now counts as seen. Always compiled (UniversalMesh off or not built: "on":false).
// Text key of a message (FNV-1a over its text and time; never 0): the web page sends it back with a
// delete. Not the text itself: a text cut in the middle of a UTF-8 character comes back changed.
static uint32_t inboxKey(const MeshInboxMsg& m) {
  uint32_t h = 2166136261u;
  for (const char* p = m.text; *p; p++) { h ^= (uint8_t)*p; h *= 16777619u; }
  h ^= m.epoch; h *= 16777619u;
  return h ? h : 1;
}

static void jsonEsc(String& out, const char* s) {
  for (; *s; s++) {
    unsigned char c = (unsigned char)*s;
    if (c == '"' || c == '\\') { out += '\\'; out += (char)c; }
    else if (c < 0x20) out += ' ';
    else out += (char)c;
  }
}

bool espnowHomeReady() {
  #if ESPNOW_SENDER
  return _meshReady && _homeOn;
  #else
  return false;
  #endif
}

String espnowGetHomeJson() {
  String json = "{\"on\":";
  uint32_t heard = 0, ago = 0;
  #if ESPNOW_SENDER
  json += _homeOn ? "true" : "false";
  heard = _homeHeard;
  ago = heard ? (millis() - _homeHeardMs) / 1000 : 0;
  #else
  json += "false";
  #endif
  json += ",\"name\":\"";
  jsonEsc(json, meshHomeName.c_str());
  json += "\",\"salt\":\"";
  jsonEsc(json, meshHomeSalt.c_str());
  json += "\",\"heard\":" + String(heard) + ",\"ago\":" + String(ago) + "}";
  return json;
}

String espnowGetInboxJson(bool markRead) {
  #if ESPNOW_SENDER
  if (!_meshReady || !_inbox) return "{\"on\":false,\"unread\":0,\"msgs\":[]}";
  String json;
  json.reserve(MESH_INBOX_SIZE * 260 + 64);
  uint32_t seq, first;
  if (xSemaphoreTake(_inboxMutex, pdMS_TO_TICKS(200)) != pdTRUE) return "{\"on\":true,\"unread\":0,\"msgs\":[]}";
  seq = _inboxSeq;
  first = seq > MESH_INBOX_SIZE ? seq - MESH_INBOX_SIZE : 0;
  uint32_t unread = seq - max(_inboxRead, first);
  json = "{\"on\":true,\"unread\":" + String(unread) + ",\"msgs\":[";
  uint32_t nowMs = millis();
  for (uint32_t id = seq; id > first; id--) {
    const MeshInboxMsg& m = _inbox[(id - 1) % MESH_INBOX_SIZE];
    char src[9], wijk[9];
    meshShortMac(m.src, src);
    meshShortMac(m.wijk, wijk);
    if (id != seq) json += ",";
    json += "{\"id\":" + String(m.id) + ",\"k\":" + String(inboxKey(m)) + ",\"ago\":" + String(m.restored ? 0 : (nowMs - m.ms) / 1000) + ",\"t\":" + String(m.epoch) +
            ",\"from\":\"" + src + "\",\"wijk\":\"";
    jsonEsc(json, m.wijkName[0] ? m.wijkName : wijk);
    json += "\",\"ch\":\"" + meshChannelName(m) +
            "\",\"e\":" + (m.is112 ? "true" : "false") + ",\"out\":" + (m.out ? "true" : "false") + ",\"old\":" + (m.restored ? "true" : "false") +
            ",\"all\":" + (m.allWijks ? "true" : "false") + ",\"new\":" + (m.id >= _inboxRead ? "true" : "false") + ",\"text\":\"";
    jsonEsc(json, m.text);
    json += "\"}";
  }
  if (markRead && _inboxRead != seq) { _inboxRead = seq; inboxDirty(); }
  xSemaphoreGive(_inboxMutex);
  json += "]}";
  return json;
  #else
  (void)markRead;
  return "{\"on\":false,\"unread\":0,\"msgs\":[]}";
  #endif
}

void espnowClearInbox() {
  #if ESPNOW_SENDER
  if (!_inbox || xSemaphoreTake(_inboxMutex, pdMS_TO_TICKS(200)) != pdTRUE) return;
  _inboxRead = _inboxLogged = _inboxSeq = 0;
  memset(_inbox, 0, MESH_INBOX_SIZE * sizeof(MeshInboxMsg));
  inboxDirty();
  xSemaphoreGive(_inboxMutex);
  #endif
}

// ── Device menu API (UniversalMesh screen) ──────────────────────────────────
// The Wijk directory belongs to the mesh task; it is read without a lock (small fixed-size entries:
// at worst one row shows a half-updated value once). Strings are always terminated here.
bool espnowMeshReady() {
  #if ESPNOW_SENDER
  return _meshReady;
  #else
  return false;
  #endif
}

int espnowInboxCount() {
  #if ESPNOW_SENDER
  if (!_inbox) return 0;
  return _inboxSeq > MESH_INBOX_SIZE ? MESH_INBOX_SIZE : (int)_inboxSeq;
  #else
  return 0;
  #endif
}

int espnowInboxUnread() {
  #if ESPNOW_SENDER
  if (!_inbox) return 0;
  uint32_t seq = _inboxSeq, first = seq > MESH_INBOX_SIZE ? seq - MESH_INBOX_SIZE : 0;
  return (int)(seq - max(_inboxRead, first));
  #else
  return 0;
  #endif
}

static bool inboxUnreadOf(bool is112) {              // an unread 112, or an unread Home message
  #if ESPNOW_SENDER
  if (!_inbox) return false;
  uint32_t seq = _inboxSeq, first = seq > MESH_INBOX_SIZE ? seq - MESH_INBOX_SIZE : 0;
  for (uint32_t id = max(_inboxRead, first); id < seq; id++) {      // no lock: flags only, read once
    const MeshInboxMsg &m = _inbox[id % MESH_INBOX_SIZE];
    if (!m.out && m.is112 == is112 && (is112 || m.slot == MESH_SLOT_HOME)) return true;
  }
  #else
  (void)is112;
  #endif
  return false;
}
bool espnowInboxUnread112()  { return inboxUnreadOf(true); }
bool espnowInboxUnreadHome() { return inboxUnreadOf(false); }

bool espnowInboxGet(int newest, MeshInboxMsg &out) {
  #if ESPNOW_SENDER
  if (!_inbox || newest < 0 || xSemaphoreTake(_inboxMutex, pdMS_TO_TICKS(100)) != pdTRUE) return false;
  uint32_t seq = _inboxSeq, n = seq > MESH_INBOX_SIZE ? MESH_INBOX_SIZE : seq;
  bool ok = (uint32_t)newest < n;
  if (ok) out = _inbox[(seq - 1 - newest) % MESH_INBOX_SIZE];
  xSemaphoreGive(_inboxMutex);
  return ok;
  #else
  (void)newest; (void)out;
  return false;
  #endif
}

// One message out (device menu). By its id, so a message that came in meanwhile (positions move) is
// never the one deleted. The newer ones move up a place; read / logged counters follow. A wrapped ring
// is first renumbered from 0 (oldest in slot 0), so the slot freed at the end is outside the inbox.
// key (web page): deleted only when the message still has this text key (inboxKey, "k" in the JSON);
// ids are renumbered by a delete, so a page that has not reloaded since a delete elsewhere could
// otherwise hit a different message. 0 = no check (device menu).
bool espnowInboxDelete(uint32_t id, uint32_t key) {
  #if ESPNOW_SENDER
  if (!_inbox || xSemaphoreTake(_inboxMutex, pdMS_TO_TICKS(200)) != pdTRUE) return false;
  uint32_t seq = _inboxSeq, first = seq > MESH_INBOX_SIZE ? seq - MESH_INBOX_SIZE : 0;
  if (id < first || id >= seq ||                                       // gone (overwritten)
      (key && inboxKey(_inbox[id % MESH_INBOX_SIZE]) != key)) {           // not that message any more
    xSemaphoreGive(_inboxMutex);
    return false;
  }
  if (first) {
    std::rotate(_inbox, _inbox + first % MESH_INBOX_SIZE, _inbox + MESH_INBOX_SIZE);
    _inboxRead   = _inboxRead   > first ? _inboxRead   - first : 0;
    _inboxLogged = _inboxLogged > first ? _inboxLogged - first : 0;
    id  -= first;
    seq -= first;
  }
  for (uint32_t i = id; i + 1 < seq; i++) _inbox[i] = _inbox[i + 1];
  seq--;
  memset(&_inbox[seq], 0, sizeof(MeshInboxMsg));
  if (_inboxRead > id) _inboxRead--;
  if (_inboxLogged > id) _inboxLogged--;
  for (uint32_t i = 0; i < seq; i++) _inbox[i].id = i;
  _inboxSeq = seq;
  inboxDirty();
  xSemaphoreGive(_inboxMutex);
  return true;
  #else
  (void)id; (void)key;
  return false;
  #endif
}

void espnowInboxMarkRead() {
  #if ESPNOW_SENDER
  if (_inboxRead != _inboxSeq) { _inboxRead = _inboxSeq; inboxDirty(); }
  #endif
}

bool espnowMeshInfo(MeshInfo &out) {
  memset(&out, 0, sizeof(out));
  #if ESPNOW_SENDER
  if (!_meshReady) return false;
  out.coordFound = _coordinatorFound;
  memcpy(out.coordMac, _coordinatorMac, 6);
  out.registered = meshObj->isRegisteredWithWijk();
  strlcpy(out.wijkName, meshObj->homeWijkName(), sizeof(out.wijkName));
  strlcpy(out.nodeName, meshObj->nodeName(), sizeof(out.nodeName));
  const UMMeshStats &st = meshObj->stats();
  out.tx = st.txPackets;
  out.rx = st.rxPackets;
  out.relayed = st.forwardedMesh;
  out.e112 = st.emergency112;
  out.wijks = espnowMeshWijks(nullptr, 0);
  return true;
  #else
  return false;
  #endif
}

int espnowMeshWijks(MeshWijkInfo *out, int maxN) {
  #if ESPNOW_SENDER
  if (!_meshReady) return 0;
  const WijkDirectory &dir = meshObj->wijkDirectory();
  int n = 0;
  uint32_t now = millis();
  for (size_t i = 0; i < dir.count(); i++) {
    const UMWijkEntry *e = dir.at(i);
    if (!e || !e->valid) continue;
    if (out && n < maxN) {
      MeshWijkInfo &w = out[n];
      memcpy(w.name, e->wijkName, sizeof(w.name));
      w.name[sizeof(w.name) - 1] = 0;
      memcpy(w.mac, e->wijkMac, 6);
      w.hops = e->hops;
      w.rssi = e->rssi;
      w.lat = e->latitude();
      w.lon = e->longitude();
      w.clients = e->clientCount;
      w.ageS = (now - e->lastSeenMs) / 1000;
    }
    n++;
  }
  return out ? (n < maxN ? n : maxN) : n;
  #else
  (void)out; (void)maxN;
  return 0;
  #endif
}

// ── Sending (web page, device menu) ─────────────────────────────────────────
int espnowMeshSend(bool is112, bool allWijks, const char *text, bool home) {
  #if ESPNOW_SENDER
  if (!_meshReady || !_sendQ) { strlcpy(_sendErr, "UniversalMesh is off", sizeof(_sendErr)); return 0; }
  if (home && !_homeOn) { strlcpy(_sendErr, "no Home channel set", sizeof(_sendErr)); return 0; }
  MeshSendReq r = {};
  // printable text only (UTF-8 kept), spaces trimmed, at most MESH_SEND_MAX bytes (not cut inside a character)
  size_t n = 0;
  const char *p = text ? text : "";
  for (; *p && n < MESH_SEND_MAX; p++) {
    unsigned char c = (unsigned char)*p;
    if (c < 0x20 || c == 0x7F) c = ' ';
    if (c == ' ' && (n == 0 || r.text[n - 1] == ' ')) continue;
    r.text[n++] = (char)c;
  }
  if (*p && ((unsigned char)*p & 0xC0) == 0x80) {    // cut inside a UTF-8 character: drop it whole
    while (n && ((unsigned char)r.text[n - 1] & 0xC0) == 0x80) n--;
    if (n && ((unsigned char)r.text[n - 1] & 0xC0) == 0xC0) n--;
  }
  while (n && r.text[n - 1] == ' ') n--;
  r.text[n] = 0;
  if (!n) { strlcpy(_sendErr, "empty message", sizeof(_sendErr)); return 0; }
  r.is112 = is112;
  r.all = allWijks;
  r.home = home && !is112;
  r.req = ++_sendReqSeq;
  if (xQueueSend(_sendQ, &r, pdMS_TO_TICKS(100)) != pdTRUE) { strlcpy(_sendErr, "busy, try again", sizeof(_sendErr)); return 0; }
  return (int)r.req;
  #else
  (void)is112; (void)allWijks; (void)text; (void)home;
  return 0;
  #endif
}

int espnowMeshSendResult(int req) {
  #if ESPNOW_SENDER
  if (req <= 0) return -1;
  if ((uint32_t)req > _sendDone) return 0;
  if ((uint32_t)req < _sendDone) return 1;          // an older request: long done (result not kept)
  return _sendOk ? 1 : -1;
  #else
  (void)req;
  return -1;
  #endif
}

const char *espnowMeshSendError() {
  #if ESPNOW_SENDER
  return _sendErr;
  #else
  return "UniversalMesh is not built in";
  #endif
}
