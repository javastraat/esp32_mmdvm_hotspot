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
 * Web Server System Module Implementation
 */

#include "src/system/system_webserver.h"
#include "src/web/include/html_out.h"
#include <esp_system.h>   // esp_random() - session token (login page)
#include "src/system/system_wifi.h"
#include "src/system/system_eth.h"
#include "src/system/system_logger.h"
#include "src/system/system_power.h"
#include "src/system/system_oled.h"
#include "src/system/system_firmware.h"
#include "src/system/modem_flasher.h"
#include <HTTPClient.h>
#include <PubSubClient.h>
#include "src/web/pages/main.h"
#include "src/web/pages/live.h"
#include "src/web/pages/player.h"
#include "src/system/voice_tap.h"
#include "src/system/player_decoder.h"
#include "src/web/pages/system_login.h"
#include "src/web/pages/mode_dmr.h"
#include "src/web/pages/mode_dstar.h"
#include "src/web/pages/mode_ysf.h"
#include "src/web/pages/mode_p25.h"
#include "src/web/pages/system_lists.h"
#include "src/web/pages/mode_nxdn.h"
#include "src/web/pages/mode_ysf2dmr.h"
#include "src/web/pages/mode_dmr2ysf.h"
#include "src/web/pages/mode_nxdn2dmr.h"
#include "src/web/pages/mode_dmr2nxdn.h"
#include "src/web/pages/mode_ysf2nxdn.h"
#include "src/web/pages/mode_nxdn2ysf.h"
#include "src/web/pages/mode_ysf2p25.h"
#include "src/web/pages/mode_p252ysf.h"
#include "src/web/pages/mode_m17.h"
#include "src/web/pages/mode_pocsag.h"
#include "src/web/pages/system_hotspot.h"
#include "src/web/pages/service_dapnet.h"
#include "src/web/pages/service_hampager.h"
#include "src/mmdvm/mmdvm_pocsag.h"
#include "src/mmdvm/mmdvm_dapnet.h"
#include "src/web/pages/system_serial.h"
#include "src/web/pages/system_status.h"
#include "src/web/pages/system_admin.h"
#include "src/web/pages/system_backup.h"
#include "src/web/pages/system_extra.h"
#include "src/web/pages/system_littlefs.h"
#include "src/web/pages/system_firmware.h"
#include "src/web/pages/system_info.h"
#include "src/web/pages/system_license.h"
#include "src/system/system_origin.h"
#include "src/system/system_heapdebug.h"
#include "src/system/system_fwcheck.h"
#include "src/system/system_telemetry.h"
#include "src/system/system_fwupdate.h"   // processDeviceFirmwareUpdate()
#include "src/services/system_espnow.h"   // processCoordinatorChoice()
#include "src/system/system_activity.h"   // getDmrTodayJson() (/api/today)
#if BOARD_HAS_TFT
#include "src/display/tft_display.h"
#endif
#include "src/web/pages/service_mqtt.h"
#include "src/web/pages/service_wireguard.h"
#include "src/web/pages/system_sdcard.h"
#include "src/web/pages/system_database.h"
#include "src/web/pages/system_hardware.h"
#include "src/web/pages/system_network.h"
#include "src/web/pages/system_wifi.h"
#include "src/web/pages/system_modem.h"
#include "src/web/pages/system_setup.h"
#include "src/web/api/pocsag_send.h"
#include "src/system/sdcard_handlers.h"
#include <Update.h>
#include "src/web/include/touch_icon_png.h"
#include "src/web/include/pwa_icon_192_png.h"
#include "src/web/include/pwa_icon_512_png.h"
#include "src/web/include/pwa_icon_maskable_192_png.h"
#include "src/web/handlers/web_handlers_ota.h"
#include "src/web/handlers/web_handlers_admin.h"
#include "src/web/handlers/web_handlers_config.h"
#include "src/web/handlers/web_handlers_nvs.h"
#include "src/web/handlers/web_handlers_dmr_settings.h"
#include "src/web/handlers/web_handlers_modes.h"
#include "src/system/system_ysfdir.h"
#include "src/system/system_fcsdir.h"
#include "src/web/handlers/web_handlers_m17.h"
#include "src/system/system_m17dir.h"
#include "src/web/handlers/web_handlers_p25nxdn.h"
#include "src/web/handlers/web_handlers_ysf2dmr.h"
#include "src/web/handlers/web_handlers_dmr2ysf.h"
#include "src/web/handlers/web_handlers_nxdn2dmr.h"
#include "src/web/handlers/web_handlers_dmr2nxdn.h"
#include "src/web/handlers/web_handlers_ysfnxdn.h"
#include "src/web/handlers/web_handlers_ysfp25.h"
#include "src/web/handlers/web_handlers_lists.h"
#include "src/system/system_p25nxdndir.h"
#include "src/web/handlers/web_handlers_dstar.h"   // D-Star (from fernandofatech's CE fork)
#include "src/system/system_dstardir.h"
#include "src/system/system_dmrhostdir.h"
#include "src/system/system_tgdir.h"
#include "src/system/system_dirgate.h"
#include "src/system/system_xlxdir.h"
#include "src/web/handlers/web_handlers_setup.h"
#include "src/web/handlers/web_handlers_mqtt_settings.h"
#include "src/web/handlers/web_handlers_wg_settings.h"
#include "src/web/handlers/web_handlers_network_settings.h"
#include "src/web/handlers/web_handlers_hw_settings.h"
#include "src/web/handlers/web_handlers_radio.h"
#include "src/web/handlers/web_handlers_pocsag.h"
#include "src/web/handlers/web_handlers_wifi.h"
#include "src/web/handlers/web_handlers_snapshots.h"
#include "src/web/handlers/web_handlers_telegram_settings.h"
#include "src/web/pages/service_telegram.h"
#include "src/web/pages/service_watchlist.h"
#include "src/web/pages/service_nets.h"
#include "src/web/pages/system_bands_page.h"
#include "src/system/time_mark.h"
#include "src/web/handlers/web_handlers_espnow_settings.h"
#include "src/web/pages/service_espnow.h"
#include "src/web/handlers/web_handlers_bootlogos.h"
#include "src/web/handlers/web_handlers_bootlogo_maker.h"
#include "src/web/handlers/web_handlers_bmapi.h"   // BrandMeister / TGIF Manager (from fernandofatech's CE fork)
#include "src/system/system_bmapi.h"
#include "src/web/handlers/web_handlers_watchlist.h"
#include "src/system/system_watchlist.h"
#include "src/web/handlers/web_handlers_nets.h"
#include "src/web/handlers/web_handlers_bands.h"
#include "src/system/system_nets.h"
#include "src/web/handlers/web_handlers_quiet.h"
#include "src/system/system_quiet.h"
#include "src/system/system_bands.h"

