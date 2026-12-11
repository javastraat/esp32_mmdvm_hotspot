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
 * mmdvm_ysf.cpp - YSF mode: radio <-> YSF reflector (see mmdvm_ysf.h, MODES.md)
 *
 * Everything here runs in the multi-mode core task (ops hooks), except the request functions and the
 * getters, which other tasks call.
 *
 * RF -> network: each frame from the modem gets its FICH decoded (or repaired from the previous one),
 *   a clean sync, and goes to the reflector in a YSFD packet. The source callsign comes from the
 *   header; when the header was missed (late entry) from the V/D data channel, and a header is then
 *   made up so the reflector and the other stations see a proper start.
 * Network -> RF: YSFD frames from the reflector are checked for duplicates, the FICH is marked as
 *   coming over the internet, and the frame is queued for the modem (the core paces it).
 */
#include "src/mmdvm/mmdvm_ysf.h"
#include "src/mmdvm/mmdvm_mode.h"
#include "src/mmdvm/mmdvm_dmr.h"
#include "src/mmdvm/ysf_codec.h"
#include "src/system/system_logger.h"
#include "src/system/system_activity.h"
#include "src/system/system_ysfdir.h"
#include "src/system/system_eth.h"
#include "src/services/service_mqtt.h"
#include <WiFi.h>
#include <WiFiUdp.h>
#include <Preferences.h>
#include <time.h>

extern String userCallsign;
extern String mqttYsfTaskTopic;

static const uint8_t CMD_YSF_DATA = 0x20;
static const uint8_t CMD_YSF_LOST = 0x21;

YsfSettings ysfSettings = {0, "", "", 42000, "", 4, 0, false, true};
uint32_t ysfFavorites[YSF_MAX_FAVORITES];
int ysfFavoriteCount = 0;
YsfStats ysfStats;
TaskHandle_t ysfTaskHandle = NULL;                 // YSF has no task of its own (kept for the modem flasher)

// ---------------------------------------------------------------------------------------------
// Settings
// ---------------------------------------------------------------------------------------------
static void favsFromString(const String &s) {
  ysfFavoriteCount = 0;
  int start = 0;
  while (start < (int)s.length() && ysfFavoriteCount < YSF_MAX_FAVORITES) {
    int comma = s.indexOf(',', start);
    if (comma < 0) comma = s.length();
    long id = s.substring(start, comma).toInt();
    if (id > 0 && id <= 99999 && !ysfIsFavorite(id)) ysfFavorites[ysfFavoriteCount++] = id;
    start = comma + 1;
  }
}

static String favsToString() {
  String s;
  for (int i = 0; i < ysfFavoriteCount; i++) { if (i) s += ','; s += String(ysfFavorites[i]); }
  return s;
}

void ysfLoadSettings() {
  Preferences p;
  if (!p.begin("ysf", true)) return;              // never saved: defaults
  ysfSettings.reflId = p.getULong("refl_id", 0);
  strlcpy(ysfSettings.reflName, p.getString("refl_name", "").c_str(), sizeof(ysfSettings.reflName));
  strlcpy(ysfSettings.reflHost, p.getString("refl_host", "").c_str(), sizeof(ysfSettings.reflHost));
  ysfSettings.reflPort = p.getUShort("refl_port", 42000);
  strlcpy(ysfSettings.suffix, p.getString("suffix", "").c_str(), sizeof(ysfSettings.suffix));
  ysfSettings.hang = p.getUChar("hang", 4);
  ysfSettings.txLevel = p.getUChar("txl", 0);
  ysfSettings.lowDev = p.getBool("lodev", false);
  ysfSettings.autoLink = p.getBool("autolink", true);
  favsFromString(p.getString("favs", ""));
  p.end();
}

void ysfSaveSettings() {
  Preferences p;
  if (!p.begin("ysf", false)) return;
  p.putULong("refl_id", ysfSettings.reflId);
  p.putString("refl_name", ysfSettings.reflName);
  p.putString("refl_host", ysfSettings.reflHost);
  p.putUShort("refl_port", ysfSettings.reflPort);
  p.putString("suffix", ysfSettings.suffix);
  p.putUChar("hang", ysfSettings.hang);
  p.putUChar("txl", ysfSettings.txLevel);
  p.putBool("lodev", ysfSettings.lowDev);
  p.putBool("autolink", ysfSettings.autoLink);
  p.putString("favs", favsToString());
  p.end();
}

