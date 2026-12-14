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
 * tgrefl_link.cpp - reflector link shared by P25 and NXDN (see tgrefl_link.h). Same link logic as
 * YSF (mmdvm_ysf.cpp): resolve the host, poll every 5 s, 60 s of silence = reconnect.
 * Ported from fernandofatech's Community Edition fork (9a98529), all credit to him.
 */
#include "src/mmdvm/tgrefl_link.h"
#include "src/system/net_resolve.h"   // netHostByName(): WiFi.hostByName is not task-safe (CE f78a48a)
#include "src/mmdvm/tgrefl_logic.h"
#include "src/system/system_logger.h"
#include "src/system/system_eth.h"
#include "src/services/service_mqtt.h"
#include <WiFi.h>
#include <Preferences.h>
#include <time.h>

extern String userCallsign;

const char *tgLinkStateName(TgLinkState s) {
  switch (s) {
    case TG_LINK_NONE:     return "no reflector";
    case TG_LINK_WAIT_NET: return "waiting for network";
    case TG_LINK_DNS_FAIL: return "host not found";
    case TG_LINK_LINKING:  return "linking";
    case TG_LINK_LINKED:   return "linked";
    case TG_LINK_LOST:     return "reflector lost";
  }
  return "?";
}

TgReflLink::TgReflLink(const TgLinkConfig &cfg) : m_cfg(cfg) {
  memset(&s, 0, sizeof(s));
  memset(&stats, 0, sizeof(stats));
  s.reflPort = cfg.defaultPort;
  s.code = cfg.defaultCode;
  s.hang = 5;
  s.autoLink = true;
  s.followRf = true;
  m_call[0] = 0;
  m_reqHost[0] = 0;
  m_mux = portMUX_INITIALIZER_UNLOCKED;
  m_callerMux = portMUX_INITIALIZER_UNLOCKED;
}

// ---------------------------------------------------------------------------------------------
// Settings
// ---------------------------------------------------------------------------------------------
void TgReflLink::load() {
  Preferences p;
  if (!p.begin(m_cfg.nvs, true)) return;          // never saved: defaults
  s.reflId = p.getULong("refl_id", 0);
  strlcpy(s.reflHost, p.getString("refl_host", "").c_str(), sizeof(s.reflHost));
  s.reflPort = p.getUShort("refl_port", m_cfg.defaultPort);
  s.code = p.getUShort("code", m_cfg.defaultCode);
  s.hang = p.getUChar("hang", 5);
  s.txLevel = p.getUChar("txl", 0);
  s.autoLink = p.getBool("autolink", true);
  s.followRf = p.getBool("follow", true);
  favCount = tgFavoritesParse(p.getString("favs", "").c_str(), favs, TG_MAX_FAVORITES);
  p.end();
}

void TgReflLink::save() {
  Preferences p;
  if (!p.begin(m_cfg.nvs, false)) return;
  p.putULong("refl_id", s.reflId);
  p.putString("refl_host", s.reflHost);
  p.putUShort("refl_port", s.reflPort);
  p.putUShort("code", s.code);
  p.putUChar("hang", s.hang);
  p.putUChar("txl", s.txLevel);
  p.putBool("autolink", s.autoLink);
  p.putBool("follow", s.followRf);
  String f;
  for (int i = 0; i < favCount; i++) { if (i) f += ','; f += String(favs[i]); }
  p.putString("favs", f);
  p.end();
}

bool TgReflLink::isFavorite(uint32_t id) const {
  for (int i = 0; i < favCount; i++) if (favs[i] == id) return true;
  return false;
}

bool TgReflLink::toggleFavorite(uint32_t id) {
  for (int i = 0; i < favCount; i++)
    if (favs[i] == id) {
      for (int j = i; j < favCount - 1; j++) favs[j] = favs[j + 1];
      favCount--;
      save();
      return false;
    }
  if (id == 0 || id > 65535 || favCount >= TG_MAX_FAVORITES) return false;
  favs[favCount++] = id;
  save();
  return true;
}

// ---------------------------------------------------------------------------------------------
// Requests (any task)
// ---------------------------------------------------------------------------------------------
void TgReflLink::requestLink(uint32_t tg, const char *host, uint16_t port) {
  portENTER_CRITICAL(&m_mux);
  m_reqTg = tg;
  strlcpy(m_reqHost, host ? host : "", sizeof(m_reqHost));
  m_reqPort = port ? port : m_cfg.defaultPort;
  m_reqUnlink = false;
  m_reqLink = true;
  portEXIT_CRITICAL(&m_mux);
}

void TgReflLink::requestUnlink() { m_reqLink = false; m_reqUnlink = true; }

void TgReflLink::publish(const String &json) {
  if (mqttTopic) publishMqtt(mqttTopic->c_str(), json);
}

// ---------------------------------------------------------------------------------------------
// Link
// ---------------------------------------------------------------------------------------------
static bool netUp() { return WiFi.status() == WL_CONNECTED || ethConnected; }

void TgReflLink::send(const uint8_t *data, int len) {
  if (!m_resolved) return;
  m_udp.beginPacket(m_ip, s.reflPort);
  m_udp.write(data, len);
  if (m_udp.endPacket()) stats.pktOut++;
}