extern "C"
{
#include <nvs_flash.h>
#include <nvs.h>
}

// External references to runtime settings (defined in main .ino)
extern bool modeDmrEnabled;
extern bool modeDstarEnabled;
extern bool modeYsfEnabled;
extern bool modeP25Enabled;
extern bool modeNxdnEnabled;
extern bool modePocsagEnabled;
extern bool dapnetEnabled;
extern uint32_t pocsagFrequency;
extern String dapnetServer;
extern uint16_t dapnetPort;
extern String dapnetNodeCs;
extern String dapnetAuthKey;
extern uint32_t dapnetRic;
extern String pocsagWhitelist;
extern String pocsagBlacklist;
extern String userCallsign;
extern uint32_t userDmrId;
extern uint8_t userDmrSsid;
extern uint32_t dmrRxFreq;
extern uint32_t dmrTxFreq;
extern uint8_t dmrColorCode;
extern uint8_t dmrRfPower;
extern String dmrServer;
extern uint16_t dmrPort;
extern uint16_t dmrLocalPort;
extern String dmrPassword;
extern uint16_t dmrHistorySize;
extern uint16_t dmrActivityTimeout;
extern uint16_t dmrUserCacheSize;
extern uint16_t dmrCallsignCacheSize;
extern uint16_t dmrApiTimeout;
extern String hotspotCallsign;
extern String hotspotSuffix;
extern String hotspotLatitude;
extern String hotspotLongitude;
extern int hotspotHeight;
extern String hotspotLocation;
extern String hotspotDescription;
extern String hotspotUrl;
extern String dmrApiUrl;
extern String qrzLookupUrl;
extern bool mqttEnabled;
extern String mqttBroker;
extern uint16_t mqttPort;
extern String mqttUser;
extern String mqttPassword;
extern String mqttStatusTopic;
extern String mqttLogsTopic;
extern String mqttHardwareTopic;

extern String mqttLoggerTaskTopic;
extern String mqttOledTaskTopic;
extern String mqttLedTaskTopic;
extern String mqttWifiTaskTopic;
extern String mqttEthTaskTopic;
extern String mqttArduinoOtaTaskTopic;
extern String mqttNtpTaskTopic;
extern String mqttMqttClientTaskTopic;
extern String mqttWebServerTaskTopic;
extern String mqttSdCardTaskTopic;
extern String mqttSensorTaskTopic;
extern String mqttWgTaskTopic;

extern String mqttModemTaskTopic;
extern String mqttDmrTaskTopic;
extern String mqttDstarTaskTopic;
extern String mqttYsfTaskTopic;
extern String mqttP25TaskTopic;
extern String mqttNxdnTaskTopic;
extern String mqttPocsagTaskTopic;

extern String mqttSubscribeTopic;
extern uint16_t mqttSendHardwareInfo;
extern bool mqttHardwareInfoLog;

extern bool wgEnabled;
extern String wgLocalIp;
extern String wgPrivateKey;
extern String wgPublicKey;
extern String wgEndpoint;
extern uint16_t wgEndpointPort;
extern String wgDns;
extern String wgAllowedIps;
extern bool wireguardConnected;

extern bool mdnsEnabled;
extern String mdnsHostname;
extern bool ntpEnabled;
extern String ntpServer;
extern int32_t ntpGmtOffsetSec;
extern int32_t ntpDaylightOffsetSec;
extern uint32_t ntpSyncIntervalMs;
extern bool webEnabled;
extern uint16_t webServerPort;
extern String webUsername;
extern String webPassword;

// Session cookie, replacing HTTP Basic Auth's native browser popup with our own login page
// (src/web/pages/system_login.h). Single admin session: a new login just replaces the old token.
// Token lives in RAM only (reboot or logout clears it); SESSION_MAX_AGE_MS limits how long an old
// cookie stays valid.
static String        sessionToken;         // "" = no active session
static unsigned long sessionCreatedMs = 0;
static const unsigned long SESSION_MAX_AGE_MS = 24UL * 60 * 60 * 1000;   // 24 h

static String makeSessionToken() {
  String t;
  for (int i = 0; i < 4; i++) { char b[9]; snprintf(b, sizeof(b), "%08lx", (unsigned long)esp_random()); t += b; }
  return t;
}

// Last web page load (not /api/ polls): the automatic update check waits until pages are quiet
volatile unsigned long webLastPageMs = 0;

static bool sessionValid(WebServer &srv) {
  if (!sessionToken.length() || millis() - sessionCreatedMs > SESSION_MAX_AGE_MS) return false;
  String cookie = srv.header("Cookie");
  int i = cookie.indexOf("session=");
  if (i < 0) return false;
  int end = cookie.indexOf(';', i);
  String v = cookie.substring(i + 8, end < 0 ? cookie.length() : (unsigned int)end);
  return v == sessionToken;
}
extern String wifiSsid;
extern String wifiPassword;
#define WIFI_SLOT_COUNT 6
extern String wifiSlotLabel[WIFI_SLOT_COUNT];
extern String wifiSlotSsid[WIFI_SLOT_COUNT];
extern String wifiSlotPass[WIFI_SLOT_COUNT];
extern String wifiApSsid;
extern String wifiApPassword;
extern uint8_t wifiApChannel;
extern uint8_t wifiMaxRetries;
extern bool ethEnabled;
extern bool ethDebug;
extern bool dnsFallbackEnabled;
extern String dnsFallbackIp;
extern int ledPin;
extern int buttonPin;
extern bool oledEnabled;
extern int i2cSdaPin;
extern int i2cSclPin;
extern int oledI2cAddress;
extern int oledWidth;
extern int oledHeight;

extern void saveSettings();


TaskHandle_t webServerTaskHandle = NULL;
// Constructed with compile-time default; reconstructed in webServerTask() using
// placement new after loadSettings() has populated webServerPort from NVS.
extern uint16_t webServerPort;
WebServer server(webServerPort);

