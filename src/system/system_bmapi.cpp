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
 * system_bmapi.cpp - BrandMeister Manager and TGIF Manager (see system_bmapi.h)
 *
 * Ported from fernandofatech's (Fernando Francisco Azevedo, PU2TQF) Community Edition fork
 * (github.com/fernandofatech/esp32-mmdvm-hotspot-ce), all credit to him.
 */
#include "src/system/system_bmapi.h"
#include "src/system/system_logger.h"
#include "src/system/system_eth.h"   // ethConnected
#include "src/web/include/bm_servers.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <Preferences.h>
#include <time.h>

extern String dmrServer;
extern bool dmrServerEspNow;
extern uint32_t userDmrId;
extern uint8_t userDmrSsid;

static const char *BM_API = "https://api.brandmeister.network/v2/device/";
static const char *TGIF_API = "https://api.tgif.network/v1/static-talkgroups/";
static const size_t BM_KEY_MAX = 1000;            // BrandMeister keys are JWTs of a few hundred characters
static const size_t BM_BODY_MAX = 16384;          // a hotspot profile is a few hundred bytes
static const char *const NVS_KEY_NAME[3] = {"", "bm_api_key", "tgif_api_key"};

// Both APIs use Let's Encrypt certificates: api.brandmeister.network (via ISRG Root X2) and
// api.tgif.network (via Root YR) both chain to ISRG Root X1 (valid until 2035); X2 until 2040.
static const char *LE_ROOTS =
"-----BEGIN CERTIFICATE-----\n"
"MIIFazCCA1OgAwIBAgIRAIIQz7DSQONZRGPgu2OCiwAwDQYJKoZIhvcNAQELBQAw\n"
"TzELMAkGA1UEBhMCVVMxKTAnBgNVBAoTIEludGVybmV0IFNlY3VyaXR5IFJlc2Vh\n"
"cmNoIEdyb3VwMRUwEwYDVQQDEwxJU1JHIFJvb3QgWDEwHhcNMTUwNjA0MTEwNDM4\n"
"WhcNMzUwNjA0MTEwNDM4WjBPMQswCQYDVQQGEwJVUzEpMCcGA1UEChMgSW50ZXJu\n"
"ZXQgU2VjdXJpdHkgUmVzZWFyY2ggR3JvdXAxFTATBgNVBAMTDElTUkcgUm9vdCBY\n"
"MTCCAiIwDQYJKoZIhvcNAQEBBQADggIPADCCAgoCggIBAK3oJHP0FDfzm54rVygc\n"
"h77ct984kIxuPOZXoHj3dcKi/vVqbvYATyjb3miGbESTtrFj/RQSa78f0uoxmyF+\n"
"0TM8ukj13Xnfs7j/EvEhmkvBioZxaUpmZmyPfjxwv60pIgbz5MDmgK7iS4+3mX6U\n"
"A5/TR5d8mUgjU+g4rk8Kb4Mu0UlXjIB0ttov0DiNewNwIRt18jA8+o+u3dpjq+sW\n"
"T8KOEUt+zwvo/7V3LvSye0rgTBIlDHCNAymg4VMk7BPZ7hm/ELNKjD+Jo2FR3qyH\n"
"B5T0Y3HsLuJvW5iB4YlcNHlsdu87kGJ55tukmi8mxdAQ4Q7e2RCOFvu396j3x+UC\n"
"B5iPNgiV5+I3lg02dZ77DnKxHZu8A/lJBdiB3QW0KtZB6awBdpUKD9jf1b0SHzUv\n"
"KBds0pjBqAlkd25HN7rOrFleaJ1/ctaJxQZBKT5ZPt0m9STJEadao0xAH0ahmbWn\n"
"OlFuhjuefXKnEgV4We0+UXgVCwOPjdAvBbI+e0ocS3MFEvzG6uBQE3xDk3SzynTn\n"
"jh8BCNAw1FtxNrQHusEwMFxIt4I7mKZ9YIqioymCzLq9gwQbooMDQaHWBfEbwrbw\n"
"qHyGO0aoSCqI3Haadr8faqU9GY/rOPNk3sgrDQoo//fb4hVC1CLQJ13hef4Y53CI\n"
"rU7m2Ys6xt0nUW7/vGT1M0NPAgMBAAGjQjBAMA4GA1UdDwEB/wQEAwIBBjAPBgNV\n"
"HRMBAf8EBTADAQH/MB0GA1UdDgQWBBR5tFnme7bl5AFzgAiIyBpY9umbbjANBgkq\n"
"hkiG9w0BAQsFAAOCAgEAVR9YqbyyqFDQDLHYGmkgJykIrGF1XIpu+ILlaS/V9lZL\n"
"ubhzEFnTIZd+50xx+7LSYK05qAvqFyFWhfFQDlnrzuBZ6brJFe+GnY+EgPbk6ZGQ\n"
"3BebYhtF8GaV0nxvwuo77x/Py9auJ/GpsMiu/X1+mvoiBOv/2X/qkSsisRcOj/KK\n"
"NFtY2PwByVS5uCbMiogziUwthDyC3+6WVwW6LLv3xLfHTjuCvjHIInNzktHCgKQ5\n"
"ORAzI4JMPJ+GslWYHb4phowim57iaztXOoJwTdwJx4nLCgdNbOhdjsnvzqvHu7Ur\n"
"TkXWStAmzOVyyghqpZXjFaH3pO3JLF+l+/+sKAIuvtd7u+Nxe5AW0wdeRlN8NwdC\n"
"jNPElpzVmbUq4JUagEiuTDkHzsxHpFKVK7q4+63SM1N95R1NbdWhscdCb+ZAJzVc\n"
"oyi3B43njTOQ5yOf+1CceWxG1bQVs5ZufpsMljq4Ui0/1lvh+wjChP4kqKOJ2qxq\n"
"4RgqsahDYVvTH9w7jXbyLeiNdd8XM2w9U/t7y0Ff/9yi0GE44Za4rF2LN9d11TPA\n"
"mRGunUHBcnWEvgJBQl9nJEiU0Zsnvgc/ubhPgXRR4Xq37Z0j4r7g1SgEEzwxA57d\n"
"emyPxgcYxn/eR44/KJ4EBs+lVDR3veyJm+kXQ99b21/+jh5Xos1AnX5iItreGCc=\n"
"-----END CERTIFICATE-----\n"
"-----BEGIN CERTIFICATE-----\n"
"MIICGzCCAaGgAwIBAgIQQdKd0XLq7qeAwSxs6S+HUjAKBggqhkjOPQQDAzBPMQsw\n"
"CQYDVQQGEwJVUzEpMCcGA1UEChMgSW50ZXJuZXQgU2VjdXJpdHkgUmVzZWFyY2gg\n"
"R3JvdXAxFTATBgNVBAMTDElTUkcgUm9vdCBYMjAeFw0yMDA5MDQwMDAwMDBaFw00\n"
"MDA5MTcxNjAwMDBaME8xCzAJBgNVBAYTAlVTMSkwJwYDVQQKEyBJbnRlcm5ldCBT\n"
"ZWN1cml0eSBSZXNlYXJjaCBHcm91cDEVMBMGA1UEAxMMSVNSRyBSb290IFgyMHYw\n"
"EAYHKoZIzj0CAQYFK4EEACIDYgAEzZvVn4CDCuwJSvMWSj5cz3es3mcFDR0HttwW\n"
"+1qLFNvicWDEukWVEYmO6gbf9yoWHKS5xcUy4APgHoIYOIvXRdgKam7mAHf7AlF9\n"
"ItgKbppbd9/w+kHsOdx1ymgHDB/qo0IwQDAOBgNVHQ8BAf8EBAMCAQYwDwYDVR0T\n"
"AQH/BAUwAwEB/zAdBgNVHQ4EFgQUfEKWrt5LSDv6kviejM9ti6lyN5UwCgYIKoZI\n"
"zj0EAwMDaAAwZQIwe3lORlCEwkSHRhtFcP9Ymd70/aTSVaYgLXTWNLxBo1BfASdW\n"
"tL4ndQavEi51mI38AjEAi/V3bNTIZargCyzuFJ0nN6T5U6VR5CmD1/iQMVtCnwr1\n"
"/q4AaOeMSQ+2b1tbFfLn\n"
"-----END CERTIFICATE-----\n"
;