void TgReflLink::sendPoll() {
  uint8_t p[32];
  int n = m_cfg.buildPoll(p, m_call, (uint16_t)s.reflId);
  send(p, n);
  stats.polls++;
  m_lastPollMs = millis();
}

void TgReflLink::dropLink(bool unlink) {
  if (unlink && (m_state == TG_LINK_LINKED || m_state == TG_LINK_LINKING) && m_resolved) {
    uint8_t p[32];
    int n = m_cfg.buildUnlink(p, m_call, (uint16_t)s.reflId);
    for (int i = 0; i < 3; i++) send(p, n);
    addLogMessage(String("[") + m_cfg.tag + "] Unlinked from TG " + String(s.reflId));
    publish(String("{\"event\":\"unlinked\",\"tg\":") + String(s.reflId) + "}");
  }
  if (m_cfg.onLost) m_cfg.onLost();
  m_udp.stop();
  m_resolved = false;
  m_state = TG_LINK_NONE;
}

void TgReflLink::startLink() {
  String c = userCallsign;
  c.trim();
  c.toUpperCase();
  strlcpy(m_call, c.c_str(), sizeof(m_call));
  m_resolved = false;
  m_polls = 0;
  m_state = (s.reflId && s.reflHost[0]) ? TG_LINK_WAIT_NET : TG_LINK_NONE;
  m_lastDnsMs = 0;
}

void TgReflLink::start() {
  if (s.autoLink) startLink();
  else m_state = TG_LINK_NONE;
}

void TgReflLink::stop() { dropLink(true); }

void TgReflLink::handleRequests() {
  if (m_reqUnlink) {
    m_reqUnlink = false;
    dropLink(true);
    s.reflId = 0;
    s.reflHost[0] = 0;
    save();
  }
  if (m_reqLink) {
    portENTER_CRITICAL(&m_mux);
    m_reqLink = false;
    uint32_t tg = m_reqTg;
    char host[48];
    strlcpy(host, m_reqHost, sizeof(host));
    uint16_t port = m_reqPort;
    portEXIT_CRITICAL(&m_mux);
    dropLink(true);
    s.reflId = tg;
    strlcpy(s.reflHost, host, sizeof(s.reflHost));
    s.reflPort = port;
    save();
    addLogMessage(String("[") + m_cfg.tag + "] Linking to TG " + String(tg) + " (" + host + ":" + String(port) + ")");
    startLink();
  }
}

void TgReflLink::loop(unsigned long now) {
  static unsigned long lastLoop = 0;
  if (lastLoop && now - lastLoop > stats.loopGapMax && now - lastLoop < 600000UL) stats.loopGapMax = now - lastLoop;
  lastLoop = now;
  handleRequests();
  switch (m_state) {
    case TG_LINK_NONE:
      break;
    case TG_LINK_WAIT_NET:
    case TG_LINK_DNS_FAIL:
      if (!netUp()) { m_state = TG_LINK_WAIT_NET; break; }
      if (m_lastDnsMs && now - m_lastDnsMs < 30000) break;
      m_lastDnsMs = now;
      if (!m_ip.fromString(s.reflHost) && !netHostByName(s.reflHost, m_ip)) {
        if (m_state != TG_LINK_DNS_FAIL) addLogMessage(String("[") + m_cfg.tag + "] Cannot resolve " + s.reflHost);
        m_state = TG_LINK_DNS_FAIL;
        break;
      }
      m_resolved = true;
      m_state = TG_LINK_LINKING;
      m_linkStartMs = now;
      m_polls = 0;
      m_lastRxMs = now;
      sendPoll();
      break;
    case TG_LINK_LINKING:
      if (now - m_lastPollMs >= (m_polls < 3 ? 1000UL : 5000UL)) { m_polls++; sendPoll(); }
      if (now - m_linkStartMs > 30000) {            // no answer: look the host up again and retry
        addLogMessage(String("[") + m_cfg.tag + "] No answer from TG " + String(s.reflId) + ", retrying");
        m_state = TG_LINK_DNS_FAIL;
        m_lastDnsMs = now;
        m_udp.stop();
        m_resolved = false;
      }
      break;
    case TG_LINK_LINKED:
      if (now - m_lastPollMs >= 5000) sendPoll();
      if (now - m_lastRxMs > 60000) {
        addLogMessage(String("[") + m_cfg.tag + "] Reflector TG " + String(s.reflId) + " silent for 60 s - reconnecting");
        publish("{\"event\":\"connection_lost\"}");
        stats.reconnects++;
        if (m_cfg.onLost) m_cfg.onLost();
        m_udp.stop();
        m_resolved = false;
        m_state = TG_LINK_LOST;
        m_lastDnsMs = 0;
      }
      break;
    case TG_LINK_LOST:
      m_state = TG_LINK_WAIT_NET;
      break;
  }

  if (!m_resolved) return;
  for (int guard = 0; guard < 16; guard++) {
    int size = m_udp.parsePacket();
    if (size <= 0) break;
    uint8_t buf[100];
    int len = m_udp.read(buf, sizeof(buf));
    if (m_udp.remoteIP() != m_ip || len <= 0) continue;   // only the reflector we linked
    stats.pktIn++;
    m_lastRxMs = now;
    if (m_cfg.isPollReply(buf, len)) {
      stats.pollReplies++;
      if (m_state == TG_LINK_LINKING) {
        m_state = TG_LINK_LINKED;
        addLogMessage(String("[") + m_cfg.tag + "] Linked to TG " + String(s.reflId) + " as " + m_call);
        publish(String("{\"event\":\"linked\",\"tg\":") + String(s.reflId) + "}");
      }
      continue;
    }
    if (m_state == TG_LINK_LINKING) m_state = TG_LINK_LINKED;
    { static unsigned long lastData = 0; unsigned long t = millis();
      if (lastData && t - lastData < 1400UL * 10 && t - lastData > stats.pktGapMax && t - lastData < 10000UL) stats.pktGapMax = t - lastData;
      lastData = t; }
    m_cfg.onData(buf, len);
  }
}