// Apple touch icon — 180x180 PNG generated from the SVG antenna icon
// Stored in PROGMEM (web/include/touch_icon_png.h), served to iOS devices
static void serveTouchIconPNG()
{
  server.sendHeader("Cache-Control", "max-age=86400");
  server.send_P(200, "image/png",
                (const char *)TOUCH_ICON_PNG, TOUCH_ICON_PNG_LEN);
}

// Favicon SVG served at /favicon.ico
//static const char FAVICON_SVG[] PROGMEM = R"rawsvg(<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 64 64'><rect width='64' height='64' rx='12' fill='#222'/><path d='M32 18v28' stroke='#00bfff' stroke-width='5' stroke-linecap='round'/><path d='M22 28a14 14 0 0 1 20 0' stroke='#00bfff' stroke-width='4' fill='none' stroke-linecap='round'/><path d='M16 22a22 22 0 0 1 32 0' stroke='#00bfff' stroke-width='3.5' fill='none' stroke-linecap='round'/><circle cx='32' cy='50' r='5' fill='#00bfff'/></svg>)rawsvg";
static const char FAVICON_SVG[] PROGMEM = R"rawsvg(<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 40 40'><g><path fill='#010101' d='M22.603,19.604c1.136-0.807,1.88-2.131,1.88-3.626c0-2.452-1.994-4.446-4.444-4.446c-2.451,0-4.445,1.994-4.445,4.446c0,1.495,0.745,2.82,1.881,3.627l-5.008,14.432c-0.132,0.378,0.068,0.791,0.447,0.924C12.991,34.986,13.072,35,13.15,35c0.3,0,0.581-0.188,0.684-0.488l1.02-2.933h10.37l1.017,2.933C26.344,34.813,26.626,35,26.927,35c0.078,0,0.157-0.014,0.237-0.039c0.378-0.133,0.578-0.546,0.446-0.924L22.603,19.604z M20.038,12.991c1.646,0,2.986,1.34,2.986,2.987c0,1.646-1.34,2.986-2.986,2.986c-1.647,0-2.986-1.34-2.986-2.986C17.052,14.331,18.391,12.991,20.038,12.991z M20.038,20.423c0.435,0,0.854-0.064,1.252-0.181l1.603,4.622h-5.709l1.604-4.622C19.185,20.359,19.604,20.423,20.038,20.423z M15.356,30.129l1.324-3.814h6.715l1.325,3.814H15.356z'/><path fill='#010101' d='M14.12,21.617c0.142,0.142,0.327,0.212,0.511,0.212c0.187,0,0.373-0.07,0.515-0.212c0.282-0.283,0.282-0.743,0-1.025c-1.234-1.231-1.913-2.87-1.913-4.613c0-1.743,0.678-3.381,1.911-4.613c0.282-0.283,0.282-0.742,0-1.026c-0.285-0.282-0.743-0.282-1.025,0c-1.507,1.506-2.336,3.508-2.336,5.639C11.782,18.108,12.612,20.111,14.12,21.617z'/><path fill='#010101' d='M12.581,23.154c-1.919-1.916-2.974-4.465-2.974-7.176c0-2.71,1.055-5.259,2.973-7.178c0.283-0.283,0.283-0.742,0-1.025c-0.284-0.283-0.743-0.282-1.025,0.001c-2.191,2.191-3.398,5.104-3.398,8.202s1.208,6.011,3.4,8.202c0.142,0.142,0.326,0.212,0.512,0.212s0.372-0.07,0.513-0.212C12.864,23.896,12.864,23.438,12.581,23.154z'/><path fill='#010101' d='M5.982,15.979c0-3.678,1.432-7.137,4.034-9.741c0.283-0.283,0.283-0.742,0-1.025c-0.283-0.283-0.743-0.283-1.025,0c-2.876,2.877-4.46,6.7-4.46,10.766c0,4.065,1.584,7.889,4.46,10.766c0.142,0.141,0.327,0.211,0.513,0.211s0.372-0.07,0.513-0.211c0.283-0.284,0.283-0.744,0-1.026C7.415,23.115,5.982,19.656,5.982,15.979z'/><path fill='#010101' d='M26.768,15.979c0,1.742-0.679,3.38-1.911,4.612c-0.282,0.282-0.282,0.741,0,1.024c0.142,0.142,0.328,0.213,0.514,0.213c0.185,0,0.37-0.071,0.512-0.213c1.507-1.506,2.337-3.508,2.337-5.637c0-2.131-0.831-4.134-2.338-5.64c-0.283-0.283-0.741-0.282-1.026,0c-0.282,0.283-0.282,0.742,0.001,1.025C26.089,12.596,26.768,14.235,26.768,15.979z'/><path fill='#010101' d='M28.445,7.775c-0.285-0.283-0.744-0.282-1.026,0.001c-0.284,0.283-0.284,0.742,0,1.024c1.917,1.917,2.973,4.466,2.973,7.178c0,2.709-1.055,5.258-2.971,7.178c-0.284,0.282-0.284,0.74,0,1.024c0.142,0.142,0.328,0.212,0.513,0.212c0.186,0,0.372-0.07,0.513-0.212c2.19-2.192,3.397-5.105,3.397-8.202C31.844,12.879,30.636,9.966,28.445,7.775z'/><path fill='#010101' d='M31.007,5.212c-0.282-0.282-0.741-0.282-1.025,0c-0.283,0.283-0.283,0.743,0,1.025c2.603,2.603,4.037,6.063,4.037,9.741c0,3.677-1.434,7.136-4.035,9.74c-0.283,0.283-0.283,0.741,0,1.025c0.141,0.141,0.327,0.211,0.513,0.211c0.185,0,0.371-0.07,0.513-0.211c2.876-2.879,4.459-6.701,4.459-10.766C35.468,11.912,33.884,8.089,31.007,5.212z'/></g></svg>)rawsvg";

// Shared statistics
int requestCount = 0;
volatile float cpuUsage = 0;

void initWebServerTask()
{
  BaseType_t result = xTaskCreatePinnedToCore(
      webServerTask,
      "Web Server Task",
      WEBSERVER_TASK_STACK,
      NULL,
      WEBSERVER_TASK_PRIORITY,
      &webServerTaskHandle,
      0 // Run on core 0 (HTTP is not time-critical)
  );
  if (result != pdPASS)
    log_e("[WebServer] Task creation FAILED! Free heap: %u", ESP.getFreeHeap());
}

