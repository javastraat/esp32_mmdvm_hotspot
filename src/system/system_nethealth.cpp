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
 * system_nethealth.cpp - see system_nethealth.h
 */
#include "src/system/system_nethealth.h"
#include "src/system/system_logger.h"
#include <WiFi.h>
#include <ETH.h>
#include <esp_heap_caps.h>
#include <esp_timer.h>
#include <lwip/sockets.h>
#include <fcntl.h>
#include <errno.h>

extern volatile bool ethConnected;

static uint8_t wifiKicks = 0;        // Wi-Fi reconnects since the master was last heard
static bool lostLogged = false;

static const uint8_t KICKS_BEFORE_RESTART = 2;
static const int64_t NO_RESTART_FIRST_US = 10LL * 60 * 1000000;   // never in the first 10 minutes

// TCP connect to the gateway: an accepted or a refused connection both prove the gateway answered.
// 1 = reachable, 0 = no answer within timeoutMs, -1 = no socket (out of memory)
static int probePort(IPAddress ip, uint16_t port, int timeoutMs)
{
  int s = socket(AF_INET, SOCK_STREAM, 0);
  if (s < 0) return -1;
  fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
  struct sockaddr_in to = {};
  to.sin_family = AF_INET;
  to.sin_port = htons(port);
  to.sin_addr.s_addr = (uint32_t)ip;
  int result = 0;
  if (connect(s, (struct sockaddr *)&to, sizeof(to)) == 0) {
    result = 1;
  } else if (errno == ECONNREFUSED) {
    result = 1;
  } else if (errno == EINPROGRESS) {
    fd_set wr;
    FD_ZERO(&wr);
    FD_SET(s, &wr);
    struct timeval tv = {timeoutMs / 1000, (timeoutMs % 1000) * 1000};
    if (select(s + 1, nullptr, &wr, nullptr, &tv) > 0) {
      int err = 0;
      socklen_t len = sizeof(err);
      getsockopt(s, SOL_SOCKET, SO_ERROR, &err, &len);
      result = (err == 0 || err == ECONNREFUSED) ? 1 : 0;
    }
  }
  close(s);
  return result;
}

// Port 80 (router web page) or 53 (DNS over TCP): most routers answer one of them, even if refused
static int gatewayReachable(IPAddress gw)
{
  if ((uint32_t)gw == 0) return 0;
  int r = probePort(gw, 80, 1000);
  if (r != 0) return r;
  return probePort(gw, 53, 1000);
}

static IPAddress currentGateway() { return ethConnected ? ETH.gatewayIP() : WiFi.gatewayIP(); }

// One line: link, memory, gateway. Returns the gateway result (1 / 0 / -1).
static int logHealth(const char *why)
{
  String line = String("[NET] ") + why + " - ";
  if (ethConnected) {
    line += "Ethernet, IP " + ETH.localIP().toString() + ", gw " + ETH.gatewayIP().toString();
  } else {
    wl_status_t st = WiFi.status();
    line += "WiFi " + String(st == WL_CONNECTED ? "connected" : "status " + String((int)st));
    if (st == WL_CONNECTED) {
      line += ", RSSI " + String(WiFi.RSSI()) + " dBm, ch " + String(WiFi.channel()) +
              ", AP " + WiFi.BSSIDstr() + ", IP " + WiFi.localIP().toString() +
              ", gw " + WiFi.gatewayIP().toString();
    }
  }
  line += " | internal RAM " + String(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024) + " KB free, lowest " +
          String(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024) + " KB, block " +
          String(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) / 1024) + " KB";
  int gw = gatewayReachable(currentGateway());
  line += String(" | gateway: ") + (gw > 0 ? "answers" : gw == 0 ? "NO ANSWER" : "no socket (memory)");
  addLogMessage(line);
  return gw;
}

void netHealthMasterLost()
{
  lostLogged = true;
  logHealth("Master silent");
}

bool netHealthLoginRoundFailed()
{
  int gw = logHealth("Login round failed");
  if (gw > 0) {
    addLogMessage("[NET] Local network works - the master or the internet path is down, waiting");
    return true;
  }
  if (ethConnected) return true;   // the Ethernet driver handles its own link
  if (WiFi.status() != WL_CONNECTED) return false;   // the Wi-Fi task is already reconnecting

  if (wifiKicks >= KICKS_BEFORE_RESTART) {
    if (esp_timer_get_time() < NO_RESTART_FIRST_US) {
      addLogMessage("[NET] Still no network after " + String(wifiKicks) + " Wi-Fi reconnects - no restart in the first 10 min");
      return false;
    }
    addLogMessage("[NET] Still no network after " + String(wifiKicks) + " Wi-Fi reconnects - restarting");
    delay(500);   // let the log line reach USB
    ESP.restart();
  }
  wifiKicks++;
  addLogMessage("[NET] Wi-Fi says connected but nothing gets through - reconnecting Wi-Fi (" +
                String(wifiKicks) + "/" + String(KICKS_BEFORE_RESTART) + ")");
  WiFi.disconnect(false, false);   // the Wi-Fi task sees the loss and connects again (all slots)
  return false;
}

void netHealthMasterBack()
{
  if (lostLogged || wifiKicks) {
    addLogMessage(String("[NET] Network back, master answers") +
                  (wifiKicks ? " (after " + String(wifiKicks) + " Wi-Fi reconnect" + (wifiKicks > 1 ? "s)" : ")") : String("")));
  }
  lostLogged = false;
  wifiKicks = 0;
}
