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
 * service_wireguard.cpp - WireGuard VPN Client Implementation
 */

#include "src/services/service_wireguard.h"
#include "src/system/system_logger.h"
#include "src/services/service_mqtt.h"
#include "src/services/wireguard_logic.h"
#include "src/mmdvm/mmdvm_dmr.h"          // dmrRequestReconnect
#include "src/mmdvm/mmdvm_dapnet.h"       // dapnetRequestReconnect
#include "src/system/system_dirgate.h"    // dirGateQuietForMs
#include "src/system/system_eth.h"
#include "include/config.h"
#include <WiFi.h>
#include <time.h>
#include <atomic>

// Extern globals from main .ino
extern bool wgEnabled;
extern bool mqttEnabled;
extern String wgLocalIp;
extern String wgPrivateKey;
extern String wgPublicKey;
extern String wgEndpoint;
extern uint16_t wgEndpointPort;
extern String wgDns;
extern String wgAllowedIps;
extern String mqttWgTaskTopic;

// WireGuard status
bool wireguardConnected = false;
TaskHandle_t wireguardTaskHandle = NULL;

// WireGuard instance
static WireGuardVPN wg;

static const uint32_t WG_RETRY_MS = 30000;          // after an error
static const uint32_t WG_STARTING_MS = 120000;      // after the start of the hotspot: no waiting for a quiet moment

static std::atomic<bool> taskRuns{false};
static std::atomic<uint32_t> changedMs{0};
static std::atomic<uint32_t> changes{0};            // goes up with every change of the settings
static const char *volatile state = "Off";            // at most 25 characters: Details on the TFT screen

const char *wireguardState() { return wgEnabled || taskRuns ? state : "Off"; }

void wireguardApply()
{
  changedMs = millis();
  changes++;
  if (wgEnabled) initWireguardTask();
}

/*
 * Initialize WireGuard task
 */
void initWireguardTask()
{
  if (taskRuns.exchange(true)) return;
  state = "Starting";
  BaseType_t result = xTaskCreatePinnedToCore(
      wireguardTask,      // Task function
      "WireGuard Task",   // Task name
      WG_TASK_STACK,      // Stack size
      NULL,               // Parameters
      WG_TASK_PRIORITY,   // Priority
      &wireguardTaskHandle, // Task handle
      0                   // Core 0 (network)
  );
  if (result != pdPASS)
  {
    taskRuns = false;
    state = "Not enough memory";
    addLogMessage("[WireGuard Task] ERROR: not enough memory to start, free heap " + String(ESP.getFreeHeap()));
    return;
  }

  addLogMessage("[WireGuard Task] Started");
  publishMqtt(mqttWgTaskTopic.c_str(), "{\"event\":\"started\"}");
}

// Off, or other settings than the ones in use
static bool changedSince(uint32_t used) { return !wgEnabled || changes != used; }

// false = stopped early, something changed
static bool waitFor(uint32_t ms, uint32_t used)
{
  for (uint32_t start = millis(); millis() - start < ms; vTaskDelay(pdMS_TO_TICKS(200)))
    if (changedSince(used)) return false;
  return !changedSince(used);
}

// Everything that talks to the internet logs in again, from its new address
static void routeMoved()
{
  dmrRequestReconnect();
  dapnetRequestReconnect();
  if (mqttEnabled) mqttApply();
}

static bool networkUp() { return WiFi.status() == WL_CONNECTED || ethConnected; }

// The tunnel is open: watch it, until it has to close
static void watchTunnel(uint32_t used)
{
  WgWatch watch(millis());
  while (true)
  {
    WgIn in;
    in.now = millis();
    in.answers = wg.answers();
    in.hasRoute = wg.hasRoute();
    in.stop = changedSince(used);
    in.quiet = dirGateQuietForMs() >= WG_QUIET_MS;
    in.starting = in.now < WG_STARTING_MS;

    bool first = !watch.used;
    WgDo what = watch.step(in);
    if (what == WgDo::TakeRoute)
    {
      wg.useRoute();
      addLogMessage(first ? "[WireGuard Task] Connected! Local IP: " + wgLocalIp
                          : String("[WireGuard Task] Network came back, internet through the tunnel again"));
      if (first) publishMqtt(mqttWgTaskTopic.c_str(), "{\"event\":\"connected\",\"local_ip\":\"" + wgLocalIp + "\"}");
      routeMoved();
    }
    else if (what == WgDo::Close)
    {
      const bool lost = !in.stop;
      wireguardConnected = false;
      wg.end();
      addLogMessage(!lost ? "[WireGuard Task] Tunnel closed"
                          : watch.used ? "[WireGuard Task] The server does not answer any more: back to normal internet, trying again"
                                       : "[WireGuard Task] The server does not answer, trying again");
      publishMqtt(mqttWgTaskTopic.c_str(), lost ? "{\"event\":\"no_answer\"}" : "{\"event\":\"closed\"}");
      if (watch.used) routeMoved();
      return;
    }
    wireguardConnected = watch.used && in.answers;
    state = watch.waiting ? (in.stop ? "Stops after the call" : "Ready after this call")
          : wireguardConnected ? "Connected" : "Waiting for an answer";
    vTaskDelay(pdMS_TO_TICKS(500));
  }
}