// Forward declarations for page handlers
void handleServiceWireguard();
void handleServiceTelegram();
void handleServiceWatchList();
void handleServiceNets();
void handleSystemBands();
void handleSystemDatabase();
void handleSystemLittlefs();
void handleSystemExtra();
void handleCaptivePortal();

void webServerTask(void *parameter) {
    // The global server was constructed at static-init time using WEB_SERVER_PORT.
    // Reconstruct it now with the NVS-loaded port. begin() has not been called yet,
    // so no socket is open and placement new is safe.
    server.~WebServer();
    new (&server) WebServer(webServerPort);
    static const char *COLLECT_HEADERS[] = {"Cookie"};   // for the session cookie, see sessionValid()
    server.collectHeaders(COLLECT_HEADERS, 1);
    addLogMessage("[WebServer Task] Listening on port " + String(webServerPort));
  registerRadioRoutes();
  registerPocsagRoutes();
  registerWifiRoutes();
  // Origin header on every response (added before auth, so 401 replies carry it too)
  server.addMiddleware([](WebServer &srv, Middleware::Callback next) -> bool {
    srv.sendHeader("X-Powered-By", ORIGIN_POWERED_BY);
    return next();
  });
#if HEAP_DEBUG
  // Heap after every web request (page built and sent), tagged with the URL
  server.addMiddleware([](WebServer &srv, Middleware::Callback next) -> bool {
    char where[64];
    snprintf(where, sizeof(where), "web %s", srv.uri().c_str());  // before next(): uri() is cleared afterwards
    bool handled = next();
    heapDebugMark(where);
    return handled;
  });
#endif
  // Global auth middleware - protects all routes when webEnabled is true
  server.addMiddleware([](WebServer &srv, Middleware::Callback next) -> bool {
    powerActivity();   // full CPU clock while someone uses the web interface
    {   // a page being loaded (not the 1 s polls of an open dashboard): the update check waits for quiet
      extern volatile unsigned long webLastPageMs;
      const String &u = srv.uri();
      if (!u.startsWith("/api/") && !u.startsWith("/js/")) webLastPageMs = timeMark(millis());
    }
    // Setup wizard on a brand-new hotspot (default callsign AND default web password): no login
    // needed, the default password is public anyway. Everything else stays protected.
    if (setupNeeded() && webUsername == WEB_USERNAME && webPassword == WEB_PASSWORD) {
      if (srv.uri() == "/" && !srv.hasArg("skip")) {          // straight to the wizard, before any login
        srv.sendHeader("Location", "/setup");
        srv.send(302, "text/plain", "Setup needed");
        return true;
      }
      if (srv.uri() == "/setup" || srv.uri().startsWith("/api/setup"))
        return next();
    }
    if (webEnabled && !sessionValid(srv)) {
      if (srv.uri() == "/api/login") return next();          // the login endpoint itself
      // Home-screen app files: browsers fetch the manifest without the login cookie, and the icons
      // are needed before login too. Nothing private in them (callsign only, also on the login page).
      {
        const String &u = srv.uri();
        if (u == "/manifest.json" || u == "/favicon.ico" || u == "/apple-touch-icon.png" ||
            u.startsWith("/pwa-icon-")) return next();
      }
      if (srv.uri().startsWith("/api/")) { srv.send(401, "text/plain", "Not logged in"); return true; }
      srv.send(200, "text/html", getLoginPageHTML());
      return true;
    }
    return next();
  });

  addLogMessage("[WebServer Task] Started");

  // Wait for any network connection (WiFi OR Ethernet)
  while (WiFi.status() != WL_CONNECTED && !ethConnected && !softAPActive)
  {
    vTaskDelay(1000 / portTICK_PERIOD_MS);
  }
  addLogMessage("[WebServer Task] Network available - starting server");
  // The routes below (about 300) each leave a few small objects on the heap: handler, URI copy, callback.
  // All are under the 128-byte PSRAM threshold (system_tls_psram.cpp), so together they took about 44 KB
  // of internal RAM, which left the Wi-Fi driver too little (pages hung, mesh on). They are only read
  // when a request comes in, so while they are made, small allocations go to PSRAM too.
  if (psramFound()) heap_caps_malloc_extmem_enable(16);


  server.on("/favicon.ico", []()
            {
              server.sendHeader("Cache-Control", "no-store");
              server.send(200, "image/svg+xml", FPSTR(FAVICON_SVG));
            });
  server.on("/apple-touch-icon.png", []() { serveTouchIconPNG(); });
  server.on("/pwa-icon-192.png", []() {
    server.sendHeader("Cache-Control", "max-age=86400");
    server.send_P(200, "image/png", (const char *)PWA_ICON_192_PNG, PWA_ICON_192_PNG_LEN);
  });
  server.on("/pwa-icon-512.png", []() {
    server.sendHeader("Cache-Control", "max-age=86400");
    server.send_P(200, "image/png", (const char *)PWA_ICON_512_PNG, PWA_ICON_512_PNG_LEN);
  });
  server.on("/pwa-icon-maskable-192.png", []() {   // Android home-screen icon (round mask, see the header)
    server.sendHeader("Cache-Control", "max-age=86400");
    server.send_P(200, "image/png", (const char *)PWA_ICON_MASKABLE_192_PNG, PWA_ICON_MASKABLE_192_PNG_LEN);
  });
  server.on("/manifest.json", []() {
    extern String userCallsign;
    extern String mdnsHostname;
    String json = "{";
    json += "\"id\":\"/\",";
    json += "\"name\":\"" + userCallsign + " MMDVM\",";
    json += "\"short_name\":\"" + userCallsign + "\",";
    json += "\"description\":\"ESP32 MMDVM hotspot dashboard\",";
    json += "\"start_url\":\"/\",";
    json += "\"scope\":\"/\",";
    json += "\"display\":\"standalone\",";
    json += "\"background_color\":\"#333333\",";
    json += "\"theme_color\":\"#333333\",";
    json += "\"icons\":[";
    json += "{\"src\":\"/apple-touch-icon.png\",\"sizes\":\"180x180\",\"type\":\"image/png\"},";
    json += "{\"src\":\"/pwa-icon-192.png\",\"sizes\":\"192x192\",\"type\":\"image/png\"},";
    json += "{\"src\":\"/pwa-icon-512.png\",\"sizes\":\"512x512\",\"type\":\"image/png\"},";
    json += "{\"src\":\"/pwa-icon-maskable-192.png\",\"sizes\":\"192x192\",\"type\":\"image/png\",\"purpose\":\"maskable\"}";
    json += "]}";
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json", json);
  });
  server.on("/", handleRoot);
  server.on("/live", handleLive);
  // Web player: the voice frames of the current call, decoded and played in the browser (voice_tap.h)
  server.on("/player", HTTP_GET, []() { requestCount++; sendPage(getPlayerPageHTML); });
  // The player's voice decoders (Codec 2 + IMBE) from LittleFS; not here (yet): 404, the player takes GitHub
  // and the hotspot fetches its own copy in the background (player_decoder.h)
  server.on("/player/voice.js", HTTP_GET, []() {
    if (playerDecoderServe()) return;
    playerDecoderRequest();
    server.sendHeader("Cache-Control", "no-store");
    server.send(404, "text/plain", "Decoder not on this hotspot yet");
  });
  server.on("/api/player/decoder", HTTP_POST, playerDecoderUploadDone, playerDecoderUpload);
  server.on("/api/player/decoder-status", HTTP_GET, playerDecoderStatus);
  server.on("/api/voice", HTTP_GET, []() {
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json", voiceTapJson((uint32_t)strtoul(server.arg("since").c_str(), nullptr, 10)));
  });
  // Live View map + script: cached by the browser for good, the page links them with ?v=<hash of
  // the content>, so a changed map/script gets a new URL. Idea from fernandofatech's CE fork.
  server.on("/js/worldmap.js", HTTP_GET, []() {
    server.sendHeader("Content-Encoding", "gzip");
    server.sendHeader("Cache-Control", "public, max-age=31536000, immutable");
    server.send_P(200, "application/javascript", (const char *)WORLDMAP_JS_GZ, WORLDMAP_JS_GZ_LEN);
  });
  server.on("/js/live.js", HTTP_GET, []() {
    server.sendHeader("Cache-Control", "public, max-age=31536000, immutable");
    server.send_P(200, "application/javascript", LIVE_JS, strlen_P(LIVE_JS));
  });
  server.on("/setup", HTTP_GET, []() { sendPage(getSetupPageHTML); });
  server.on("/mode-dmr", handleModeDmr);
  server.on("/mode-dstar", handleModeDstar);
  server.on("/mode-ysf", handleModeYsf);
  server.on("/mode-p25", handleModeP25);
  server.on("/system-lists", handleSystemLists);
  server.on("/mode-nxdn", handleModeNxdn);
  server.on("/mode-ysf2dmr", HTTP_GET, []() { requestCount++; sendPage(getModeYsf2DmrPageHTML); });
  server.on("/mode-dmr2ysf", HTTP_GET, []() { requestCount++; sendPage(getModeDmr2YsfPageHTML); });
  server.on("/mode-nxdn2dmr", HTTP_GET, []() { requestCount++; sendPage(getModeNxdn2DmrPageHTML); });
  server.on("/mode-dmr2nxdn", HTTP_GET, []() { requestCount++; sendPage(getModeDmr2NxdnPageHTML); });
  server.on("/mode-ysf2nxdn", HTTP_GET, []() { requestCount++; sendPage(getModeYsf2NxdnPageHTML); });
  server.on("/mode-nxdn2ysf", HTTP_GET, []() { requestCount++; sendPage(getModeNxdn2YsfPageHTML); });
  server.on("/mode-ysf2p25", HTTP_GET, []() { requestCount++; sendPage(getModeYsf2P25PageHTML); });
  server.on("/mode-p252ysf", HTTP_GET, []() { requestCount++; sendPage(getModeP252YsfPageHTML); });
  server.on("/mode-m17", handleModeM17);
  server.on("/mode-pocsag", handleModePocsag);
  server.on("/system-hotspot", handleSystemHotspot);
  server.on("/service-dapnet", handleServiceDapnet);
  server.on("/service-hampager", handleServiceHampager);
  server.on("/system-serialmonitor", handleSystemSerial);
  server.on("/system-status", handleSystemStatus);
  server.on("/system-info", handleSystemInfo);
  server.on("/license", handleSystemLicense);
#if BOARD_HAS_TFT
  // Live TFT image for the home page (RGB565 little-endian, 320x170), streamed from the PSRAM framebuffer
  server.on("/api/tft-framebuffer", HTTP_GET, []() {
    int w = 0, h = 0;
    const uint16_t *fb = tftFramebuffer(w, h);
    if (!fb) { server.send(503, "text/plain", "TFT not ready"); return; }
    server.sendHeader("Cache-Control", "no-store");
    server.send_P(200, "application/octet-stream", (const char *)fb, (size_t)w * h * 2);
  });
  // Backlight power / brightness (same API shape as /api/oled-power and /api/oled-brightness)
  static const char *TFT_LEVELS[] = {"full", "mid", "dim", "off"};
  auto tftStateJson = [](int step) {
    return String("{\"on\":") + (step != 3 ? "true" : "false") + ",\"level\":\"" + TFT_LEVELS[step] + "\"}";
  };
  server.on("/api/tft-power", HTTP_POST, [tftStateJson]() {
    bool on = tftGetBrightnessStep() == 3;            // toggle
    tftSetPower(on);
    addLogMessage(String("[TFT] Display turned ") + (on ? "ON" : "OFF") + " via web");
    server.send(200, "application/json", String("{\"on\":") + (on ? "true" : "false") + "}");
  });
  server.on("/api/tft-power", HTTP_GET, [tftStateJson]() {
    server.send(200, "application/json", tftStateJson(tftGetBrightnessStep()));
  });
  server.on("/api/tft-brightness", HTTP_POST, [tftStateJson]() {
    String level = server.arg("level");
    int step = level == "full" ? 0 : level == "mid" ? 1 : level == "dim" ? 2 : -1;
    if (step < 0) { server.send(400, "text/plain", "level must be dim|mid|full"); return; }
    tftSetBrightnessStep(step);
    server.send(200, "application/json", tftStateJson(step));
  });
  // Rotate the screen 180° (panel mounted the other way, e.g. the commercial 1.9" board), saved
  server.on("/api/tft-flip", HTTP_GET, []() {
    extern bool tftFlip;
    server.send(200, "application/json", String("{\"on\":") + (tftFlip ? "true" : "false") + "}");
  });
  server.on("/api/tft-flip", HTTP_POST, []() {
    extern bool tftFlip;
    extern void saveSettings();
    tftFlip = server.arg("on") == "1";
    saveSettings();
    server.send(200, "application/json", String("{\"on\":") + (tftFlip ? "true" : "false") + "}");
  });
  // Test input without an encoder: same events as encoder / buttons (left, right, push)
  server.on("/api/tft-input", HTTP_POST, []() {
    String key = server.arg("key");
    if (key != "left" && key != "right" && key != "push") { server.send(400, "text/plain", "key must be left|right|push"); return; }
    tftInputEvent(key.c_str());
    server.send(200, "text/plain", "OK");
  });
  // Screen timeout in minutes (0 = never), saved in the settings
  server.on("/api/tft-timeout", HTTP_GET, []() {
    extern uint8_t tftScreenTimeoutMin;
    server.send(200, "application/json", "{\"min\":" + String(tftScreenTimeoutMin) + "}");
  });
  server.on("/api/tft-timeout", HTTP_POST, []() {
    extern uint8_t tftScreenTimeoutMin;
    extern void saveSettings();
    int m = server.arg("min").toInt();
    if (m < 0 || m > 120) { server.send(400, "text/plain", "min must be 0-120"); return; }
    tftScreenTimeoutMin = (uint8_t)m;
    saveSettings();
    addLogMessage("[TFT] Screen timeout " + (m ? String(m) + " min" : String("off")));
    server.send(200, "application/json", "{\"min\":" + String(m) + "}");
  });
  server.on("/api/tft-brightness", HTTP_GET, [tftStateJson]() {
    server.send(200, "application/json", tftStateJson(tftGetBrightnessStep()));
  });
#endif
  // Today's DMR summary (calls, airtime, busiest talkgroups; reset at midnight) - system_activity.h
  server.on("/api/today", HTTP_GET, []() {
    server.send(200, "application/json", getDmrTodayJson());
  });
  // Power profile (CPU clock + Wi-Fi power save by activity), all boards - see system_power.h
  server.on("/api/power-mode", HTTP_GET, []() {
    server.send(200, "application/json", String("{\"mode\":\"") + powerModeName(powerMode) +
                "\",\"idle\":" + (powerIsIdle() ? "true" : "false") +
                ",\"cpu_mhz\":" + String(getCpuFrequencyMhz()) + "}");
  });
  server.on("/api/power-mode", HTTP_POST, []() {
    extern void saveSettings();
    String m = server.arg("mode");
    int mode = m == "performance" ? 0 : m == "saver" ? 2 : m == "balanced" ? 1 : -1;
    if (mode < 0) { server.send(400, "text/plain", "mode must be performance|balanced|saver"); return; }
    powerMode = (uint8_t)mode;
    saveSettings();
    addLogMessage(String("[Power] Profile: ") + powerModeName(powerMode) + " (web)");
    server.send(200, "application/json", String("{\"mode\":\"") + powerModeName(powerMode) + "\"}");
  });
  server.on("/api/origin", []() {   // unlisted: not linked from any page
    server.send(200, "application/json", getOriginJson());
  });
  // Login/logout for the session cookie - see getLoginPageHTML() and the auth middleware above
  server.on("/api/login", HTTP_POST, []() {
    String u = server.arg("user");
    String p = server.arg("pass");
    if (u != webUsername || p != webPassword) {
      addLogMessage("[WebServer] Login failed (" + u + ")");
      server.send(401, "text/plain", "Wrong username or password");
      return;
    }
    sessionToken = makeSessionToken();
    sessionCreatedMs = millis();
    server.sendHeader("Set-Cookie", "session=" + sessionToken + "; Path=/; HttpOnly; Max-Age=86400");
    server.send(200, "text/plain", "OK");
    addLogMessage("[WebServer] Login OK (" + u + ")");
  });
  server.on("/api/logout", HTTP_POST, []() {
    sessionToken = "";
    server.sendHeader("Set-Cookie", "session=; Path=/; HttpOnly; Max-Age=0");
    server.send(200, "text/plain", "OK");
  });
  server.on("/system-hardware", handleSystemHardware);
  server.on("/system-network", handleSystemNetwork);
  server.on("/system-modem", handleSystemModem);
  server.on("/system-wifi", handleSystemWifi);
  server.on("/service-mqtt", handleServiceMqtt);
  server.on("/service-telegram", handleServiceTelegram);
  server.on("/service-watchlist", handleServiceWatchList);
  server.on("/service-nets", handleServiceNets);
  server.on("/system-bands", handleSystemBands);
  server.on("/service-espnow", handleServiceEspnow);
  server.on("/service-wireguard", handleServiceWireguard);
  server.on("/system-sdcard", handleSystemSdcard);
  server.on("/system-database", handleSystemDatabase);
  server.on("/system-firmware", handleSystemFirmware);
  server.on("/api/firmware-check", HTTP_POST, []() {   // "Check now" on the Firmware page
    requestRemoteFirmwareCheck(true, 0, "Check now");
    server.send(200, "text/plain", "Firmware check started");
  });
  // Update banner on every page (navigation.h): show / pending / nothing. Starts a check when the last
  // result is older than 60 min, so a long open session still hears about a release.
  server.on("/api/fw-banner", HTTP_GET, []() {
    extern bool fwBannerEnabled;
    String j;
    if (!fwBannerEnabled) {
      j = "{\"show\":false}";
    } else {
      RemoteFirmwareInfo r = getRemoteFirmwareInfo();   // only reads: the check runs by itself (system_fwcheck.cpp)
      FwUpdateKind k = firmwareUpdateKind(r);
      if (k == FW_UPDATE_PENDING) j = "{\"pending\":true}";
      else if (k == FW_UPDATE_NONE) j = "{\"show\":false}";
      else j = "{\"show\":true,\"kind\":\"" + String(k == FW_UPDATE_NEWER ? "newer" : "rebuild") +
               "\",\"latest\":\"" + r.latestVersion + "\",\"key\":\"" + r.latestVersion + "|" + String((unsigned)r.otaSize) + "\"}";
    }
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json", j);
  });
  server.on("/api/fw-banner", HTTP_POST, []() {   // banner switch and check interval on the Firmware page
    extern bool fwBannerEnabled;
    extern uint8_t fwCheckHours;
    extern void saveSettings();
    String msg;
    if (server.hasArg("on")) {
      fwBannerEnabled = server.arg("on") == "1";
      msg = fwBannerEnabled ? "Update banner on" : "Update banner off";
    }
    if (server.hasArg("hours")) {
      int h = server.arg("hours").toInt();
      fwCheckHours = (h == 6 || h == 12 || h == 24) ? h : 0;
      msg = fwCheckHours ? "Automatic update check every " + String(fwCheckHours) + " h" : String("Automatic update check off");
    }
    saveSettings();
    server.send(200, "text/plain", msg);
  });
  // Optional usage report: the two switches on the Firmware page, and what it sends (system_telemetry.h)
  server.on("/api/telemetry", HTTP_GET, []() {
    String payload = telemetryPayload();
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json", String("{\"on\":") + (telemetryOn() ? "true" : "false") + ",\"map\":" +
                (telemetryOnMap() ? "true" : "false") + ",\"state\":\"" + telemetryState() + "\",\"report\":" +
                (payload.length() ? payload : String("null")) + "}");
  });
  server.on("/api/telemetry", HTTP_POST, []() {
    bool on = server.hasArg("on") ? server.arg("on") == "1" : telemetryOn();
    telemetrySet(on, server.hasArg("map") ? server.arg("map") == "1" : telemetryOnMap());
    server.send(200, "text/plain", !on ? "Usage report off, your record on the server is deleted"
                                       : telemetryOnMap() ? "Usage report on, your callsign shows on the map" : "Usage report on, anonymous");
  });
  server.on("/api/firmware-check/card", HTTP_GET, []() {   // the Firmware page fills in the check result in place
    RemoteFirmwareInfo r = getRemoteFirmwareInfo();
    server.sendHeader("X-Fw-Running", (r.running || !r.checked) ? "1" : "0");
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "text/html", getFirmwareRemoteBlockHTML());
  });
  server.on("/system-admin", handleSystemAdmin);
  server.on("/system-backup", handleSystemBackup);
  server.on("/system-extra", handleSystemExtra);
  server.on("/system-littlefs", handleSystemLittlefs);

  registerOtaRoutes();

  registerDmrSettingsRoutes();
  registerSetupRoutes();
  registerMqttSettingsRoutes();
  registerTelegramSettingsRoutes();
  registerWatchListRoutes();
  registerNetsRoutes();
  registerBandsRoutes();
  registerQuietRoutes();
  registerEspnowSettingsRoutes();
  registerWgSettingsRoutes();
  registerNetworkSettingsRoutes();
  registerHwSettingsRoutes();

  registerAdminRoutes();
  registerConfigRoutes();
  registerNvsRoutes();
  registerSnapshotRoutes();
  registerBootlogosRoutes();
  registerBootlogoMakerRoutes();    // Boot Screen Maker (System Extras; TFT version from fernandofatech's CE fork)
  registerBmApiRoutes();           // BrandMeister / TGIF Manager, static talkgroups (DMR page; from fernandofatech's CE fork)
  registerModeRoutes();            // multi-mode core + YSF (src/mmdvm/MODES.md)
  registerM17Routes();             // M17 (from fernandofatech's CE fork)
  registerListsRoutes();           // Server Lists page (downloaded lists, refresh)
  registerP25NxdnRoutes();         // P25 / NXDN reflectors (from fernandofatech's CE fork)
  registerYsf2DmrRoutes();         // C4FM > DMR cross mode (from fernandofatech's CE fork)
  registerDmr2YsfRoutes();         // DMR > YSF cross mode
  registerNxdn2DmrRoutes();        // NXDN > DMR cross mode
  registerDmr2NxdnRoutes();        // DMR > NXDN cross mode
  registerYsfNxdnRoutes();         // C4FM > NXDN and NXDN > YSF cross modes
  registerYsfP25Routes();          // C4FM > P25 and P25 > YSF cross modes
  registerDstarRoutes();           // D-Star reflectors (from fernandofatech's CE fork)

  // Captive portal detection endpoints (iOS, Android, Windows, Firefox).
  // When in AP mode these redirect the device's portal-check to the main page,
  // which triggers the automatic "Sign in to network" popup.
  server.on("/generate_204", handleCaptivePortal);
  server.on("/gen_204", handleCaptivePortal);
  server.on("/hotspot-detect.html", handleCaptivePortal);
  server.on("/library/test/success.html", handleCaptivePortal);
  server.on("/connecttest.txt", handleCaptivePortal);
  server.on("/ncsi.txt", handleCaptivePortal);
  server.on("/success.txt", handleCaptivePortal);
  server.on("/canonical.html", handleCaptivePortal);
  server.on("/redirect", handleCaptivePortal);

  server.onNotFound(handleNotFound);
  server.begin(webServerPort);
  telemetrySetup();
  if (psramFound()) heap_caps_malloc_extmem_enable(128);   // back to the normal threshold
  addLogMessage("[WebServer Task] Server started on port " + String(webServerPort));
  while (true)
  {
    server.handleClient();

    // Remote firmware check requested by the Firmware page (runs here, not in a separate task)
    processRemoteFirmwareCheck();
    // Optional usage report (off by default, Firmware page)
    processTelemetry();
    // Firmware download asked for from the device menu (TFT "Firmware update"), same reason
    processDeviceFirmwareUpdate();
    // Mesh coordinator chosen in the device menu: this task keeps and saves the choice
    processCoordinatorChoice();
    // Watch list: a message when somebody on it is heard
    processWatchList();
    // Net reminder: a message a few minutes before a net starts
    processNets();
    processQuietHours();
    // Downloaded lists: only when the radio is quiet and enough RAM is free (system_dirgate.h)
    dirGateTick();
    processBands();                // band conditions, every 3 hours when they are on
    // YSF reflector list / caller names (YSF mode), same reason
    processYsfDirectory();
    // FCS room names (YSF mode, FCS rooms), same reason
    processFcsDirectory();
    // M17 reflector list (M17 mode), same reason
    processM17Directory();
    // P25 / NXDN reflector lists, NXDN caller names, same reason
    processP25NxdnDirectories();
    processDstarDirectory();       // D-Star reflector list (D-Star mode)
    // DMR master list (DMR page server dropdown), same reason
    processDmrHostDirectory();
    // BrandMeister talkgroup names (call list, DMR page), same reason
    processTgDirectory();
    // BrandMeister / TGIF Manager requests from the screen (HTTPS needs this task's stack), same reason
    processBmApi();
    // XLX reflector list (DMR network XLX), same reason
    processXlxDirectory();
    // Web player's voice decoder into LittleFS, asked for by the player, same reason
    processPlayerDecoder();

    // Process captive portal DNS queries while AP is active
    if (softAPActive)
      dnsServer.processNextRequest();

    // Process SD card downloads if requested
    performCSVDownload();
    performSQLiteDownload();
    performBootlogosInstall();

    vTaskDelay(10 / portTICK_PERIOD_MS);
  }
}

