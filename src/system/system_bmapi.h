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
 * system_bmapi.h - BrandMeister Manager and TGIF Manager (static talkgroups of this hotspot)
 *
 * Requested by users, like the BM Manager of Pi-Star / WPSD: see and change the static talkgroups of
 * the hotspot on the network, and drop the dynamic ones, without the network's self-care page.
 *   - BrandMeister API v2 (https://api.brandmeister.network/v2/, Bearer API key from SelfCare >
 *     Profile settings > API keys): GET /device/{id}, GET|POST /device/{id}/talkgroup,
 *     DELETE /device/{id}/talkgroup/{slot}/{tg}, GET /device/{id}/profile (dynamic talkgroups),
 *     GET /device/{id}/action/dropDynamicGroups/{slot}.
 *   - TGIF Static Talkgroups API v1 (https://api.tgif.network/v1/static-talkgroups/{id}, Bearer token
 *     from TGIF Self Care, one per device): GET, POST and DELETE {"slot":2,"talkgroup":31665}. TGIF has
 *     no API for dynamic talkgroups. Its rules: no polling (one GET when the panel opens or on request).
 *   - {id} is the ID the hotspot logs in with: DMR ID, or DMR ID * 100 + ESSID.
 * Which one is used follows the DMR master in the settings (*.brandmeister.network, *.tgif.network).
 * Keys are stored in NVS ("mmdvm" namespace) as BLOBs: the configuration export skips BLOBs and the
 * NVS viewer shows "(binary data)", so a key never leaves the hotspot; the web page
 * only say whether one is set. HTTPS checks the server certificate (Let's Encrypt roots).
 *
 * All calls run in the web server task (enough internal RAM for HTTPS, like the talkgroup list): the
 * web page calls bmApiRun() from its handlers; the screen (later) uses bmApiRequest() and reads
 * the result with bmApiSnapshot().
 *
 * Ported from fernandofatech's (Fernando Francisco Azevedo, PU2TQF) Community Edition fork
 * (github.com/fernandofatech/esp32-mmdvm-hotspot-ce), all credit to him.
 */
#pragma once
#include <Arduino.h>
#include "src/system/bm_api_logic.h"

enum BmOp : uint8_t { BMOP_NONE, BMOP_LIST, BMOP_ADD, BMOP_DEL, BMOP_DROP };

enum BmErr : uint8_t {
  BME_NONE,
  BME_NOT_SUPPORTED,   // the master is not BrandMeister / TGIF, or TGIF has no such call
  BME_NO_KEY,          // no API key saved for this network
  BME_NO_NETWORK,      // no Wi-Fi / Ethernet
  BME_CONNECT,         // no HTTPS connection (DNS, TLS, timeout)
  BME_CLOCK,           // the clock is not set yet: certificates cannot be checked
  BME_AUTH,            // 401: key wrong, expired or revoked
  BME_FORBIDDEN,       // 403: key not allowed for this device
  BME_NOT_FOUND,       // 404: the network does not know this device ID
  BME_OFFLINE,         // 409 (TGIF): device not connected, Static TG disabled
  BME_REJECTED,        // 400 / 422: talkgroup or slot not accepted, limit reached
  BME_RATE,            // 429: too many requests
  BME_SERVER,          // 5xx and anything else unexpected
  BME_BUSY,            // another call is running
};

static const int BM_MAX_STATIC = 32;
static const int BM_MAX_DYNAMIC = 16;

struct BmApiState {
  uint8_t net;                 // BmNet of the current master
  uint32_t deviceId;
  bool keySet;
  bool busy;                   // a request is waiting or running
  bool fetched;                // the list below came from the network at least once
  BmOp lastOp;
  BmErr err;                   // result of the last call
  int http;                    // HTTP code of the last call (negative = connection error)
  char detail[48];             // extra text from the server (TGIF error code, BM message), may be ""
  unsigned long doneMs;        // millis() when the last call ended
  int staticCount;
  BmTgSlot statics[BM_MAX_STATIC];
  int dynamicCount;            // -1 = unknown (TGIF, or not read)
  BmTgSlot dynamics[BM_MAX_DYNAMIC];
  // BrandMeister device
  bool devFound;
  char devCallsign[12];
  long devMaster;
  char devLastSeen[20];
  // TGIF
  bool tgifEnabled;
  int tgifLimit;
  bool tgifTs1, tgifTs2;
};

uint8_t     bmApiNet();                                // BmNet of the current DMR master (ESP-NOW: other)
const char *bmApiNetName(uint8_t net);                 // "BrandMeister", "TGIF", ""
uint32_t    bmApiDeviceId();
bool        bmApiKeySet(uint8_t net);
bool        bmApiSetKey(uint8_t net, const char *key); // "" clears; false when NVS failed / bad net
bool        bmApiRun(BmOp op, uint32_t tg = 0, uint8_t slot = 2);      // web server task only
void        bmApiRequest(BmOp op, uint32_t tg = 0, uint8_t slot = 2);  // any task
bool        bmApiBusy();
void        bmApiSnapshot(BmApiState *out);
const char *bmApiErrCode(BmErr e);                     // short code for JSON ("auth", "no_key", ...)
const char *bmApiErrText(BmErr e);                     // English sentence (console, log)
void        processBmApi();                            // web server task loop
