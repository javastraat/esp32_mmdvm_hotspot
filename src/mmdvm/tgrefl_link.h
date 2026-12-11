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
 * tgrefl_link.h - what P25 and NXDN share: settings in NVS, favourites, the link to one reflector
 * (resolve, poll, unlink, reconnect), the list of last callers and the counters.
 *
 * In both modes a reflector is a talkgroup: its number is the talkgroup the radios use. The modes
 * (mmdvm_p25.cpp, mmdvm_nxdn.cpp) own one TgReflLink each and do the frames themselves. Everything
 * runs in the multi-mode core task, except the request functions and the getters.
 * Ported from fernandofatech's Community Edition fork (9a98529), all credit to him.
 */
#pragma once
#include <Arduino.h>
#include <WiFiUdp.h>

enum TgLinkState : uint8_t { TG_LINK_NONE, TG_LINK_WAIT_NET, TG_LINK_DNS_FAIL, TG_LINK_LINKING,
                             TG_LINK_LINKED, TG_LINK_LOST };
const char *tgLinkStateName(TgLinkState s);

struct TgSettings {
  uint32_t reflId;        // talkgroup = reflector number, 0 = none
  char     reflHost[48];
  uint16_t reflPort;
  uint16_t code;          // P25: NAC (0-0xFFF), NXDN: RAN (0-63)
  uint8_t  hang;          // modem hang time, seconds
  uint8_t  txLevel;       // 0 = the global TX level
  bool     autoLink;      // link the saved reflector when the mode becomes active
  bool     followRf;      // a call from the radio to another known talkgroup links that reflector
};

struct TgCaller { uint32_t id; bool rf; uint32_t epoch; uint16_t secs; uint32_t dst; };

struct TgStats {
  uint32_t pktIn, pktOut, polls, pollReplies, dataIn, dataOut, reconnects, rfCalls, netCalls, rfDropsNet,
           badCode, fecErrors, lost;
  uint32_t loopGapMax, pktGapMax;   // diagnostics: longest pause between loop passes / data packets (ms)
};

struct TgLinkConfig {
  const char *tag;        // "P25" / "NXDN": logs, MQTT
  const char *nvs;        // NVS namespace
  uint16_t defaultCode;
  uint16_t defaultPort;
  int  (*buildPoll)(uint8_t *out, const char *callsign, uint16_t tg);     // returns the length
  int  (*buildUnlink)(uint8_t *out, const char *callsign, uint16_t tg);
  bool (*isPollReply)(const uint8_t *pkt, int len);
  void (*onData)(const uint8_t *pkt, int len);                            // anything else from the reflector
  void (*onLost)();                                                       // the link dropped (end a net call)
};

static const int TG_MAX_FAVORITES = 12;
static const int TG_CALLER_SLOTS = 8;

class TgReflLink {
public:
  explicit TgReflLink(const TgLinkConfig &cfg);
  TgSettings s;
  uint32_t favs[TG_MAX_FAVORITES];
  int favCount = 0;
  TgStats stats;
  String *mqttTopic = nullptr;

  void load();
  void save();
  bool isFavorite(uint32_t id) const;
  bool toggleFavorite(uint32_t id);       // true when it is a favourite now

  // Any task: link a reflector (saved as the one to use) / unlink and forget it
  void requestLink(uint32_t tg, const char *host, uint16_t port);
  void requestUnlink();

  TgLinkState state() const { return m_state; }
  bool linked() const { return m_state == TG_LINK_LINKED; }
  bool canSend() const { return m_resolved && (m_state == TG_LINK_LINKED || m_state == TG_LINK_LINKING); }
  const char *gatewayCall() const { return m_call; }

  // Core task
  void start();                           // mode became active
  void stop();                            // mode goes away: unlink, close
  void loop(unsigned long now);           // requests, link state, packets from the reflector
  void send(const uint8_t *data, int len);
  void publish(const String &json);

  void callerAdd(uint32_t id, uint32_t dst, bool rf);
  void callerEnd(unsigned long ms);
  int  lastCallers(TgCaller *out, int max);

  // ,"reflector":..,"state":.. counters and callers (no braces)
  void statusFields(String &j, String (*callName)(uint32_t id));

private:
  const TgLinkConfig &m_cfg;
  WiFiUDP m_udp;
  volatile TgLinkState m_state = TG_LINK_NONE;
  IPAddress m_ip;
  bool m_resolved = false;
  unsigned long m_lastPollMs = 0, m_lastRxMs = 0, m_linkStartMs = 0, m_lastDnsMs = 0;
  int m_polls = 0;
  char m_call[11];
  portMUX_TYPE m_mux;
  volatile bool m_reqLink = false, m_reqUnlink = false;
  uint32_t m_reqTg = 0;
  char m_reqHost[48];
  uint16_t m_reqPort = 0;
  TgCaller m_callers[TG_CALLER_SLOTS];
  int m_callerHead = 0, m_callerCount = 0;
  portMUX_TYPE m_callerMux;

  void startLink();
  void dropLink(bool unlink);
  void sendPoll();
  void handleRequests();
};