namespace htmlstream {
bool active = false;
String buf;
void flush()
{
  if (buf.length()) server.sendContent(buf);
  buf = "";               // keeps its 4 KB block for the next piece
}
}

void sendPage(String (*fn)(), const char *type)
{
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, type, "");
  htmlstream::buf.reserve(4200);
  htmlstream::active = true;
  String rest = fn();     // the page streams itself through HtmlOut
  htmlstream::active = false;
  htmlstream::flush();
  if (rest.length()) server.sendContent(rest);   // a builder that still returned a plain String
  server.sendContent("");                        // end of the chunked reply
  htmlstream::buf = String();                    // give the block back between requests
}

void handleRoot()
{
  // Not set up yet (default callsign): go to the setup wizard. "/?skip" shows the home page anyway.
  if (setupNeeded() && !server.hasArg("skip")) {
    server.sendHeader("Location", "/setup");
    server.send(302, "text/plain", "Setup needed");
    return;
  }
  requestCount++;
  sendPage([]() { return getMainPageHTML(requestCount, cpuUsage, ESP.getHeapSize()); });
  //Serial.println("[WebServer] Root page served");
  addLogMessage("[WebServer] Root page served");
}

// Did this request come in on the setup AP? With the AP and the home network up at the same time the
// address the client connected to tells them apart.
static bool requestOverSetupAp()
{
  return softAPActive && server.client().localIP() == WiFi.softAPIP();
}