bool ysfIsFavorite(uint32_t id) {
  for (int i = 0; i < ysfFavoriteCount; i++) if (ysfFavorites[i] == id) return true;
  return false;
}

bool ysfToggleFavorite(uint32_t id) {
  for (int i = 0; i < ysfFavoriteCount; i++)
    if (ysfFavorites[i] == id) {
      for (int j = i; j < ysfFavoriteCount - 1; j++) ysfFavorites[j] = ysfFavorites[j + 1];
      ysfFavoriteCount--;
      ysfSaveSettings();
      return false;
    }
  if (id == 0 || id > 99999 || ysfFavoriteCount >= YSF_MAX_FAVORITES) return false;
  ysfFavorites[ysfFavoriteCount++] = id;
  ysfSaveSettings();
  return true;
}

// ---------------------------------------------------------------------------------------------
// Requests from other tasks
// ---------------------------------------------------------------------------------------------
static portMUX_TYPE reqMux = portMUX_INITIALIZER_UNLOCKED;
static volatile bool reqLink = false, reqUnlink = false;
static uint32_t reqId = 0;
static char reqName[17], reqHost[48];
static uint16_t reqPort = 0;

void ysfRequestLink(uint32_t id, const char *name, const char *host, uint16_t port) {
  portENTER_CRITICAL(&reqMux);
  reqId = id;
  strlcpy(reqName, name ? name : "", sizeof(reqName));
  strlcpy(reqHost, host ? host : "", sizeof(reqHost));
  reqPort = port ? port : 42000;
  if (!reqName[0]) strlcpy(reqName, reqHost, sizeof(reqName));
  reqUnlink = false;
  reqLink = true;
  portEXIT_CRITICAL(&reqMux);
}

void ysfRequestUnlink() { reqLink = false; reqUnlink = true; }

// ---------------------------------------------------------------------------------------------
// Link state
// ---------------------------------------------------------------------------------------------
static WiFiUDP udp;
static volatile YsfLinkState linkState = YSF_LINK_NONE;
static IPAddress reflIp;
static bool reflResolved = false;
static unsigned long lastPollMs = 0, lastReflRxMs = 0, linkStartMs = 0, lastDnsTryMs = 0;
static int linkPolls = 0;
static char gatewayCall[11];                       // own callsign (+ suffix), the gateway field

YsfLinkState ysfLinkState() { return linkState; }
bool ysfLinked() { return linkState == YSF_LINK_LINKED; }

const char *ysfLinkStateName(YsfLinkState s) {
  switch (s) {
    case YSF_LINK_NONE:     return "no reflector";
    case YSF_LINK_WAIT_NET: return "waiting for network";
    case YSF_LINK_DNS_FAIL: return "host not found";
    case YSF_LINK_LINKING:  return "linking";
    case YSF_LINK_LINKED:   return "linked";
    case YSF_LINK_LOST:     return "reflector lost";
  }
  return "?";
}

static bool netUp() { return WiFi.status() == WL_CONNECTED || ethConnected; }

static void buildGatewayCall() {
  String g = userCallsign;
  g.trim();
  g.toUpperCase();
  if (ysfSettings.suffix[0]) { g += '-'; g += ysfSettings.suffix; }
  if (g.length() > 10) g = g.substring(0, 10);
  memset(gatewayCall, 0, sizeof(gatewayCall));
  strlcpy(gatewayCall, g.c_str(), sizeof(gatewayCall));
}

static void sendPacket(const uint8_t *data, int len) {
  if (!reflResolved) return;
  udp.beginPacket(reflIp, ysfSettings.reflPort);
  udp.write(data, len);
  if (udp.endPacket()) ysfStats.pktOut++;
}

static void sendPoll() {
  uint8_t p[YSF_POLL_LEN];
  ysfBuildPoll(p, gatewayCall);
  sendPacket(p, sizeof(p));
  ysfStats.polls++;
  lastPollMs = millis();
}