// ---- State ---------------------------------------------------------------------------------------
static SemaphoreHandle_t mtx = xSemaphoreCreateMutex();
static BmApiState st;                              // last result (net / deviceId: what it was read for)
static char *keyBuf[3] = {nullptr, nullptr, nullptr};
static bool keysLoaded = false;
static volatile bool running = false;
static volatile BmOp reqOp = BMOP_NONE;
static volatile uint32_t reqTg = 0;
static volatile uint8_t reqSlot = 2;
static unsigned long lastProfileMs = 0;

struct Lock {
  Lock() { if (mtx) xSemaphoreTake(mtx, portMAX_DELAY); }
  ~Lock() { if (mtx) xSemaphoreGive(mtx); }
};

static void *psAlloc(size_t n) {
  void *p = ps_malloc(n);
  return p ? p : malloc(n);
}

uint8_t bmApiNet() {
  if (dmrServerEspNow) return BMNET_OTHER;
  uint8_t n = bmNetOfHost(dmrServer.c_str());
  if (n == BMNET_OTHER) {                          // BrandMeister masters given by IP address
    const BMServer *s = findKnownServer(dmrServer);
    if (s && strcmp(s->network, "BrandMeister") == 0) n = BMNET_BM;
  }
  return n;
}

const char *bmApiNetName(uint8_t net) {
  return net == BMNET_BM ? "BrandMeister" : net == BMNET_TGIF ? "TGIF" : "";
}