void handleNotFound()
{
  // Asked over the setup AP: everything unknown goes to the main page (captive portal). Over the home
  // network it is a plain 404, also while "Set up with phone" keeps the AP up next to it.
  if (requestOverSetupAp()) {
    handleCaptivePortal();
    return;
  }
  server.send(404, "text/plain", "404: Not Found");
}

void handleCaptivePortal()
{
  // One of the phone check addresses opened over the home network: the AP address is not reachable
  // there (and is 0.0.0.0 without the AP), stay on this host
  if (!requestOverSetupAp()) {
    server.sendHeader("Location", "/", true);
    server.send(302, "text/plain", "");
    return;
  }
  String apIp = WiFi.softAPIP().toString();
  // On the setup AP (fallback after every saved network failed, or "Set up with phone") a hotspot that
  // is set up already is there for Wi-Fi (e.g. the phone's own hotspot on the road): open the Wi-Fi page
  // (after the login). A new hotspot gets "/", which is the setup wizard.
  const char *path = setupNeeded() ? "/" : "/system-wifi";
  server.sendHeader("Location", "http://" + apIp + path, true);
  server.send(302, "text/plain", "");
}

void handleLive()
{
  requestCount++;
  sendPage(getLivePageHTML);
}

void handleModeDmr()
{
  requestCount++;
  sendPage(getModeDmrPageHTML);
}

