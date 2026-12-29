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
 * web_handlers_espnow_settings.cpp - ESP-NOW / UniversalMesh Settings API Routes
 *
 * Routes:
 *   POST /api/save-espnow-sender    sender enable, debug flag
 *   POST /api/reset-espnow-sender   reset sender settings to defaults
 *   POST /api/save-espnow-modes     DMR + POCSAG forward toggles, DMR mesh hops (TTL 0-4)
 *   POST /api/reset-espnow-modes    reset mode settings to defaults
 *   GET/POST /api/mesh/home         the Home channel (encrypted): name, salt, key
 *   GET  /api/espnow-peer-status    mesh status JSON (live, no reboot needed)
 *
 * Setting changes take effect at next boot (ESP-NOW is initialized once in setup()).
 */

#include "src/web/handlers/web_handlers_espnow_settings.h"
#include "src/system/system_webserver.h"
#include "src/system/system_logger.h"
#include "src/services/system_espnow.h"
#include "include/config.h"
extern void saveSettings();

void registerEspnowSettingsRoutes()
{
  // ── Sender ────────────────────────────────────────────────────────────────

  server.on("/api/save-espnow-sender", HTTP_POST, []() {
    if (!server.hasArg("sender") || !server.hasArg("debug")) {
      server.send(400, "text/plain", "ERROR: Missing parameters");
      return;
    }
    espnowSenderEnabled = (server.arg("sender") == "1");
    espnowDebug         = (server.arg("debug") == "1");
    saveSettings();
    addLogMessage("[MESH] Sender settings saved. Sender: " + String(espnowSenderEnabled ? "on" : "off") +
                  " Debug: " + String(espnowDebug ? "on" : "off"));
    server.send(200, "text/plain", "UniversalMesh sender settings saved. Reboot to apply.");
  });

  server.on("/api/reset-espnow-sender", HTTP_POST, []() {
    espnowSenderEnabled = ESPNOW_SENDER;
    espnowDebug         = ESPNOW_DEBUG;
    espnowChooseCoordinator("auto");
    saveSettings();
    addLogMessage("[MESH] Sender settings reset to default");
    server.send(200, "text/plain", "UniversalMesh sender settings reset to default. Reboot to apply.");
  });

  // ── Protocol Modes ────────────────────────────────────────────────────────

  server.on("/api/save-espnow-modes", HTTP_POST, []() {
    if (!server.hasArg("dmr") || !server.hasArg("pocsag")) {
      server.send(400, "text/plain", "ERROR: Missing parameters");
      return;
    }
    espnowDmrEnabled    = (server.arg("dmr") == "1");
    espnowPocsagEnabled = (server.arg("pocsag") == "1");
    if (server.hasArg("hops")) {
      int hops = server.arg("hops").toInt();
      espnowDmrHops = (uint8_t)constrain(hops, 0, 4);
    }
    saveSettings();
    addLogMessage("[MESH] Modes saved. DMR: " + String(espnowDmrEnabled ? "on" : "off") +
                  " POCSAG: " + String(espnowPocsagEnabled ? "on" : "off") +
                  " DMR hops: " + String(espnowDmrHops));
    server.send(200, "text/plain", "UniversalMesh mode settings saved.");
  });

  server.on("/api/reset-espnow-modes", HTTP_POST, []() {
    espnowDmrEnabled    = ESPNOW_DMR;
    espnowPocsagEnabled = ESPNOW_POCSAG;
    espnowDmrHops       = ESPNOW_DMR_HOPS;
    saveSettings();
    addLogMessage("[MESH] Mode settings reset to default");
    server.send(200, "text/plain", "UniversalMesh mode settings reset to default.");
  });

  // ── Mesh status ───────────────────────────────────────────────────────────
  // Returns JSON array with per-peer ACK status (live, no reboot required).
  // Used by the web UI to show colored status dots next to each receiver MAC.

  server.on("/api/espnow-peer-status", HTTP_GET, []() {
    server.send(200, "application/json", espnowGetPeerStatusJson());
  });

  // ── Which coordinator ─────────────────────────────────────────────────────
  server.on("/api/mesh/coordinators", HTTP_GET, []() {
    server.send(200, "application/json; charset=utf-8", espnowGetCoordinatorsJson());
  });
  // POST mac=auto|<MAC address>. Applies at once
  server.on("/api/mesh/coordinator", HTTP_POST, []() {
    if (!espnowChooseCoordinator(server.arg("mac"))) {
      server.send(400, "text/plain", "ERROR: not a valid address");
      return;
    }
    saveSettings();
    server.send(200, "text/plain", espnowCoordinator.length() ? "Only this coordinator is used now" : "Automatic: the first one that answers");
  });

  // ── Home channel ──────────────────────────────────────────────────────────
  // GET: never gives the key. POST name, salt, key (empty = keep the saved one); empty name = off. Applies at once
  server.on("/api/mesh/home", HTTP_ANY, []() {
    if (server.method() != HTTP_POST) { server.send(200, "application/json; charset=utf-8", espnowGetHomeJson()); return; }
    if (!server.hasArg("name")) { server.send(400, "text/plain", "ERROR: no name"); return; }
    if (const char *err = espnowSetHome(server.arg("name"), server.arg("salt"), server.arg("key"))) {
      server.send(400, "text/plain", String("ERROR: ") + err);
      return;
    }
    saveSettings();
    server.send(200, "text/plain", meshHomeName.length() ? "Home channel saved" : "Home channel removed");
  });

  // ── Mesh inbox: Channel 1 chat and 112 emergency messages ─────────────────
  // GET ?read=1: what is listed counts as seen (the page does this while it is open)
  server.on("/api/mesh/inbox", HTTP_GET, []() {
    server.send(200, "application/json; charset=utf-8", espnowGetInboxJson(server.arg("read") == "1"));
  });
  // POST ch=1|112|home, to=own|all (Ch 1 only; 112 always goes to every Wijk, home to the own one), text. Waits for the mesh task
  // (normally ~10 ms, at most 1.5 s) so the page gets the result.
  server.on("/api/mesh/send", HTTP_POST, []() {
    bool is112 = server.arg("ch") == "112";
    int req = espnowMeshSend(is112, server.arg("to") == "all", server.arg("text").c_str(), server.arg("ch") == "home");
    if (!req) { server.send(400, "text/plain", String("ERROR: ") + espnowMeshSendError()); return; }
    unsigned long start = millis();
    int res = 0;
    while ((res = espnowMeshSendResult(req)) == 0 && millis() - start < 1500) delay(10);
    if (res > 0) server.send(200, "text/plain", is112 ? "OK: 112 sent to all Wijks" : server.arg("ch") == "home" ? "OK: sent on the Home channel, to your own Wijk" : "OK: sent");
    else if (res == 0) server.send(200, "text/plain", "OK: queued (the mesh is busy)");
    else server.send(500, "text/plain", String("ERROR: ") + espnowMeshSendError());
  });
  // POST on=1|0: Ch 1 messages (with ch=home: Home messages) on the hotspot's screen (112 always shows). Applies at once.
  server.on("/api/mesh/ch1-notice", HTTP_POST, []() {
    if (server.arg("ch") == "home") {
      meshHomeNotice = server.arg("on") == "1";
      saveSettings();
      addLogMessage(String("[MESH] Home messages on the screen: ") + (meshHomeNotice ? "on" : "off"));
      server.send(200, "text/plain", meshHomeNotice ? "Home messages show on the screen" : "Home messages no longer show on the screen");
      return;
    }
    meshCh1Notice = server.arg("on") == "1";
    saveSettings();
    addLogMessage(String("[MESH] Ch 1 messages on the screen: ") + (meshCh1Notice ? "on" : "off"));
    server.send(200, "text/plain", meshCh1Notice ? "Ch 1 messages show on the screen" : "Ch 1 messages no longer show on the screen");
  });
  // POST id=<id>&k=<its key>: one message out. The key must still match (see espnowInboxDelete).
  server.on("/api/mesh/inbox/delete", HTTP_POST, []() {
    if (!server.hasArg("id")) { server.send(400, "text/plain", "ERROR: no id"); return; }
    uint32_t id = (uint32_t)strtoul(server.arg("id").c_str(), nullptr, 10);
    uint32_t key = (uint32_t)strtoul(server.arg("k").c_str(), nullptr, 10);
    if (!key || !espnowInboxDelete(id, key)) {
      server.send(409, "text/plain", "ERROR: that message is no longer in the inbox");
      return;
    }
    addLogMessage("[MESH] Message deleted from the web page");
    server.send(200, "text/plain", "OK");
  });
  server.on("/api/mesh/inbox/clear", HTTP_POST, []() {
    espnowClearInbox();
    server.send(200, "text/plain", "OK");
  });
}