static void sendUnlink() {
  uint8_t p[YSF_POLL_LEN];
  ysfBuildUnlink(p, gatewayCall);
  for (int i = 0; i < 3; i++) sendPacket(p, sizeof(p));
}

static void dropLink(bool unlink) {
  if (unlink && (linkState == YSF_LINK_LINKED || linkState == YSF_LINK_LINKING)) {
    sendUnlink();
    addLogMessage(String("[YSF] Unlinked from ") + ysfSettings.reflName);
    publishMqtt(mqttYsfTaskTopic.c_str(), String("{\"event\":\"unlinked\",\"reflector\":\"") + ysfSettings.reflName + "\"}");
  }
  udp.stop();
  reflResolved = false;
  linkState = YSF_LINK_NONE;
}

static void startLink() {
  buildGatewayCall();
  reflResolved = false;
  linkPolls = 0;
  linkState = ysfSettings.reflHost[0] ? YSF_LINK_WAIT_NET : YSF_LINK_NONE;
  lastDnsTryMs = 0;
}

// ---------------------------------------------------------------------------------------------
// Calls
// ---------------------------------------------------------------------------------------------
static const int CALLER_SLOTS = 8;
static YsfCaller callers[CALLER_SLOTS];
static int callerHead = 0, callerCount = 0;
static portMUX_TYPE callerMux = portMUX_INITIALIZER_UNLOCKED;

static void callerAdd(const char *call, bool rf) {
  portENTER_CRITICAL(&callerMux);
  YsfCaller &c = callers[callerHead];
  strlcpy(c.call, call, sizeof(c.call));
  c.rf = rf;
  c.epoch = (uint32_t)time(nullptr);
  c.secs = 0;
  callerHead = (callerHead + 1) % CALLER_SLOTS;
  if (callerCount < CALLER_SLOTS) callerCount++;
  portEXIT_CRITICAL(&callerMux);
}

static void callerEnd(unsigned long ms) {
  portENTER_CRITICAL(&callerMux);
  if (callerCount) callers[(callerHead - 1 + CALLER_SLOTS) % CALLER_SLOTS].secs = (uint16_t)min<unsigned long>(ms / 1000, 65535);
  portEXIT_CRITICAL(&callerMux);
}

int ysfLastCallers(YsfCaller *out, int max) {
  portENTER_CRITICAL(&callerMux);
  int n = min(max, callerCount);
  for (int i = 0; i < n; i++) out[i] = callers[(callerHead - 1 - i + 2 * CALLER_SLOTS) % CALLER_SLOTS];
  portEXIT_CRITICAL(&callerMux);
  return n;
}

// Show the call on the TFT / web / OLED (refreshes the display timeout; the name comes when known)
static void showCall(const char *src, bool fromNet, bool fresh) {
  String dest = ysfSettings.reflName[0] ? String(ysfSettings.reflName) : String("YSF");
  if (fresh) setModeCallRoute(MMDVM_MODE_YSF, dest, fromNet);
  String name, city, country;
  ysfNameLookup(src, name, city, country);
  setDmrTxUserInfo(src, src, name, city, "", country);
}

// RF side
static bool rfActive = false;
static char rfSrc[11], rfDst[11];
static uint32_t rfFrames = 0;
static RfTot rfTot;                                // TX time limit (rf_tot.h)
static unsigned long rfLastMs = 0, rfStartMs = 0;
static YsfFich rfLastFich;
static bool rfHaveFich = false;
static int rfWaitFrames = 0;                       // late entry: frames seen without a source yet

// Network side
static bool netActive = false;
static char netSrc[11];
static unsigned long netLastMs = 0, netStartMs = 0;
static uint32_t netFrames = 0;
static int netLastCounter = -1;

bool ysfRfActive() { return rfActive; }
bool ysfNetActive() { return netActive; }

static void sendFrameToNet(const uint8_t *frame, bool end) {
  if (linkState != YSF_LINK_LINKED || !rfTotPass(rfTot, "YSF")) return;
  uint8_t pkt[YSF_DATA_PACKET_LEN];
  ysfBuildData(pkt, gatewayCall, rfSrc, rfDst, frame, (uint8_t)(rfFrames & 0x7F), end);
  sendPacket(pkt, sizeof(pkt));
  ysfStats.dataOut++;
  rfFrames++;
  dmrLastNetTxMs = millis();
}