uint32_t bmApiDeviceId() { return bmDeviceId(userDmrId, userDmrSsid); }

// ---- Keys (NVS BLOBs, see the header) -------------------------------------------------------------
static void loadKeys() {
  if (keysLoaded) return;
  keysLoaded = true;
  Preferences p;
  if (!p.begin("mmdvm", true)) return;
  for (int net = BMNET_BM; net <= BMNET_TGIF; net++) {
    size_t n = p.isKey(NVS_KEY_NAME[net]) ? p.getBytesLength(NVS_KEY_NAME[net]) : 0;
    if (n == 0 || n > BM_KEY_MAX) continue;
    char *b = (char *)psAlloc(n + 1);
    if (!b) continue;
    p.getBytes(NVS_KEY_NAME[net], b, n);
    b[n] = 0;
    keyBuf[net] = b;
  }
  p.end();
}

bool bmApiKeySet(uint8_t net) {
  if (net != BMNET_BM && net != BMNET_TGIF) return false;
  Lock l;
  loadKeys();
  return keyBuf[net] && keyBuf[net][0];
}

bool bmApiSetKey(uint8_t net, const char *key) {
  if (net != BMNET_BM && net != BMNET_TGIF) return false;
  // keep only the token: no spaces, no "Bearer " a user might paste with it
  String k = key ? key : "";
  k.trim();
  if (k.startsWith("Bearer ") || k.startsWith("bearer ")) { k = k.substring(7); k.trim(); }
  if (k.length() > BM_KEY_MAX) return false;
  Lock l;
  loadKeys();
  Preferences p;
  if (!p.begin("mmdvm", false)) return false;
  bool ok;
  if (k.length()) ok = p.putBytes(NVS_KEY_NAME[net], k.c_str(), k.length()) == k.length();
  else ok = !p.isKey(NVS_KEY_NAME[net]) || p.remove(NVS_KEY_NAME[net]);
  p.end();
  if (!ok) return false;
  if (keyBuf[net]) { memset(keyBuf[net], 0, strlen(keyBuf[net])); free(keyBuf[net]); keyBuf[net] = nullptr; }
  if (k.length()) {
    keyBuf[net] = (char *)psAlloc(k.length() + 1);
    if (keyBuf[net]) memcpy(keyBuf[net], k.c_str(), k.length() + 1);
  }
  st.fetched = false;                              // a new key: read the list again
  addLogMessage(String("[BM API] ") + bmApiNetName(net) + " API key " + (k.length() ? "saved" : "cleared"));
  return true;
}

// ---- HTTPS ------------------------------------------------------------------------------------------
// Collects the answer body (HTTPClient decodes chunked answers) into a capped buffer
class BodySink : public Stream {
 public:
  char *buf = nullptr; size_t cap = 0, len = 0;
  size_t write(uint8_t c) override { return write(&c, 1); }
  size_t write(const uint8_t *b, size_t n) override {
    size_t room = cap > len + 1 ? cap - len - 1 : 0;
    size_t k = n < room ? n : room;
    if (k) { memcpy(buf + len, b, k); len += k; buf[len] = 0; }
    return n;                                      // past the cap: dropped (HTTPClient stops on a short write)
  }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
  void flush() override {}
};