// WireGuard requires valid system time for the handshake. false = something changed
static bool waitForNetworkAndTime(uint32_t used)
{
  if (!networkUp())
  {
    state = "Waiting for the network";
    addLogMessage("[WireGuard Task] Waiting for network connection...");
    while (!networkUp()) if (!waitFor(1000, used)) return false;
  }
  if (time(nullptr) < 1000000)
  {
    state = "Waiting for the time";
    addLogMessage("[WireGuard Task] Network available, waiting for valid time (NTP)...");
    for (int seconds = 1; time(nullptr) < 1000000; seconds++)
    {
      if (!waitFor(1000, used)) return false;
      if (seconds % 60 == 0)
      {
        addLogMessage("[WireGuard Task] WARNING: NTP time not available after 60s - WireGuard requires valid time!");
        publishMqtt(mqttWgTaskTopic.c_str(), "{\"event\":\"ntp_timeout_warning\"}");
      }
    }
  }
  return !changedSince(used);
}

// While it is switched on: open the tunnel, watch it, and again after a change or when the server is gone
static void tunnelLoop()
{
  while (wgEnabled)
  {
    if (changes)                                     // maybe more settings follow: wait, so it opens only once
      while (wgEnabled && millis() - changedMs < WG_APPLY_MS) vTaskDelay(pdMS_TO_TICKS(100));
    const uint32_t used = changes;
    if (!waitForNetworkAndTime(used)) continue;

    // Copies: begin() can take 10 seconds, and the web page may save other settings in that time
    const String privateKey = wgPrivateKey, publicKey = wgPublicKey, endpoint = wgEndpoint, dns = wgDns, allowed = wgAllowedIps;
    IPAddress localIp;
    const char *wrong = "";
    if (privateKey.isEmpty() || publicKey.isEmpty() || endpoint.isEmpty() || wgLocalIp.isEmpty()) wrong = "Not completely set up";
    else if (!localIp.fromString(wgLocalIp)) wrong = "Local IP is not valid";
    if (wrong[0])
    {
      state = wrong;
      addLogMessage(String("[WireGuard Task] ERROR: ") + wrong);
      publishMqtt(mqttWgTaskTopic.c_str(), "{\"event\":\"config_error\"}");
      while (waitFor(60000, used)) {}                // until it is changed
      continue;
    }

    state = "Connecting";
    addLogMessage("[WireGuard Task] Connecting to " + endpoint + ":" + String(wgEndpointPort));
    publishMqtt(mqttWgTaskTopic.c_str(),
                "{\"event\":\"connecting\",\"endpoint\":\"" + endpoint +
                "\",\"port\":" + String(wgEndpointPort) + "}");
    if (wg.begin(localIp, privateKey.c_str(), endpoint.c_str(), publicKey.c_str(), wgEndpointPort, dns.c_str(), allowed.c_str()))
    {
      watchTunnel(used);
      continue;
    }
    state = wg.error();
    addLogMessage(String("[WireGuard Task] Failed: ") + wg.error());
    publishMqtt(mqttWgTaskTopic.c_str(), "{\"event\":\"connect_failed\"}");
    waitFor(WG_RETRY_MS, used);
  }
}

/*
 * WireGuard VPN task: runs while WireGuard is switched on, its memory is free again after that
 */
void wireguardTask(void *parameter)
{
  do
  {
    tunnelLoop();
    state = "Off";
    addLogMessage("[WireGuard Task] Stopped");
    wireguardTaskHandle = NULL;
    taskRuns = false;
  } while (wgEnabled && !taskRuns.exchange(true));   // switched on again just now, and nobody started a new task
  vTaskDelete(NULL);
}