static void rfStart(const char *src, const char *dst) {
  strlcpy(rfSrc, src, sizeof(rfSrc));
  strlcpy(rfDst, dst && dst[0] ? dst : "ALL", sizeof(rfDst));
  rfActive = true;
  rfFrames = 0;
  rfStartMs = millis();
  rfTotStart(rfTot, rfStartMs);
  rfWaitFrames = 0;
  ysfStats.rfCalls++;
  dmrRfRxActive = true;
  ysfNameRequest(rfSrc);
  callerAdd(rfSrc, true);
  showCall(rfSrc, false, true);
  addLogMessage(String("[YSF] RF→Net: ") + rfSrc + " → " + (ysfSettings.reflName[0] ? ysfSettings.reflName : "(not linked)") +
                (linkState == YSF_LINK_LINKED ? "" : " - not sent, no reflector linked"));
  publishMqtt(mqttYsfTaskTopic.c_str(), String("{\"event\":\"rf2net\",\"src\":\"") + rfSrc + "\",\"reflector\":\"" +
                                          ysfSettings.reflName + "\"}");
}

static void rfEnd(const char *why) {
  if (!rfActive) return;
  rfActive = false;
  rfHaveFich = false;
  dmrRfRxActive = false;
  unsigned long dur = millis() - rfStartMs;
  callerEnd(dur);
  addLogMessage(String("[YSF] RF→Net ended: ") + rfSrc + " (" + String(rfFrames) + " frames, " +
                String(dur / 100 / 10.0f, 1) + " s, " + why + ")");
}

static void netEnd(const char *why) {
  if (!netActive) return;
  netActive = false;
  unsigned long dur = millis() - netStartMs;
  callerEnd(dur);
  addLogMessage(String("[YSF] Net→RF ended: ") + netSrc + " (" + String(netFrames) + " frames, " + why + ")");
  publishMqtt(mqttYsfTaskTopic.c_str(), String("{\"event\":\"ended\",\"src\":\"") + netSrc + "\"}");
}

// Late entry: make up a header from the current frame so the reflector sees a proper start
static void sendMadeUpHeader(const uint8_t *frame, const YsfFich &fich) {
  uint8_t hdr[YSF_FRAME_BYTES];
  memcpy(hdr, frame, YSF_FRAME_BYTES);
  YsfFich f = fich;
  f.setFi(YSF_FI_HEADER);
  f.setFn(0);
  f.setBn(0);
  ysfFichEncode(f, hdr);
  uint8_t csd1[20], csd2[20];
  memset(csd1, '*', 10);
  memset(csd1 + 10, ' ', 10);
  memcpy(csd1 + 10, rfSrc, strlen(rfSrc));
  memset(csd2, ' ', 20);
  ysfCsdEncode(hdr, 0, csd1);
  ysfCsdEncode(hdr, 1, csd2);
  sendFrameToNet(hdr, false);
}