struct BmHttp {
  WiFiClientSecure client;
  HTTPClient http;
  BodySink body;
  BmHttp() {
    client.setCACert(LE_ROOTS);
    http.setReuse(true);                           // several calls to the same host: one TLS handshake
    body.buf = (char *)psAlloc(BM_BODY_MAX);
    body.cap = body.buf ? BM_BODY_MAX : 0;
    if (body.buf) body.buf[0] = 0;
  }
  ~BmHttp() { http.end(); client.stop(); free(body.buf); }

  int call(const char *method, const String &url, const char *json, const char *key) {
    body.len = 0;
    if (body.buf) body.buf[0] = 0;
    if (!http.begin(client, url)) return HTTPC_ERROR_CONNECTION_REFUSED;
    http.setConnectTimeout(8000);
    http.setTimeout(12000);
    http.setUserAgent("esp32-mmdvm-hotspot");
    http.addHeader("Accept", "application/json");
    if (key && *key) {
      String auth = "Bearer ";
      auth += key;
      http.addHeader("Authorization", auth);
    }
    if (json) http.addHeader("Content-Type", "application/json");
    int code = http.sendRequest(method, (uint8_t *)json, json ? strlen(json) : 0);
    if (code > 0 && body.buf) http.writeToStream(&body);
    http.end();
    return code;
  }
};

static bool networkUp() { return WiFi.status() == WL_CONNECTED || ethConnected; }

static BmErr errOfHttp(int code) {
  if (code >= 200 && code < 300) return BME_NONE;
  if (code < 0) return time(nullptr) < 1700000000 ? BME_CLOCK : BME_CONNECT;
  if (code == 401) return BME_AUTH;
  if (code == 403) return BME_FORBIDDEN;
  if (code == 404) return BME_NOT_FOUND;
  if (code == 409) return BME_OFFLINE;
  if (code == 400 || code == 413 || code == 415 || code == 422) return BME_REJECTED;
  if (code == 429) return BME_RATE;
  return BME_SERVER;
}

// What the server said about an error: TGIF {"error":"..."}, BrandMeister {"message":"..."}
static void errDetail(BmHttp &h, char *out, size_t n) {
  out[0] = 0;
  if (!h.body.len) return;
  if (!bmJsonStr(h.body.buf, h.body.len, "error", out, n)) bmJsonStr(h.body.buf, h.body.len, "message", out, n);
  for (char *c = out; *c; c++) if ((uint8_t)*c < 32) *c = ' ';
}

const char *bmApiErrCode(BmErr e) {
  static const char *const C[] = {"", "not_supported", "no_key", "no_network", "connect", "clock", "auth",
                                  "forbidden", "not_found", "offline", "rejected", "rate", "server", "busy"};
  return e < sizeof(C) / sizeof(C[0]) ? C[e] : "server";
}

const char *bmApiErrText(BmErr e) {
  switch (e) {
    case BME_NONE:          return "OK";
    case BME_NOT_SUPPORTED: return "not available for this DMR network";
    case BME_NO_KEY:        return "no API key saved (DMR page: API key)";
    case BME_NO_NETWORK:    return "no internet connection";
    case BME_CONNECT:       return "could not reach the API (internet or DNS)";
    case BME_CLOCK:         return "the clock is not set yet (NTP), try again in a minute";
    case BME_AUTH:          return "API key rejected (401): check or create it again in SelfCare";
    case BME_FORBIDDEN:     return "the key may not change this device (403): wrong ID, ESSID or key";
    case BME_NOT_FOUND:     return "the network does not know this device ID: is the hotspot connected?";
    case BME_OFFLINE:       return "device offline or Static TG disabled (409)";
    case BME_REJECTED:      return "talkgroup or slot not accepted (limit, reserved TG or slot)";
    case BME_RATE:          return "too many requests (429): try again later";
    case BME_SERVER:        return "the API answered with an error";
    case BME_BUSY:          return "busy with another request";
  }
  return "";
}

// ---- The calls --------------------------------------------------------------------------------------
static const char *keyOf(uint8_t net) { return keyBuf[net] && keyBuf[net][0] ? keyBuf[net] : nullptr; }

static void parseStatics(BmApiState *w, BmHttp &h, const char *field) {
  int n = bmParseTgArray(h.body.buf, h.body.len, field, w->statics, BM_MAX_STATIC);
  if (n >= 0) w->staticCount = n;
}