// ---------------------------------------------------------------------------------------------
// Callers
// ---------------------------------------------------------------------------------------------
void TgReflLink::callerAdd(uint32_t id, uint32_t dst, bool rf) {
  portENTER_CRITICAL(&m_callerMux);
  TgCaller &c = m_callers[m_callerHead];
  c.id = id;
  c.dst = dst;
  c.rf = rf;
  c.epoch = (uint32_t)time(nullptr);
  c.secs = 0;
  m_callerHead = (m_callerHead + 1) % TG_CALLER_SLOTS;
  if (m_callerCount < TG_CALLER_SLOTS) m_callerCount++;
  portEXIT_CRITICAL(&m_callerMux);
}

void TgReflLink::callerEnd(unsigned long ms) {
  portENTER_CRITICAL(&m_callerMux);
  if (m_callerCount)
    m_callers[(m_callerHead - 1 + TG_CALLER_SLOTS) % TG_CALLER_SLOTS].secs = (uint16_t)min<unsigned long>(ms / 1000, 65535);
  portEXIT_CRITICAL(&m_callerMux);
}

int TgReflLink::lastCallers(TgCaller *out, int max) {
  portENTER_CRITICAL(&m_callerMux);
  int n = min(max, m_callerCount);
  for (int i = 0; i < n; i++) out[i] = m_callers[(m_callerHead - 1 - i + 2 * TG_CALLER_SLOTS) % TG_CALLER_SLOTS];
  portEXIT_CRITICAL(&m_callerMux);
  return n;
}

static String jsonEsc(const String &in) {
  String o;
  for (unsigned i = 0; i < in.length(); i++) {
    char c = in[i];
    if (c == '"' || c == '\\') { o += '\\'; o += c; }
    else if ((uint8_t)c >= 0x20) o += c;
  }
  return o;
}

void TgReflLink::statusFields(String &j, String (*callName)(uint32_t id)) {
  j += "\"tg\":" + String(s.reflId) + ",\"host\":\"" + jsonEsc(s.reflHost) + "\",\"port\":" + String(s.reflPort) +
       ",\"state\":\"" + tgLinkStateName(m_state) + "\",\"linked\":" + (linked() ? "true" : "false") +
       ",\"gateway\":\"" + jsonEsc(m_call) + "\",\"auto_link\":" + (s.autoLink ? "true" : "false") +
       ",\"follow_rf\":" + (s.followRf ? "true" : "false") + ",\"hang\":" + String(s.hang) +
       ",\"tx_level\":" + String(s.txLevel) +
       ",\"pkt_in\":" + String(stats.pktIn) + ",\"pkt_out\":" + String(stats.pktOut) +
       ",\"data_in\":" + String(stats.dataIn) + ",\"data_out\":" + String(stats.dataOut) +
       ",\"polls\":" + String(stats.polls) + ",\"poll_replies\":" + String(stats.pollReplies) +
       ",\"reconnects\":" + String(stats.reconnects) + ",\"rf_calls\":" + String(stats.rfCalls) +
       ",\"net_calls\":" + String(stats.netCalls) + ",\"rf_drops_net\":" + String(stats.rfDropsNet) +
       ",\"bad_code\":" + String(stats.badCode) + ",\"fec_errors\":" + String(stats.fecErrors) +
       ",\"lost\":" + String(stats.lost) + ",\"favorites\":[";
  for (int i = 0; i < favCount; i++) { if (i) j += ','; j += String(favs[i]); }
  j += "],\"callers\":[";
  TgCaller c[TG_CALLER_SLOTS];
  int n = lastCallers(c, TG_CALLER_SLOTS);
  for (int i = 0; i < n; i++) {
    if (i) j += ',';
    j += "{\"id\":" + String(c[i].id) + ",\"call\":\"" + jsonEsc(callName ? callName(c[i].id) : String("")) +
         "\",\"dst\":" + String(c[i].dst) + ",\"rf\":" + (c[i].rf ? "true" : "false") +
         ",\"epoch\":" + String(c[i].epoch) + ",\"secs\":" + String(c[i].secs) + "}";
  }
  j += "]";
}