static void onRfFrame(const uint8_t *data, uint8_t len) {
  if (len < 1 + YSF_FRAME_BYTES) return;
  uint8_t frame[YSF_FRAME_BYTES];
  memcpy(frame, data + 1, YSF_FRAME_BYTES);         // data[0] = control byte from the modem
  ysfAddSync(frame);
  YsfFich fich;
  if (ysfFichDecode(frame, fich)) {
    rfLastFich = fich;
    rfHaveFich = true;
  } else {
    if (!rfActive || !rfHaveFich) return;           // nothing to repair from
    fich = rfLastFich;                              // next frame number of the same superframe
    uint8_t fn = fich.fn() + 1;
    fich.setFn(fn > fich.ft() ? 0 : fn);
    if (fich.fi() == YSF_FI_HEADER) fich.setFi(YSF_FI_COMMS);
    ysfFichEncode(fich, frame);
    rfLastFich = fich;
    ysfStats.fichRepairs++;
  }
  rfLastMs = millis();
  dmrRfRxActive = true;
  uint8_t fi = fich.fi();
  if (fi == YSF_FI_TEST) return;

  if (fi == YSF_FI_HEADER) {
    if (rfActive) rfEnd("new header");
    char src[11] = "", dst[11] = "";
    if (!ysfHeaderCallsigns(frame, src, dst) || !src[0]) strlcpy(src, userCallsign.c_str(), sizeof(src));
    if (fich.cm() != YSF_CM_INDIVIDUAL || !dst[0] || dst[0] == '*') strlcpy(dst, "ALL", sizeof(dst));
    rfStart(src, dst);
    sendFrameToNet(frame, false);
    return;
  }

  if (!rfActive) {
    // Late entry: the header was missed. Take the source from the data channel when it carries it.
    char src[11] = "";
    if (fich.dt() == YSF_DT_VD2 && fich.fn() == 1) {
      uint8_t cs[10];
      if (ysfVd2Decode(frame, cs)) ysfFieldToString(cs, src);
    } else if ((fich.dt() == YSF_DT_VD1 || fich.dt() == YSF_DT_DATA_FR) && fich.fn() == 0) {
      uint8_t csd[20];
      if (ysfCsdDecode(frame, 0, csd)) ysfFieldToString(csd + 10, src);
    }
    if (!src[0] && ++rfWaitFrames < 8) return;      // wait up to one superframe for the callsign
    if (!src[0]) strlcpy(src, userCallsign.c_str(), sizeof(src));   // voice FR: it is our own radio
    if (fi == YSF_FI_TERMINATOR) { rfWaitFrames = 0; return; }
    rfStart(src, "ALL");
    addLogMessage("[YSF] Late entry: header made up from the data channel");
    sendMadeUpHeader(frame, fich);
  }

  sendFrameToNet(frame, fi == YSF_FI_TERMINATOR);
  if (rfFrames % 5 == 0) showCall(rfSrc, false, false);
  if (fi == YSF_FI_TERMINATOR) rfEnd("terminator");
}

static void onNetData(const uint8_t *pkt, int len) {
  YsfDataPacket p;
  if (!ysfParseData(pkt, len, p)) return;
  ysfStats.dataIn++;
  unsigned long now = millis();
  dmrLastNetRxMs = now;
  if (rfActive) { ysfStats.rfDropsNet++; return; }  // the radio talks: the modem cannot send anyway
  bool newCall = !netActive || strcmp(p.source, netSrc) != 0;
  if (!newCall && p.counter == netLastCounter) { ysfStats.duplicates++; return; }
  if (newCall) {
    if (netActive) netEnd("new caller");
    if (p.end) return;                                // tail of a call we did not hear
    netActive = true;
    strlcpy(netSrc, p.source[0] ? p.source : "?", sizeof(netSrc));
    netStartMs = now;
    netFrames = 0;
    ysfStats.netCalls++;
    ysfNameRequest(netSrc);
    callerAdd(netSrc, false);
    showCall(netSrc, true, true);
    addLogMessage(String("[YSF] Net→RF: ") + netSrc + " via " + ysfSettings.reflName +
                  (p.gateway[0] ? String(" (gateway ") + p.gateway + ")" : String("")));
    publishMqtt(mqttYsfTaskTopic.c_str(), String("{\"event\":\"net2rf\",\"src\":\"") + netSrc + "\",\"reflector\":\"" +
                                            ysfSettings.reflName + "\"}");
  }
  netLastCounter = p.counter;
  netLastMs = now;
  netFrames++;
  uint8_t out[1 + YSF_FRAME_BYTES];
  out[0] = 0x00;
  memcpy(out + 1, p.frame, YSF_FRAME_BYTES);
  ysfPrepareNetFrame(out + 1, ysfSettings.lowDev);
  mmdvmTxEnqueue(out, sizeof(out));
  if (netFrames % 5 == 0) showCall(netSrc, true, false);
  if (p.end) netEnd("end of transmission");
}

// ---------------------------------------------------------------------------------------------
// Core hooks
// ---------------------------------------------------------------------------------------------
static bool ysfImplemented() { return true; }

static void ysfConfigure(MmdvmConfigInput &in) {
  in.ysfLevel = ysfSettings.txLevel;
  in.ysfHang = ysfSettings.hang;
  in.ysfLowDev = ysfSettings.lowDev;
}