// BrandMeister. w holds the previous result and gets the new one.
static BmErr runBm(BmApiState *w, BmHttp &h, BmOp op, uint32_t tg, uint8_t slot, const char *key) {
  String dev = String(BM_API) + String(w->deviceId);
  int code;
  if (op == BMOP_ADD || op == BMOP_DEL || op == BMOP_DROP) {
    if (!key) return BME_NO_KEY;
    if (op == BMOP_ADD) {
      char json[48];
      snprintf(json, sizeof(json), "{\"slot\":%u,\"group\":%lu}", slot, (unsigned long)tg);
      code = w->http = h.call("POST", dev + "/talkgroup", json, key);
    } else if (op == BMOP_DEL) {
      code = w->http = h.call("DELETE", dev + "/talkgroup/" + String(slot) + "/" + String(tg), nullptr, key);
    } else {
      // A simplex hotspot is a DMO device: BrandMeister has used slot 0 and slot 2 for those over
      // the years, so all three slots are cleared (same connection, a few hundred ms)
      BmErr worst = BME_SERVER;
      for (int s = 0; s <= 2; s++) {
        code = h.call("GET", dev + "/action/dropDynamicGroups/" + String(s), nullptr, key);
        w->http = code;
        BmErr e = errOfHttp(code);
        if (e == BME_NONE) worst = BME_NONE;
        else if (e == BME_AUTH || e == BME_FORBIDDEN || e == BME_CONNECT || e == BME_CLOCK) { errDetail(h, w->detail, sizeof(w->detail)); return e; }
      }
      if (worst != BME_NONE) { errDetail(h, w->detail, sizeof(w->detail)); return worst; }
      w->dynamicCount = 0;
      return BME_NONE;
    }
    BmErr e = errOfHttp(code);
    if (e != BME_NONE) { errDetail(h, w->detail, sizeof(w->detail)); return e; }
    code = h.call("GET", dev + "/talkgroup", nullptr, key);   // the list as it is now
    if (code == 200) { parseStatics(w, h, nullptr); w->fetched = true; }
    return BME_NONE;
  }
  // LIST: the device, its static talkgroups, its dynamic ones (profile: at most once a minute)
  code = w->http = h.call("GET", dev, nullptr, key);
  if (code == 404) { w->devFound = false; errDetail(h, w->detail, sizeof(w->detail)); return BME_NOT_FOUND; }
  BmErr e = errOfHttp(code);
  if (e != BME_NONE) { errDetail(h, w->detail, sizeof(w->detail)); return e; }
  w->devFound = true;
  bmJsonStr(h.body.buf, h.body.len, "callsign", w->devCallsign, sizeof(w->devCallsign));
  if (!bmJsonNum(h.body.buf, h.body.len, "lastKnownMaster", &w->devMaster)) w->devMaster = 0;
  bmJsonStr(h.body.buf, h.body.len, "last_seen", w->devLastSeen, sizeof(w->devLastSeen));
  code = w->http = h.call("GET", dev + "/talkgroup", nullptr, key);
  e = errOfHttp(code);
  if (e != BME_NONE) { errDetail(h, w->detail, sizeof(w->detail)); return e; }
  parseStatics(w, h, nullptr);
  w->fetched = true;
  if (!lastProfileMs || millis() - lastProfileMs > 60000UL || w->dynamicCount < 0) {
    code = h.call("GET", dev + "/profile", nullptr, key);
    if (code == 200) {
      lastProfileMs = millis();
      int n = bmParseTgArray(h.body.buf, h.body.len, "dynamicSubscriptions", w->dynamics, BM_MAX_DYNAMIC);
      w->dynamicCount = n >= 0 ? n : -1;
    }
  }
  return BME_NONE;
}

static void parseTgif(BmApiState *w, BmHttp &h) {
  long v;
  if (bmJsonNum(h.body.buf, h.body.len, "enabled", &v)) w->tgifEnabled = v != 0;
  if (bmJsonNum(h.body.buf, h.body.len, "limit", &v)) w->tgifLimit = (int)v;
  if (bmJsonNum(h.body.buf, h.body.len, "supports_ts1", &v)) w->tgifTs1 = v != 0;
  if (bmJsonNum(h.body.buf, h.body.len, "supports_ts2", &v)) w->tgifTs2 = v != 0;
  int n = bmParseTgArray(h.body.buf, h.body.len, "memberships", w->statics, BM_MAX_STATIC);
  if (n >= 0) { w->staticCount = n; w->fetched = true; }
}