void handleModeDstar()
{
  requestCount++;
  sendPage(getModeDstarPageHTML);
}

void handleModeM17()
{
  requestCount++;
  sendPage(getModeM17PageHTML);
}

void handleModeYsf()
{
  requestCount++;
  sendPage(getModeYsfPageHTML);
}

void handleModeP25()
{
  requestCount++;
  sendPage(getModeP25PageHTML);
}

void handleSystemLists()
{
  requestCount++;
  sendPage(getSystemListsPageHTML);
}

void handleModeNxdn()
{
  requestCount++;
  sendPage(getModeNxdnPageHTML);
}

void handleModePocsag()
{
  requestCount++;
  sendPage(getModePocsagPageHTML);
}

void handleServiceDapnet()
{
  requestCount++;
  sendPage(getServiceDapnetPageHTML);
}

void handleServiceHampager()
{
  requestCount++;
  sendPage(getServiceHampagerPageHTML);
}

void handleSystemSerial()
{
  requestCount++;
  sendPage(getSystemSerialPageHTML);
}

void handleSystemStatus()
{
  requestCount++;
  sendPage(getSystemStatusPageHTML);
}

void handleSystemInfo()
{
  requestCount++;
  sendPage(getSystemInfoPageHTML);
}

void handleSystemLicense()
{
  requestCount++;
  sendPage(getSystemLicensePageHTML);
}