static void ysfStart() {
  rfActive = netActive = false;
  netLastCounter = -1;
  ysfDirRequest();                                  // the reflector list for the knob and the web page
  if (ysfSettings.autoLink) startLink();
  else linkState = YSF_LINK_NONE;
  addLogMessage(String("[YSF] Active. Reflector: ") + (ysfSettings.reflName[0] ? ysfSettings.reflName : "none"));
}

static void ysfStop() {
  rfEnd("mode change");
  netEnd("mode change");
  dropLink(true);
}

static void handleRequests() {
  if (reqUnlink) {
    reqUnlink = false;
    dropLink(true);
    ysfSettings.reflId = 0;
    ysfSettings.reflName[0] = 0;
    ysfSettings.reflHost[0] = 0;
    ysfSaveSettings();
  }
  if (reqLink) {
    portENTER_CRITICAL(&reqMux);
    reqLink = false;
    uint32_t id = reqId;
    char name[17], host[48];
    strlcpy(name, reqName, sizeof(name));
    strlcpy(host, reqHost, sizeof(host));
    uint16_t port = reqPort;
    portEXIT_CRITICAL(&reqMux);
    dropLink(true);
    ysfSettings.reflId = id;
    strlcpy(ysfSettings.reflName, name, sizeof(ysfSettings.reflName));
    strlcpy(ysfSettings.reflHost, host, sizeof(ysfSettings.reflHost));
    ysfSettings.reflPort = port;
    ysfSaveSettings();
    addLogMessage(String("[YSF] Linking to ") + name + " (" + host + ":" + String(port) + ")");
    startLink();
  }
}

static void ysfLoop(unsigned long now) {
  handleRequests();

  // RF timeouts: no frame for 500 ms = the radio stopped without a terminator
  if (rfActive && now - rfLastMs > 500) rfEnd("no terminator");
  if (!rfActive && dmrRfRxActive && now - rfLastMs > 500) dmrRfRxActive = false;
  // Network watchdog: 1.5 s without a frame ends the call
  if (netActive && now - netLastMs > 1500) netEnd("timeout");

  // Link state machine
  switch (linkState) {
    case YSF_LINK_NONE:
      break;
    case YSF_LINK_WAIT_NET:
    case YSF_LINK_DNS_FAIL:
      if (!netUp()) { linkState = YSF_LINK_WAIT_NET; break; }
      if (lastDnsTryMs && now - lastDnsTryMs < 30000) break;
      lastDnsTryMs = now;
      if (!reflIp.fromString(ysfSettings.reflHost) && !WiFi.hostByName(ysfSettings.reflHost, reflIp)) {
        if (linkState != YSF_LINK_DNS_FAIL) addLogMessage(String("[YSF] Cannot resolve ") + ysfSettings.reflHost);
        linkState = YSF_LINK_DNS_FAIL;
        break;
      }
      reflResolved = true;
      linkState = YSF_LINK_LINKING;
      linkStartMs = now;
      linkPolls = 0;
      lastReflRxMs = now;
      sendPoll();
      break;
    case YSF_LINK_LINKING:
      if (now - lastPollMs >= (linkPolls < 3 ? 1000UL : 5000UL)) { linkPolls++; sendPoll(); }
      if (now - linkStartMs > 30000) {             // no answer: look the host up again and retry
        addLogMessage(String("[YSF] No answer from ") + ysfSettings.reflName + ", retrying");
        linkState = YSF_LINK_DNS_FAIL;
        lastDnsTryMs = now;
        udp.stop();
        reflResolved = false;
      }
      break;
    case YSF_LINK_LINKED:
      if (now - lastPollMs >= 5000) sendPoll();
      if (now - lastReflRxMs > 60000) {
        addLogMessage(String("[YSF] Reflector ") + ysfSettings.reflName + " silent for 60 s - reconnecting");
        publishMqtt(mqttYsfTaskTopic.c_str(), "{\"event\":\"connection_lost\"}");
        ysfStats.reconnects++;
        netEnd("reflector lost");
        udp.stop();
        reflResolved = false;
        linkState = YSF_LINK_LOST;
        lastDnsTryMs = 0;
      }
      break;
    case YSF_LINK_LOST:
      linkState = YSF_LINK_WAIT_NET;
      break;
  }

  // Packets from the reflector
  if (!reflResolved) return;
  for (int guard = 0; guard < 8; guard++) {
    int size = udp.parsePacket();
    if (size <= 0) break;
    uint8_t buf[200];
    int len = udp.read(buf, sizeof(buf));
    if (udp.remoteIP() != reflIp) continue;         // only the reflector we linked
    ysfStats.pktIn++;
    lastReflRxMs = now;
    switch (ysfPacketType(buf, len)) {
      case YSF_PKT_POLL:
        ysfStats.pollReplies++;
        if (linkState == YSF_LINK_LINKING) {
          linkState = YSF_LINK_LINKED;
          addLogMessage(String("[YSF] Linked to ") + ysfSettings.reflName + " as " + gatewayCall);
          publishMqtt(mqttYsfTaskTopic.c_str(), String("{\"event\":\"linked\",\"reflector\":\"") + ysfSettings.reflName + "\"}");
        }
        break;
      case YSF_PKT_DATA:
        if (linkState == YSF_LINK_LINKING) linkState = YSF_LINK_LINKED;
        onNetData(buf, len);
        break;
      default:
        break;                                     // YSFS / YSFO / YSFI: not used
    }
  }
}