// TGIF: every call needs the token; writes answer with the new list (no extra GET, as TGIF asks)
static BmErr runTgif(BmApiState *w, BmHttp &h, BmOp op, uint32_t tg, uint8_t slot, const char *key) {
  if (op == BMOP_DROP) return BME_NOT_SUPPORTED;
  if (!key) return BME_NO_KEY;
  String url = String(TGIF_API) + String(w->deviceId);
  char json[48];
  snprintf(json, sizeof(json), "{\"slot\":%u,\"talkgroup\":%lu}", slot, (unsigned long)tg);
  int code = w->http = h.call(op == BMOP_ADD ? "POST" : op == BMOP_DEL ? "DELETE" : "GET", url,
                              op == BMOP_LIST ? nullptr : json, key);
  BmErr e = errOfHttp(code);
  if (e != BME_NONE) { errDetail(h, w->detail, sizeof(w->detail)); return e; }
  parseTgif(w, h);
  return BME_NONE;
}

static const char *opName(BmOp op) {
  return op == BMOP_LIST ? "list" : op == BMOP_ADD ? "add" : op == BMOP_DEL ? "remove" : op == BMOP_DROP ? "drop dynamic" : "?";
}

bool bmApiRun(BmOp op, uint32_t tg, uint8_t slot) {
  if (op == BMOP_NONE) return false;
  BmApiState *w = (BmApiState *)psAlloc(sizeof(BmApiState));
  if (!w) return false;
  uint8_t net = bmApiNet();
  uint32_t id = bmApiDeviceId();
  char *key = nullptr;                             // a copy: the console may change the key meanwhile
  {
    Lock l;
    loadKeys();
    *w = st;
    const char *k = keyOf(net);
    if (k && (key = (char *)psAlloc(strlen(k) + 1))) memcpy(key, k, strlen(k) + 1);
  }
  running = true;
  if (w->net != net || w->deviceId != id) {        // another network or ID since the last call: start over
    memset(w, 0, sizeof(*w));
    w->dynamicCount = -1;
    lastProfileMs = 0;
  }
  w->net = net;
  w->deviceId = id;
  w->lastOp = op;
  w->detail[0] = 0;
  w->http = 0;
  BmErr e;
  if (net == BMNET_OTHER) e = BME_NOT_SUPPORTED;
  else if ((op == BMOP_ADD || op == BMOP_DEL) && (tg < 1 || tg > 16777215 || slot > 2)) e = BME_REJECTED;
  else if (!networkUp()) e = BME_NO_NETWORK;
  else {
    BmHttp *h = new BmHttp();
    e = net == BMNET_BM ? runBm(w, *h, op, tg, slot, key) : runTgif(w, *h, op, tg, slot, key);
    delete h;
  }
  if (key) { memset(key, 0, strlen(key)); free(key); }
  w->err = e;
  w->doneMs = millis();
  {
    Lock l;
    st = *w;
  }
  free(w);
  running = false;
  if (op != BMOP_LIST || e != BME_NONE) {
    String what = String("[BM API] ") + bmApiNetName(net) + " " + opName(op);
    if (op == BMOP_ADD || op == BMOP_DEL) what += " TG " + String(tg) + " TS" + String(slot);
    addLogMessage(what + ": " + (e == BME_NONE ? String("OK") : String(bmApiErrText(e)) + " (HTTP " + String(st.http) + ")"));
  }
  return e == BME_NONE;
}

void bmApiRequest(BmOp op, uint32_t tg, uint8_t slot) {
  if (running || reqOp != BMOP_NONE) return;
  reqTg = tg;
  reqSlot = slot;
  reqOp = op;
}

bool bmApiBusy() { return running || reqOp != BMOP_NONE; }

void bmApiSnapshot(BmApiState *out) {
  uint8_t net = bmApiNet();
  uint32_t id = bmApiDeviceId();
  {
    Lock l;
    loadKeys();
    *out = st;
    out->keySet = keyOf(net) != nullptr;
  }
  if (out->net != net || out->deviceId != id) {    // read for another network or ID: nothing yet
    memset(out->statics, 0, sizeof(out->statics));
    out->staticCount = 0;
    out->dynamicCount = -1;
    out->fetched = false;
    out->devFound = false;
    out->err = BME_NONE;
    out->lastOp = BMOP_NONE;
    out->doneMs = 0;
    out->net = net;
    out->deviceId = id;
  }
  out->busy = bmApiBusy();
}

void processBmApi() {
  BmOp op = reqOp;
  if (op == BMOP_NONE) return;
  uint32_t tg = reqTg;
  uint8_t slot = reqSlot;
  running = true;
  reqOp = BMOP_NONE;
  bmApiRun(op, tg, slot);
}