void handleSystemHardware()
{
  requestCount++;
  sendPage(getSystemHardwarePageHTML);
}

void handleSystemNetwork()
{
  requestCount++;
  sendPage(getSystemNetworkPageHTML);
}

void handleSystemHotspot()
{
  requestCount++;
  sendPage(getSystemHotspotPageHTML);
}

void handleSystemModem()
{
  requestCount++;
  sendPage(getSystemModemPageHTML);
}

void handleSystemWifi()
{
  requestCount++;
  sendPage(getSystemWifiPageHTML);
}

void handleServiceMqtt()
{
  requestCount++;
  sendPage(getServiceMqttPageHTML);
}

void handleServiceTelegram()
{
  requestCount++;
  sendPage(getServiceTelegramPageHTML);
}

void handleServiceWatchList()
{
  requestCount++;
  sendPage(getServiceWatchListPageHTML);
}

void handleServiceNets()
{
  requestCount++;
  sendPage(getServiceNetsPageHTML);
}

void handleSystemBands()
{
  requestCount++;
  sendPage(getSystemBandsPageHTML);
}

void handleServiceEspnow()
{
  requestCount++;
  sendPage(getServiceEspnowPageHTML);
}

void handleServiceWireguard()
{
  requestCount++;
  sendPage(getServiceWireguardPageHTML);
}

void handleSystemSdcard()
{
  requestCount++;
  sendPage(getSystemSdcardPageHTML);
}

void handleSystemDatabase()
{
  requestCount++;
  sendPage(getSystemDatabasePageHTML);
}

void handleSystemFirmware()
{
  requestCount++;
  sendPage(getSystemFirmwarePageHTML);
}

void handleSystemAdmin()
{
  requestCount++;
  sendPage(getSystemAdminPageHTML);
}

void handleSystemBackup()
{
  requestCount++;
  sendPage(getSystemBackupPageHTML);
}

void handleSystemExtra()
{
  requestCount++;
  sendPage(getSystemExtraPageHTML);
}

void handleSystemLittlefs()
{
  requestCount++;
  sendPage(getSystemLittlefsPageHTML);
}