static void ysfOnModemFrame(uint8_t cmd, const uint8_t *data, uint8_t len) {
  if (cmd == CMD_YSF_DATA) onRfFrame(data, len);
  else if (cmd == CMD_YSF_LOST) rfEnd("signal lost");
}

static void ysfStatusHook(String &out) { out += ",\"ysf\":" + ysfStatusJson(); }

static const MmdvmModeOps YSF_OPS = {
  MMDVM_MODE_YSF,
  CMD_YSF_DATA,   // txCmd
  9,              // status byte with the YSF space (frames)
  2,              // minSpace
  3,              // prebuffer
  YSF_FRAME_MS,
  ysfImplemented,
  ysfConfigure,
  ysfStart,
  ysfStop,
  ysfLoop,
  ysfOnModemFrame,
  ysfStatusHook,
};

void ysfRegisterMode() {
  ysfLoadSettings();
  mmdvmRegisterMode(&YSF_OPS);
}

static String jsonEsc(const char *s) {
  String o;
  for (; *s; s++) {
    if (*s == '"' || *s == '\\') { o += '\\'; o += *s; }
    else if ((uint8_t)*s >= 0x20) o += *s;
  }
  return o;
}

String ysfStatusJson() {
  String j = "{\"reflector\":\"" + jsonEsc(ysfSettings.reflName) + "\",\"id\":" + String(ysfSettings.reflId) +
             ",\"host\":\"" + jsonEsc(ysfSettings.reflHost) + "\",\"port\":" + String(ysfSettings.reflPort) +
             ",\"state\":\"" + ysfLinkStateName(linkState) + "\",\"linked\":" + (ysfLinked() ? "true" : "false") +
             ",\"gateway\":\"" + jsonEsc(gatewayCall) + "\",\"rf\":" + (rfActive ? "true" : "false") +
             ",\"net\":" + (netActive ? "true" : "false") +
             ",\"pkt_in\":" + String(ysfStats.pktIn) + ",\"pkt_out\":" + String(ysfStats.pktOut) +
             ",\"data_in\":" + String(ysfStats.dataIn) + ",\"data_out\":" + String(ysfStats.dataOut) +
             ",\"polls\":" + String(ysfStats.polls) + ",\"poll_replies\":" + String(ysfStats.pollReplies) +
             ",\"duplicates\":" + String(ysfStats.duplicates) + ",\"reconnects\":" + String(ysfStats.reconnects) +
             ",\"fich_repairs\":" + String(ysfStats.fichRepairs) + ",\"rf_calls\":" + String(ysfStats.rfCalls) +
             ",\"net_calls\":" + String(ysfStats.netCalls) + ",\"callers\":[";
  YsfCaller c[CALLER_SLOTS];
  int n = ysfLastCallers(c, CALLER_SLOTS);
  for (int i = 0; i < n; i++) {
    if (i) j += ',';
    j += "{\"call\":\"" + jsonEsc(c[i].call) + "\",\"rf\":" + (c[i].rf ? "true" : "false") +
         ",\"epoch\":" + String(c[i].epoch) + ",\"secs\":" + String(c[i].secs) + "}";
  }
  j += "]}";
  return j;
}
