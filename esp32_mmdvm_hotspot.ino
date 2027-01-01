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
 * ============================================================================
 * ESP32 RTOS MMDVM - Multi-Mode Digital Voice Modem
 * ============================================================================
 *
 * FreeRTOS-based hotspot for digital voice and paging:
 *   Modes:        DMR, D-Star, YSF / C4FM, M17, P25, NXDN (one at a time)
 *   Paging:       POCSAG, next to the voice mode
 *   Cross modes:  C4FM > DMR / NXDN / P25, NXDN > DMR / YSF, P25 > YSF, DMR > YSF / NXDN
 *
 * ARCHITECTURE:
 *   • Tasks with their own timing and priority; DMR and POCSAG have their own, the mode core
 *     runs the other modes and the cross modes, and switches between them without a reboot
 *     (src/mmdvm/MODES.md)
 *   • Web-based configuration and monitoring interface
 *   • Dual network support: WiFi and Ethernet
 *   • OLED or TFT display (TFT with a knob menu), logging and SD card support
 *
 * PROJECT STRUCTURE (src/):
 *   system/     System components (WiFi, Ethernet, web server, logging, OLED, SD card, lists)
 *   mmdvm/      Digital voice and paging modes
 *   services/   MQTT, Telegram, WireGuard, UniversalMesh
 *   display/    TFT display and knob menu
 *   web/        Web interface pages and handlers
 *   boards/     Pins and features of each board
 *   include/    Configuration headers (in the project root)
 *
 * ============================================================================
 *
 * TASKS (started in setup(), most of them only when switched on or present on the board):
 *
 * System:
 *   Logger (initLogger), serial commands and Improv (initImprovTask), LED (initLedTask)
 *   OLED (initOledTask) or TFT (initTftTask)
 *   WiFi (initWiFiTask), Ethernet (initEthTask), NTP (initNtpTask), Arduino OTA (initArduinoOtaTask)
 *   Web server (initWebServerTask), SD card (initSdCardTask)
 *   Sensor (initSensorTask, not used now)
 *
 * Services:
 *   MQTT (initMqttTask), Telegram (initTelegramTask), WireGuard (initWireguardTask)
 *   UniversalMesh (initEspNow)
 *
 * Radio:
 *   Modem (initModemTask)
 *   DMR (initDmrTask) and the DMR name lookup (initDmrLookupTask)
 *   Mode core (initModeCore): YSF, D-Star, M17, P25, NXDN and the cross modes
 *   POCSAG (initPocsagTask) and DAPNET (initDapnetTask)
 */

// Configuration
#include "include/config.h"
#include <Preferences.h>
#include <nvs_flash.h>
#include <LittleFS.h>

// System modules
#include "src/system/system_wifi.h"
#include "src/system/system_power.h"
#include "src/system/system_tls_psram.h"
#include "src/system/system_fwupdate.h"      // fwBootUpdate()
#include "src/system/system_eth.h"
#include "src/system/system_webserver.h"
#include "src/system/system_oled.h"
#include "src/system/system_led.h"
#include "src/system/system_sensor.h"
#include "src/system/system_sdcard.h"
#include "src/system/system_logger.h"
#include "src/system/system_ntp.h"
#include "src/services/service_mqtt.h"
#include "src/services/service_telegram.h"
#include "src/system/system_firmware.h"
#include "src/system/system_modem.h"
#include "src/system/system_arduinoota.h"
#include "src/services/service_wireguard.h"
#include "src/services/system_espnow.h"
#include "src/system/system_origin.h"
#include "src/system/system_improv.h"
#include "src/system/system_heapdebug.h"
#include "src/system/system_watchlist.h"
#include "src/system/system_nets.h"
#include "src/system/system_quiet.h"
#include "src/system/system_bands.h"
#include "src/system/system_dmrfavs.h"   // DMR favourite talkgroups
#include <esp_heap_caps.h>
#if BOARD_HAS_TFT
#include "src/display/tft_display.h"
#endif

// MMDVM Protocol modules
#include "src/mmdvm/mmdvm_dmr.h"
#include "src/mmdvm/mmdvm_dstar.h"
#include "src/mmdvm/mmdvm_ysf.h"
#include "src/mmdvm/mmdvm_mode.h"
#include "src/mmdvm/mmdvm_p25.h"
#include "src/mmdvm/mmdvm_nxdn.h"
#include "src/mmdvm/mmdvm_pocsag.h"
#include "src/mmdvm/mmdvm_dapnet.h"

// Preferences for persistent storage
Preferences preferences;

// Runtime settings (loaded from NVS or defaults from config.h)
bool modeDmrEnabled = DEFAULT_MODE_DMR;
bool modeDstarEnabled = DEFAULT_MODE_DSTAR;
bool modeYsfEnabled = DEFAULT_MODE_YSF;
bool modeP25Enabled = DEFAULT_MODE_P25;
bool modeNxdnEnabled = DEFAULT_MODE_NXDN;
bool modeM17Enabled = DEFAULT_MODE_M17;
bool modePocsagEnabled = DEFAULT_MODE_POCSAG;
bool dapnetEnabled     = DAPNET_ENABLED;

// CW ID Settings (loaded from NVS or defaults from config.h)
bool cwidEnabled = CWID_ENABLED;
uint8_t cwidIntervalMin = CWID_INTERVAL_MIN;
bool cwidAtBoot = CWID_AT_BOOT;
uint8_t tftScreenTimeoutMin = 0;   // TFT boards: backlight off after N minutes without activity, 0 = never
int encoderAPin = MMDVM_ENC_A_PIN; // rotary encoder, from the board profile (commercial TFT board: A = GPIO 2, B = GPIO 1), -1 = none
int encoderBPin = MMDVM_ENC_B_PIN;
bool tftFlip = BOARD.tftFlipDefault; // TFT boards: screen rotated 180° (fresh-NVS default from the board profile; commercial 1.9" board: panel mounted the other way)
uint8_t tftBrightness = 0;         // TFT boards: backlight step at start, 0 = full, 1 = mid, 2 = dim (never off)
bool tftBigCall = false;           // TFT boards: call screen in big text instead of the map (menu "Call screen")
bool tftMenuWheel = true;          // TFT boards: menu as a wheel of icons, false = a simple list (menu "Menu style")
bool tftBatterySaver = true;       // TFT boards: on battery, "full" brightness becomes "mid" (fernandofatech's CE fork)
// powerMode (0 performance, 1 balanced, 2 saver) is defined in system_power.cpp

// DAPNET / POCSAG Network Settings (loaded from NVS or defaults from config.h)
uint32_t pocsagFrequency = POCSAG_FREQUENCY;
String dapnetServer      = DAPNET_SERVER;
uint16_t dapnetPort      = DAPNET_PORT;
String dapnetNodeCs      = DAPNET_NODE_CS;
String dapnetAuthKey     = DAPNET_AUTH_KEY;
uint32_t dapnetRic       = 0; // 0 = use userDmrId at runtime
String pocsagWhitelist   = POCSAG_WHITELIST;
String pocsagBlacklist   = POCSAG_BLACKLIST;
bool pocsagChinesePager  = POCSAG_CHINESE_PAGER;   // YD/T 1053 encoding for Chinese pagers
String hampagerUser      = HAMPAGER_USER;
String hampagerPassword  = HAMPAGER_PASSWORD;
String hampagerTxGroup   = HAMPAGER_TXG;
String userCallsign = DMR_CALLSIGN;
uint32_t userDmrId = DMR_ID;
uint8_t userDmrSsid = DMR_SSID;

// DMR Network Settings (loaded from NVS or defaults from config.h)
uint32_t dmrRxFreq = DMR_RX_FREQ;
uint32_t dmrTxFreq = DMR_TX_FREQ;
uint8_t dmrColorCode = DMR_COLOR_CODE;
uint8_t dmrRfPower = DMR_RF_POWER;

// DMR Server Settings (loaded from NVS or defaults from config.h)
String dmrServer = DMR_SERVER;
String dmrServer2 = DMR_SERVER2;     // backup server on the same network, "" = none
uint16_t dmrPort = DMR_PORT;
uint16_t dmrLocalPort = DMR_LOCAL_PORT;
String dmrPassword = DMR_PASSWORD;
uint16_t dmrHistorySize = DMR_HISTORY_SIZE;
uint16_t dmrActivityTimeout = DMR_ACTIVITY_TIMEOUT;
uint16_t dmrUserCacheSize = DMR_USER_CACHE_SIZE;
uint16_t dmrCallsignCacheSize = DMR_CALLSIGN_CACHE_SIZE;
uint16_t dmrApiTimeout = DMR_API_TIMEOUT;

// Hotspot Settings (loaded from NVS or defaults from config.h)
String hotspotCallsign = HOTSPOT_CALLSIGN;
String hotspotSuffix = HOTSPOT_SUFFIX;
String hotspotLatitude = HOTSPOT_LATITUDE;
String hotspotLongitude = HOTSPOT_LONGITUDE;
int hotspotHeight = HOTSPOT_HEIGHT;
String hotspotLocation = HOTSPOT_LOCATION;
String hotspotDescription = HOTSPOT_DESCRIPTION;
String hotspotUrl = HOTSPOT_URL;

// DMR API Settings (loaded from NVS or defaults from config.h)
String dmrApiUrl = DMR_API_URL;
String qrzLookupUrl = QRZ_LOOKUP_URL;

// WiFi Station Settings - 6 slots (loaded from NVS or defaults from config.h)
#define WIFI_SLOT_COUNT 6
String wifiSlotLabel[WIFI_SLOT_COUNT] = {WIFI_SLOT_LABEL, WIFI_SLOT1_LABEL, WIFI_SLOT2_LABEL, WIFI_SLOT3_LABEL, WIFI_SLOT4_LABEL, WIFI_SLOT5_LABEL};
String wifiSlotSsid[WIFI_SLOT_COUNT] = {WIFI_SSID, WIFI_SSID1, WIFI_SSID2, WIFI_SSID3, WIFI_SSID4, WIFI_SSID5};
String wifiSlotPass[WIFI_SLOT_COUNT] = {WIFI_PASSWORD, WIFI_PASSWORD1, WIFI_PASSWORD2, WIFI_PASSWORD3, WIFI_PASSWORD4, WIFI_PASSWORD5};
// Backward-compatible aliases for slot 0 (used by webserver export/import)
String &wifiSsid = wifiSlotSsid[0];
String &wifiPassword = wifiSlotPass[0];

// WiFi AP Settings (loaded from NVS or defaults from config.h)
String wifiApSsid = WIFI_AP_SSID;
String wifiApPassword = WIFI_AP_PASSWORD;
uint8_t wifiApChannel = WIFI_AP_CHANNEL;
uint8_t wifiMaxRetries = WIFI_MAX_RETRIES;

// Ethernet Settings (loaded from NVS or defaults from config.h)
bool ethEnabled = ETH_ENABLED;
bool ethDebug = ETH_DEBUG;

// DNS Settings (loaded from NVS or defaults from config.h)
bool dnsFallbackEnabled = DNS_FALLBACK_ENABLED;
String dnsFallbackIp = DNS_FALLBACK_IP;

// mDNS Settings (loaded from NVS or defaults from config.h)
bool mdnsEnabled = ENABLE_MDNS;
String mdnsHostname = MDNS_HOSTNAME;

// NTP Settings (loaded from NVS or defaults from config.h)
bool ntpEnabled = NTP_ENABLED;
String ntpServer = NTP_SERVER;
int32_t ntpGmtOffsetSec = NTP_GMT_OFFSET_SEC;
int32_t ntpDaylightOffsetSec = NTP_DAYLIGHT_OFFSET_SEC;
String ntpTimezone = NTP_TIMEZONE;   // POSIX TZ rule, "" = use the offsets
uint32_t ntpSyncIntervalMs = NTP_SYNC_INTERVAL_MS;

// MQTT Settings (loaded from NVS or defaults from config.h)
bool mqttEnabled = MQTT_ENABLED;
String mqttBroker = MQTT_BROKER;
uint16_t mqttPort = MQTT_PORT;
String mqttUser = MQTT_USER;
String mqttPassword = MQTT_PASSWORD;
String mqttStatusTopic = MQTT_STATUS_TOPIC;
String mqttLogsTopic = MQTT_LOGS_TOPIC;
String mqttHardwareTopic = MQTT_HARDWARE_TOPIC;
String mqttLoggerTaskTopic = MQTT_LOGGER_TASK_TOPIC;
String mqttOledTaskTopic = MQTT_OLED_TASK_TOPIC;
String mqttLedTaskTopic = MQTT_LED_TASK_TOPIC;
String mqttWifiTaskTopic = MQTT_WIFI_TASK_TOPIC;
String mqttEthTaskTopic = MQTT_ETH_TASK_TOPIC;
String mqttArduinoOtaTaskTopic = MQTT_ARDUINO_OTA_TASK_TOPIC;
String mqttNtpTaskTopic = MQTT_NTP_TASK_TOPIC;
String mqttMqttClientTaskTopic = MQTT_MQTT_CLIENT_TASK_TOPIC;
String mqttWebServerTaskTopic = MQTT_WEB_SERVER_TASK_TOPIC;
String mqttSdCardTaskTopic = MQTT_SD_CARD_TASK_TOPIC;
String mqttSensorTaskTopic = MQTT_SENSOR_TASK_TOPIC;

String mqttModemTaskTopic = MQTT_MODEM_TASK_TOPIC;
String mqttDmrTaskTopic = MQTT_DMR_TASK_TOPIC;
String mqttDstarTaskTopic = MQTT_DSTAR_TASK_TOPIC;
String mqttYsfTaskTopic = MQTT_YSF_TASK_TOPIC;
String mqttP25TaskTopic = MQTT_P25_TASK_TOPIC;
String mqttNxdnTaskTopic = MQTT_NXDN_TASK_TOPIC;
String mqttPocsagTaskTopic = MQTT_POCSAG_TASK_TOPIC;
String mqttDapnetTaskTopic = MQTT_DAPNET_TASK_TOPIC;

String mqttSubscribeTopic = MQTT_SUBSCRIBE_TOPIC;
uint16_t mqttSendHardwareInfo = MQTT_SEND_HARDWARE_INFO;
bool mqttHardwareInfoLog = MQTT_HARDWARE_INFO_LOG;
String mqttCommandToken = MQTT_CMD_TOKEN;

// Telegram Settings (loaded from NVS or defaults from config.h)
bool telegramEnabled = TELEGRAM_ENABLED;
String telegramBotToken = TELEGRAM_BOT_TOKEN;
String telegramChatId = TELEGRAM_CHAT_ID;
bool telegramRicForwardEnabled = TELEGRAM_RIC_FORWARD_ENABLED;
bool telegram112Forward = TELEGRAM_112_FORWARD;   // UniversalMesh 112 to Telegram
bool mqtt112Forward = MQTT_112_FORWARD;           // UniversalMesh 112 on MQTT
String telegramRicList = TELEGRAM_RIC_LIST;
uint16_t telegramRicCooldown = TELEGRAM_RIC_COOLDOWN;

// WireGuard VPN Settings (loaded from NVS or defaults from config.h)
bool wgEnabled = WG_ENABLED;
String wgLocalIp = WG_LOCAL_IP;
String wgPrivateKey = WG_PRIVATE_KEY;
String wgPublicKey = WG_PUBLIC_KEY;
String wgEndpoint = WG_ENDPOINT;
uint16_t wgEndpointPort = WG_ENDPOINT_PORT;
String wgDns = WG_DNS;
String wgAllowedIps = WG_ALLOWED_IPS;
String mqttWgTaskTopic = MQTT_WG_TASK_TOPIC;

// Web Server Settings (loaded from NVS or defaults from config.h)
bool webEnabled = WEB_ENABLED;
uint16_t webServerPort = WEB_SERVER_PORT;
String webUsername = WEB_USERNAME;
String webPassword = WEB_PASSWORD;

// Hardware Settings (LED, Button, OLED) - loaded from NVS or config.h
int ledPin = LED_PIN;
int buttonPin = BUTTON_PIN;

// OLED Settings (loaded from NVS or config.h)
bool oledEnabled = OLED_ENABLED;
bool oledSh1106 = false;   // false = SSD1306 (default), true = SH1106 - some generic/clone modules
                           // ACK the same I2C address but use a different, incompatible controller
int i2cSdaPin = I2C_SDA_PIN;
int i2cSclPin = I2C_SCL_PIN;
int oledI2cAddress = OLED_I2C_ADDRESS;
int oledWidth = OLED_WIDTH;
int oledHeight = OLED_HEIGHT;

// SD Card Settings (loaded from NVS or config.h)
bool sdcardEnabled = SDCARD_ENABLED;
int spiMisoPin = SPI_MISO_PIN;
int spiMosiPin = SPI_MOSI_PIN;
int spiSclkPin = SPI_SCLK_PIN;
int sdCsPin = SD_CS_PIN;

// Ethernet SPI Settings (loaded from NVS or config.h)
int ethMisoPin = ETH_MISO_PIN;
int ethMosiPin = ETH_MOSI_PIN;
int ethSclkPin = ETH_SCLK_PIN;
int ethCsPin = ETH_CS_PIN;
int ethIntPin = ETH_INT_PIN;
int ethRstPin = ETH_RST_PIN;
int ethAddr = ETH_ADDR;
int ethConnectTimeout = ETH_CONNECT_TIMEOUT;

// MMDVM Serial Pin Settings (loaded from NVS or config.h)
int mmdvmRxPin = MMDVM_RX_PIN;
int mmdvmTxPin = MMDVM_TX_PIN;
int mmdvmBootPin = MMDVM_BOOT_PIN;
int mmdvmResetPin = MMDVM_RESET_PIN;
int mmdvmWakeupPin = MMDVM_WAKEUP_PIN;
int mmdvmBaudrate = MMDVM_SERIAL_BAUD;
bool mmdvmDebug = MMDVM_DEBUG;
int32_t mmdvmRxOffset = MMDVM_RX_FREQ_OFFSET;  // Hz, added to the RX frequency sent to the modem
int32_t mmdvmTxOffset = MMDVM_TX_FREQ_OFFSET;  // Hz, added to the TX frequency sent to the modem

// MMDVM RF Calibration Settings (loaded from NVS or config.h)
int mmdvmTxDelay = MMDVM_TX_DELAY;
int mmdvmRxLevel = MMDVM_RX_LEVEL;
int mmdvmTxLevel = MMDVM_TX_LEVEL;

// ArduinoOTA Settings (loaded from NVS or config.h)
bool arduinoOtaEnabled = ARDUINO_OTA_ENABLED;
String arduinoOtaPassword = ARDUINO_OTA_PASSWORD;
int arduinoOtaPort = ARDUINO_OTA_PORT;

// Firmware update banner on every web page (Firmware page switch; NVS "fw_banner")
bool fwBannerEnabled = true;
uint8_t fwCheckHours = 24;   // automatic update check (banner on): every 6, 12 or 24 h, 0 = off (NVS "fw_chk_h")

// DMR/POCSAG Server Mode
bool dmrServerEspNow    = DMR_SERVER_ESPNOW;    // true = receive DMR frames via ESP-NOW instead of BrandMeister
bool pocsagServerEspNow = POCSAG_SERVER_ESPNOW; // true = receive POCSAG pages via ESP-NOW instead of DAPNET

// ESP-NOW Settings (loaded from NVS or config.h)
bool espnowSenderEnabled   = ESPNOW_SENDER;
String espnowReceiverMac   = ESPNOW_RECEIVER_MAC_STR;
bool espnowDebug           = ESPNOW_DEBUG;
bool espnowDmrEnabled      = ESPNOW_DMR;
bool espnowPocsagEnabled   = ESPNOW_POCSAG;
uint8_t espnowDmrHops      = ESPNOW_DMR_HOPS;
String espnowCoordinator   = "";                  // "" = automatic, else "<MAC> <name>" of the chosen coordinator
String meshHomeName, meshHomeSalt, meshHomeKey;           // UniversalMesh Home channel (encrypted), no name = off
bool meshHomeNotice        = true;              // its messages on the screen
bool meshCh1Notice         = MESH_CH1_NOTICE;   // UniversalMesh Ch 1 messages on the screen (112 always)

// Helper: get string from NVS, but treat empty strings as "not set" and return the default
String getStringNonEmpty(const char *key, const char *defaultVal)
{
  String val = preferences.getString(key, defaultVal);
  return val.isEmpty() ? String(defaultVal) : val;
}

/*
 * Load settings from NVS, or use defaults from config.h if not present
 */
// "Clean start" (Admin page): the web handler sets this marker in RTC memory (kept over a software
// restart, not over a power cut) and restarts. At the very start of the next boot, before WiFi or any
// setting uses NVS, the complete NVS partition is erased: our settings, WiFi data and namespaces left
// by other firmware (e.g. the commercial board). Then the hotspot starts with defaults (AP mode).
RTC_NOINIT_ATTR uint32_t nvsCleanStartMarker;
extern const uint32_t NVS_CLEAN_START_MAGIC = 0x4E565345;   // "NVSE"; extern: also used by the web handler

static void nvsCleanStartIfRequested() {
  if (nvsCleanStartMarker != NVS_CLEAN_START_MAGIC) return;
  nvsCleanStartMarker = 0;
  esp_err_t e1 = nvs_flash_erase();
  esp_err_t e2 = nvs_flash_init();
  addLogMessage(String("[Settings] Clean start: complete settings memory (NVS) erased") +
                ((e1 == ESP_OK && e2 == ESP_OK) ? "" : " - ERROR " + String((int)e1) + "/" + String((int)e2)));
}

void loadSettings()
{
  preferences.begin("mmdvm", false); // Read-write mode

  // Check if settings have been saved before
  bool settingsExist = preferences.getBool("initialized", false);

  if (settingsExist)
  {
    // Load from NVS
    modeDmrEnabled = preferences.getBool("mode_dmr", DEFAULT_MODE_DMR);
    modeDstarEnabled = preferences.getBool("mode_dstar", DEFAULT_MODE_DSTAR);
    modeYsfEnabled = preferences.getBool("mode_ysf", DEFAULT_MODE_YSF);
    modeP25Enabled = preferences.getBool("mode_p25", DEFAULT_MODE_P25);
    modeNxdnEnabled = preferences.getBool("mode_nxdn", DEFAULT_MODE_NXDN);
    modeM17Enabled = preferences.getBool("mode_m17", DEFAULT_MODE_M17);
    modePocsagEnabled = preferences.getBool("mode_pocsag", DEFAULT_MODE_POCSAG);
    dapnetEnabled     = preferences.getBool("dapnet_en",   DAPNET_ENABLED);
    cwidEnabled     = preferences.getBool("cwid_en",     CWID_ENABLED);
    cwidIntervalMin = preferences.getUChar("cwid_int",   CWID_INTERVAL_MIN);
    cwidAtBoot      = preferences.getBool("cwid_boot",   CWID_AT_BOOT);
    tftScreenTimeoutMin = preferences.getUChar("tft_timeout", 0);
    tftFlip = preferences.getBool("tft_flip", BOARD.tftFlipDefault);
    tftBrightness = min<uint8_t>(preferences.getUChar("tft_bright", 0), 2);
    tftBatterySaver = preferences.getBool("tft_batsave", true);
    tftBigCall = preferences.getBool("tft_bigcall", false);
    tftMenuWheel = preferences.getBool("tft_menuwheel", true);
    powerMode = preferences.getUChar("pwr_mode", 0);
    encoderAPin = preferences.getInt("enc_a", BOARD.encoderAPin);
    encoderBPin = preferences.getInt("enc_b", BOARD.encoderBPin);
    // Encoder pins are board-bound: "-1 = no knob" only counts for the board it was chosen on.
    // enc_board stores that board id (saved together with enc_a/enc_b). A stale value left by a
    // previous board's firmware - or the old enc_chk flag, which every save set - falls back to
    // this build's board profile instead of disabling the knob forever.
    String encBoard = preferences.getString("enc_board", "");
    if (encoderAPin < 0 && encBoard != BOARD.id) {
      encoderAPin = BOARD.encoderAPin;
      encoderBPin = BOARD.encoderBPin;
    }
    pocsagFrequency = preferences.getUInt("pocsag_freq", POCSAG_FREQUENCY);
    pocsagServerEspNow = preferences.getBool("pocsag_espnow", POCSAG_SERVER_ESPNOW);
    dapnetServer    = getStringNonEmpty("dapnet_server", DAPNET_SERVER);
    dapnetPort      = preferences.getUShort("dapnet_port", DAPNET_PORT);
    dapnetNodeCs    = preferences.getString("dapnet_cs", DAPNET_NODE_CS);
    dapnetAuthKey   = preferences.getString("dapnet_key", DAPNET_AUTH_KEY);
    dapnetRic       = preferences.getUInt("dapnet_ric", 0);
    pocsagWhitelist = preferences.getString("pocsag_wlist", POCSAG_WHITELIST);
    pocsagBlacklist = preferences.getString("pocsag_blist", POCSAG_BLACKLIST);
    pocsagChinesePager = preferences.getBool("pocsag_cn", POCSAG_CHINESE_PAGER);
    hampagerUser     = preferences.getString("hp_user", HAMPAGER_USER);
    hampagerPassword = preferences.getString("hp_pass", HAMPAGER_PASSWORD);
    hampagerTxGroup  = preferences.getString("hp_txg",  HAMPAGER_TXG);
    userCallsign = getStringNonEmpty("callsign", DMR_CALLSIGN);
    userDmrId = preferences.getUInt("dmr_id", DMR_ID);
    userDmrSsid = preferences.getUChar("dmr_ssid", DMR_SSID);
    dmrRxFreq = preferences.getUInt("dmr_rx_freq", DMR_RX_FREQ);
    dmrTxFreq = preferences.getUInt("dmr_tx_freq", DMR_TX_FREQ);
    dmrColorCode = preferences.getUChar("dmr_color_code", DMR_COLOR_CODE);
    dmrRfPower = preferences.getUChar("dmr_rf_power", DMR_RF_POWER);

    // DMR Server Settings
    dmrServerEspNow = preferences.getBool("dmr_srv_espnow", DMR_SERVER_ESPNOW);
    dmrServer = getStringNonEmpty("dmr_server", DMR_SERVER);
    dmrServer2 = preferences.getString("dmr_srv2", DMR_SERVER2);
    dmrPort = preferences.getUShort("dmr_port", DMR_PORT);
    dmrLocalPort = preferences.getUShort("dmr_lport", DMR_LOCAL_PORT);
    dmrPassword = getStringNonEmpty("dmr_pass", DMR_PASSWORD);
    dmrSingleTg = preferences.getBool("dmr_single", false);
    // "dmr_ta_on", not the old "dmr_ta" (default on in the first beta): everybody starts with it off,
    // as MMDVMHost (TalkerAlias=0)
    dmrTalkerAlias = preferences.getBool("dmr_ta_on", false);
    dmrSelfOnly = preferences.getBool("dmr_self", false);   // MMDVMHost SelfOnly=0
    dmrFavsLoad(preferences.getString("dmr_favs", ""));     // saved by system_dmrfavs.cpp itself
    watchListLoad(preferences.getString("watchlist", ""));  // saved by system_watchlist.cpp itself
    netsLoad(preferences.getString("nets", ""));            // saved by system_nets.cpp itself
    quietHoursLoad(preferences.getString("quiet_hours", ""));   // saved by system_quiet.cpp itself
    bandsLoad(preferences.getBool("bands", false));             // saved by system_bands.cpp itself
    dmrXlxNum = getStringNonEmpty("dmr_xlx_num", "");
    dmrXlxHost = getStringNonEmpty("dmr_xlx_host", "");
    dmrXlxModuleWanted = preferences.getUChar("dmr_xlx_mod", 'A');
    dmrHistorySize = preferences.getUShort("dmr_hist_size", DMR_HISTORY_SIZE);
    dmrActivityTimeout = preferences.getUShort("dmr_act_tout", DMR_ACTIVITY_TIMEOUT);
    dmrUserCacheSize = preferences.getUShort("dmr_usr_cache", DMR_USER_CACHE_SIZE);
    dmrCallsignCacheSize = preferences.getUShort("dmr_cs_cache", DMR_CALLSIGN_CACHE_SIZE);
    dmrApiTimeout = preferences.getUShort("dmr_api_tout", DMR_API_TIMEOUT);

    // Hotspot Settings
    hotspotCallsign = getStringNonEmpty("hs_callsign", HOTSPOT_CALLSIGN);
    hotspotSuffix = getStringNonEmpty("hs_suffix", HOTSPOT_SUFFIX);
    hotspotLatitude = getStringNonEmpty("hs_latitude", HOTSPOT_LATITUDE);
    hotspotLongitude = getStringNonEmpty("hs_longitude", HOTSPOT_LONGITUDE);
    hotspotHeight = preferences.getInt("hs_height", HOTSPOT_HEIGHT);
    hotspotLocation = getStringNonEmpty("hs_location", HOTSPOT_LOCATION);
    hotspotDescription = getStringNonEmpty("hs_desc", HOTSPOT_DESCRIPTION);
    hotspotUrl = getStringNonEmpty("hs_url", HOTSPOT_URL);

    // DMR API Settings
    dmrApiUrl = getStringNonEmpty("dmr_api_url", DMR_API_URL);
    qrzLookupUrl = getStringNonEmpty("qrz_lookup_url", QRZ_LOOKUP_URL);

    // WiFi Station Settings (6 slots)
    wifiSlotLabel[0] = getStringNonEmpty("wifi_s0_lbl", WIFI_SLOT_LABEL);
    wifiSlotSsid[0] = getStringNonEmpty("wifi_ssid", WIFI_SSID);
    wifiSlotPass[0] = getStringNonEmpty("wifi_pass", WIFI_PASSWORD);
    wifiSlotLabel[1] = getStringNonEmpty("wifi_s1_lbl", WIFI_SLOT1_LABEL);
    wifiSlotSsid[1] = getStringNonEmpty("wifi_ssid1", WIFI_SSID1);
    wifiSlotPass[1] = getStringNonEmpty("wifi_pass1", WIFI_PASSWORD1);
    wifiSlotLabel[2] = getStringNonEmpty("wifi_s2_lbl", WIFI_SLOT2_LABEL);
    wifiSlotSsid[2] = getStringNonEmpty("wifi_ssid2", WIFI_SSID2);
    wifiSlotPass[2] = getStringNonEmpty("wifi_pass2", WIFI_PASSWORD2);
    wifiSlotLabel[3] = getStringNonEmpty("wifi_s3_lbl", WIFI_SLOT3_LABEL);
    wifiSlotSsid[3] = getStringNonEmpty("wifi_ssid3", WIFI_SSID3);
    wifiSlotPass[3] = getStringNonEmpty("wifi_pass3", WIFI_PASSWORD3);
    wifiSlotLabel[4] = getStringNonEmpty("wifi_s4_lbl", WIFI_SLOT4_LABEL);
    wifiSlotSsid[4] = getStringNonEmpty("wifi_ssid4", WIFI_SSID4);
    wifiSlotPass[4] = getStringNonEmpty("wifi_pass4", WIFI_PASSWORD4);
    wifiSlotLabel[5] = getStringNonEmpty("wifi_s5_lbl", WIFI_SLOT5_LABEL);
    wifiSlotSsid[5] = getStringNonEmpty("wifi_ssid5", WIFI_SSID5);
    wifiSlotPass[5] = getStringNonEmpty("wifi_pass5", WIFI_PASSWORD5);

    // WiFi AP Settings
    wifiApSsid = getStringNonEmpty("wifi_ap_ssid", WIFI_AP_SSID);
    wifiApPassword = getStringNonEmpty("wifi_ap_pass", WIFI_AP_PASSWORD);
    wifiApChannel = preferences.getUChar("wifi_ap_ch", WIFI_AP_CHANNEL);
    wifiMaxRetries = preferences.getUChar("wifi_max_ret", WIFI_MAX_RETRIES);

    // Ethernet Settings
    ethEnabled = preferences.getBool("eth_enabled", ETH_ENABLED);
    ethDebug = preferences.getBool("eth_debug", ETH_DEBUG);

    // Telegram Settings
    telegramEnabled           = preferences.getBool("tg_en", TELEGRAM_ENABLED);
    telegramBotToken          = preferences.getString("tg_token", TELEGRAM_BOT_TOKEN);
    telegramChatId            = preferences.getString("tg_chat_id", TELEGRAM_CHAT_ID);
    telegramRicForwardEnabled = preferences.getBool("tg_ric_en", TELEGRAM_RIC_FORWARD_ENABLED);
    telegram112Forward = preferences.getBool("tg_112_fwd", TELEGRAM_112_FORWARD);
    mqtt112Forward = preferences.getBool("mqtt_112_fwd", MQTT_112_FORWARD);
    telegramRicList           = preferences.getString("tg_ric_list", TELEGRAM_RIC_LIST);
    telegramRicCooldown       = preferences.getUShort("tg_ric_cool", TELEGRAM_RIC_COOLDOWN);

    // WireGuard VPN Settings
    wgEnabled = preferences.getBool("wg_en", WG_ENABLED);
    wgLocalIp = getStringNonEmpty("wg_local_ip", WG_LOCAL_IP);
    wgPrivateKey = preferences.getString("wg_priv_key", WG_PRIVATE_KEY);
    wgPublicKey = preferences.getString("wg_pub_key", WG_PUBLIC_KEY);
    wgEndpoint = preferences.getString("wg_endpoint", WG_ENDPOINT);
    wgEndpointPort = preferences.getUShort("wg_ep_port", WG_ENDPOINT_PORT);
    wgDns = getStringNonEmpty("wg_dns", WG_DNS);
    wgAllowedIps = getStringNonEmpty("wg_allowed_ips", WG_ALLOWED_IPS);

    // DNS Settings
    dnsFallbackEnabled = preferences.getBool("dns_fb_en", DNS_FALLBACK_ENABLED);
    dnsFallbackIp = getStringNonEmpty("dns_fb_ip", DNS_FALLBACK_IP);

    // mDNS Settings
    mdnsEnabled = preferences.getBool("mdns_en", ENABLE_MDNS);
    mdnsHostname = getStringNonEmpty("mdns_host", MDNS_HOSTNAME);

    // NTP Settings
    ntpEnabled = preferences.getBool("ntp_en", NTP_ENABLED);
    ntpServer = getStringNonEmpty("ntp_srv", NTP_SERVER);
    ntpGmtOffsetSec = preferences.getInt("ntp_gmt", NTP_GMT_OFFSET_SEC);
    ntpDaylightOffsetSec = preferences.getInt("ntp_dst", NTP_DAYLIGHT_OFFSET_SEC);
    // Time zone rule. Older firmware had only offsets (and ignored them, see system_ntp.cpp): if someone
    // changed them, keep using those offsets ("" = custom), otherwise the default zone.
    if (preferences.isKey("ntp_tz"))
      ntpTimezone = preferences.getString("ntp_tz", NTP_TIMEZONE);
    else
      ntpTimezone = (ntpGmtOffsetSec == NTP_GMT_OFFSET_SEC && ntpDaylightOffsetSec == NTP_DAYLIGHT_OFFSET_SEC)
                    ? String(NTP_TIMEZONE) : String("");
    ntpSyncIntervalMs = preferences.getUInt("ntp_sync", NTP_SYNC_INTERVAL_MS);

    // MQTT Settings
    mqttEnabled = preferences.getBool("mqtt_en", MQTT_ENABLED);
    mqttBroker = getStringNonEmpty("mqtt_broker", MQTT_BROKER);
    mqttPort = preferences.getUShort("mqtt_port", MQTT_PORT);
    mqttUser = getStringNonEmpty("mqtt_user", MQTT_USER);
    mqttPassword = getStringNonEmpty("mqtt_pass", MQTT_PASSWORD);
    mqttStatusTopic = getStringNonEmpty("mqtt_status", MQTT_STATUS_TOPIC);
    mqttLogsTopic = getStringNonEmpty("mqtt_logs", MQTT_LOGS_TOPIC);
    mqttHardwareTopic = getStringNonEmpty("mqtt_hw", MQTT_HARDWARE_TOPIC);
    mqttLoggerTaskTopic = getStringNonEmpty("mq_log_task", MQTT_LOGGER_TASK_TOPIC);
    mqttOledTaskTopic = getStringNonEmpty("mqtt_oled_task", MQTT_OLED_TASK_TOPIC);
    mqttLedTaskTopic = getStringNonEmpty("mqtt_led_task", MQTT_LED_TASK_TOPIC);
    mqttWifiTaskTopic = getStringNonEmpty("mqtt_wifi_task", MQTT_WIFI_TASK_TOPIC);
    mqttEthTaskTopic = getStringNonEmpty("mqtt_eth_task", MQTT_ETH_TASK_TOPIC);
    mqttArduinoOtaTaskTopic = getStringNonEmpty("mq_ota_task", MQTT_ARDUINO_OTA_TASK_TOPIC);
    mqttNtpTaskTopic = getStringNonEmpty("mqtt_ntp_task", MQTT_NTP_TASK_TOPIC);
    mqttMqttClientTaskTopic = getStringNonEmpty("mq_mqttc_task", MQTT_MQTT_CLIENT_TASK_TOPIC);
    mqttWebServerTaskTopic = getStringNonEmpty("mq_web_task", MQTT_WEB_SERVER_TASK_TOPIC);
    mqttSdCardTaskTopic = getStringNonEmpty("mq_sd_task", MQTT_SD_CARD_TASK_TOPIC);
    mqttSensorTaskTopic = getStringNonEmpty("mq_sensor_task", MQTT_SENSOR_TASK_TOPIC);
    mqttWgTaskTopic = getStringNonEmpty("mqtt_wg_task", MQTT_WG_TASK_TOPIC);

    mqttModemTaskTopic = getStringNonEmpty("mqtt_modem_task", MQTT_MODEM_TASK_TOPIC);
    mqttDmrTaskTopic = getStringNonEmpty("mqtt_dmr_task", MQTT_DMR_TASK_TOPIC);
    mqttDstarTaskTopic = getStringNonEmpty("mqtt_dstar_task", MQTT_DSTAR_TASK_TOPIC);
    mqttYsfTaskTopic = getStringNonEmpty("mqtt_ysf_task", MQTT_YSF_TASK_TOPIC);
    mqttP25TaskTopic = getStringNonEmpty("mqtt_p25_task", MQTT_P25_TASK_TOPIC);
    mqttNxdnTaskTopic = getStringNonEmpty("mqtt_nxdn_task", MQTT_NXDN_TASK_TOPIC);
    mqttPocsagTaskTopic = getStringNonEmpty("mq_pocsag_task", MQTT_POCSAG_TASK_TOPIC);
    mqttDapnetTaskTopic = getStringNonEmpty("mq_dapnet_task", MQTT_DAPNET_TASK_TOPIC);

    mqttSubscribeTopic = getStringNonEmpty("mqtt_sub", MQTT_SUBSCRIBE_TOPIC);
    mqttSendHardwareInfo = preferences.getUShort("mqtt_hw_int", MQTT_SEND_HARDWARE_INFO);
    mqttHardwareInfoLog = preferences.getBool("mqtt_hw_log", MQTT_HARDWARE_INFO_LOG);
    mqttCommandToken = preferences.getString("mqtt_cmd_tok", MQTT_CMD_TOKEN);

    // Web Server Settings
    webEnabled = preferences.getBool("web_en", WEB_ENABLED);
    webServerPort = preferences.getUShort("web_port", WEB_SERVER_PORT);
    webUsername = getStringNonEmpty("web_user", WEB_USERNAME);
    webPassword = getStringNonEmpty("web_pass", WEB_PASSWORD);

    // Hardware Settings
    ledPin = preferences.getInt("led_pin", LED_PIN);
    buttonPin = preferences.getInt("button_pin", BUTTON_PIN);
    oledEnabled = preferences.getBool("oled_en", OLED_ENABLED);
    oledSh1106 = preferences.getBool("oled_sh1106", false);
    i2cSdaPin = preferences.getInt("i2c_sda", I2C_SDA_PIN);
    i2cSclPin = preferences.getInt("i2c_scl", I2C_SCL_PIN);
    oledI2cAddress = preferences.getInt("oled_addr", OLED_I2C_ADDRESS);
    oledWidth = preferences.getInt("oled_w", OLED_WIDTH);
    oledHeight = preferences.getInt("oled_h", OLED_HEIGHT);

    // SD Card Settings
    sdcardEnabled = preferences.getBool("sdcard_en", SDCARD_ENABLED);
    spiMisoPin = preferences.getInt("spi_miso", SPI_MISO_PIN);
    spiMosiPin = preferences.getInt("spi_mosi", SPI_MOSI_PIN);
    spiSclkPin = preferences.getInt("spi_sclk", SPI_SCLK_PIN);
    sdCsPin = preferences.getInt("sd_cs", SD_CS_PIN);

    // Ethernet SPI Settings
    ethMisoPin = preferences.getInt("eth_miso", ETH_MISO_PIN);
    ethMosiPin = preferences.getInt("eth_mosi", ETH_MOSI_PIN);
    ethSclkPin = preferences.getInt("eth_sclk", ETH_SCLK_PIN);
    ethCsPin = preferences.getInt("eth_cs", ETH_CS_PIN);
    ethIntPin = preferences.getInt("eth_int", ETH_INT_PIN);
    ethRstPin = preferences.getInt("eth_rst", ETH_RST_PIN);
    ethAddr = preferences.getInt("eth_addr", ETH_ADDR);
    ethConnectTimeout = preferences.getInt("eth_cto", ETH_CONNECT_TIMEOUT);

    // MMDVM Serial Pin Settings
    mmdvmRxPin = preferences.getInt("mmdvm_rx", MMDVM_RX_PIN);
    mmdvmTxPin = preferences.getInt("mmdvm_tx", MMDVM_TX_PIN);
    mmdvmBootPin = preferences.getInt("mmdvm_boot", MMDVM_BOOT_PIN);
    mmdvmResetPin = preferences.getInt("mmdvm_rst", MMDVM_RESET_PIN);
    mmdvmWakeupPin = preferences.getInt("mmdvm_wakeup", MMDVM_WAKEUP_PIN);
    mmdvmBaudrate = preferences.getInt("mmdvm_baud", MMDVM_SERIAL_BAUD);
    mmdvmDebug = preferences.getBool("modem_debug", MMDVM_DEBUG);
    modemLed = preferences.getUChar("modem_led", MLED_FIRMWARE);
    if (modemLed >= MLED_COUNT) modemLed = MLED_FIRMWARE;
    mmdvmRxOffset = preferences.getInt("rx_offset", MMDVM_RX_FREQ_OFFSET);
    mmdvmTxOffset = preferences.getInt("tx_offset", MMDVM_TX_FREQ_OFFSET);
    rfTotSeconds = preferences.getUShort("rf_tot", 180);              // TX time limit, every mode (0 = off)

    // MMDVM RF Calibration Settings
    mmdvmTxDelay = preferences.getInt("mmdvm_txdly", MMDVM_TX_DELAY);
    mmdvmRxLevel = preferences.getInt("mmdvm_rxlvl", MMDVM_RX_LEVEL);
    mmdvmTxLevel = preferences.getInt("mmdvm_txlvl", MMDVM_TX_LEVEL);

    // ArduinoOTA Settings
    arduinoOtaEnabled = preferences.getBool("ota_en", ARDUINO_OTA_ENABLED);
    arduinoOtaPassword = getStringNonEmpty("ota_pass", ARDUINO_OTA_PASSWORD);
    arduinoOtaPort = preferences.getInt("ota_port", ARDUINO_OTA_PORT);
    fwBannerEnabled = preferences.getBool("fw_banner", true);
    fwCheckHours = preferences.getUChar("fw_chk_h", 24);

    // ESP-NOW Settings
    espnowSenderEnabled   = preferences.getBool("espnow_sender", ESPNOW_SENDER);
    espnowReceiverMac     = preferences.getString("espnow_mac",  ESPNOW_RECEIVER_MAC_STR);
    espnowDebug           = preferences.getBool("espnow_debug",  ESPNOW_DEBUG);
    espnowDmrEnabled      = preferences.getBool("espnow_dmr",    ESPNOW_DMR);
    espnowPocsagEnabled   = preferences.getBool("espnow_pocsag", ESPNOW_POCSAG);
    espnowDmrHops         = preferences.getUChar("espnow_dmrhops", ESPNOW_DMR_HOPS);
    if (espnowDmrHops > 4) espnowDmrHops = 4;
    espnowCoordinator     = preferences.getString("espnow_coord", "");
    meshHomeName          = preferences.getString("mesh_home_name", "");
    meshHomeSalt          = preferences.getString("mesh_home_salt", "");
    meshHomeKey           = preferences.getString("mesh_home_key",  "");
    meshHomeNotice        = preferences.getBool("mesh_home_ntf", true);
    meshCh1Notice         = preferences.getBool("mesh_ch1_ntf",  MESH_CH1_NOTICE);

    addLogMessage("[Settings] Loaded from NVS");
  }
  else
  {
    // First boot - save defaults to NVS
    preferences.putBool("mode_dmr", DEFAULT_MODE_DMR);
    preferences.putBool("mode_dstar", DEFAULT_MODE_DSTAR);
    preferences.putBool("mode_ysf", DEFAULT_MODE_YSF);
    preferences.putBool("mode_p25", DEFAULT_MODE_P25);
    preferences.putBool("mode_nxdn", DEFAULT_MODE_NXDN);
    preferences.putBool("mode_m17", DEFAULT_MODE_M17);
    preferences.putBool("mode_pocsag", DEFAULT_MODE_POCSAG);
    preferences.putBool("dapnet_en",   DAPNET_ENABLED);
    preferences.putBool("cwid_en",     CWID_ENABLED);
    preferences.putUChar("cwid_int",   CWID_INTERVAL_MIN);
    preferences.putBool("cwid_boot",   CWID_AT_BOOT);
    preferences.putString("callsign", DMR_CALLSIGN);
    preferences.putUInt("dmr_id", DMR_ID);
    preferences.putUChar("dmr_ssid", DMR_SSID);
    preferences.putUInt("dmr_rx_freq", DMR_RX_FREQ);
    preferences.putUInt("dmr_tx_freq", DMR_TX_FREQ);
    preferences.putUChar("dmr_color_code", DMR_COLOR_CODE);
    preferences.putUChar("dmr_rf_power", DMR_RF_POWER);

    // WiFi Station Settings (6 slots)
    preferences.putString("wifi_s0_lbl", WIFI_SLOT_LABEL);
    preferences.putString("wifi_ssid", WIFI_SSID);
    preferences.putString("wifi_pass", WIFI_PASSWORD);
    preferences.putString("wifi_s1_lbl", WIFI_SLOT1_LABEL);
    preferences.putString("wifi_ssid1", WIFI_SSID1);
    preferences.putString("wifi_pass1", WIFI_PASSWORD1);
    preferences.putString("wifi_s2_lbl", WIFI_SLOT2_LABEL);
    preferences.putString("wifi_ssid2", WIFI_SSID2);
    preferences.putString("wifi_pass2", WIFI_PASSWORD2);
    preferences.putString("wifi_s3_lbl", WIFI_SLOT3_LABEL);
    preferences.putString("wifi_ssid3", WIFI_SSID3);
    preferences.putString("wifi_pass3", WIFI_PASSWORD3);
    preferences.putString("wifi_s4_lbl", WIFI_SLOT4_LABEL);
    preferences.putString("wifi_ssid4", WIFI_SSID4);
    preferences.putString("wifi_pass4", WIFI_PASSWORD4);
    preferences.putString("wifi_s5_lbl", WIFI_SLOT5_LABEL);
    preferences.putString("wifi_ssid5", WIFI_SSID5);
    preferences.putString("wifi_pass5", WIFI_PASSWORD5);

    // WiFi AP Settings
    preferences.putString("wifi_ap_ssid", WIFI_AP_SSID);
    preferences.putString("wifi_ap_pass", WIFI_AP_PASSWORD);
    preferences.putUChar("wifi_ap_ch", WIFI_AP_CHANNEL);
    preferences.putUChar("wifi_max_ret", WIFI_MAX_RETRIES);

    // Ethernet Settings
    preferences.putBool("eth_enabled", ETH_ENABLED);
    preferences.putBool("eth_debug", ETH_DEBUG);

    // WireGuard VPN Settings
    preferences.putBool("wg_en", WG_ENABLED);
    preferences.putString("wg_local_ip", WG_LOCAL_IP);
    preferences.putString("wg_priv_key", WG_PRIVATE_KEY);
    preferences.putString("wg_pub_key", WG_PUBLIC_KEY);
    preferences.putString("wg_endpoint", WG_ENDPOINT);
    preferences.putUShort("wg_ep_port", WG_ENDPOINT_PORT);

    // DNS Settings
    preferences.putBool("dns_fb_en", DNS_FALLBACK_ENABLED);
    preferences.putString("dns_fb_ip", DNS_FALLBACK_IP);

    // mDNS Settings
    preferences.putBool("mdns_en", ENABLE_MDNS);
    preferences.putString("mdns_host", MDNS_HOSTNAME);

    // NTP Settings
    preferences.putBool("ntp_en", NTP_ENABLED);
    preferences.putString("ntp_srv", NTP_SERVER);
    preferences.putInt("ntp_gmt", NTP_GMT_OFFSET_SEC);
    preferences.putInt("ntp_dst", NTP_DAYLIGHT_OFFSET_SEC);
    preferences.putString("ntp_tz", NTP_TIMEZONE);
    preferences.putUInt("ntp_sync", NTP_SYNC_INTERVAL_MS);

    // MQTT Settings
    preferences.putBool("mqtt_en", MQTT_ENABLED);
    preferences.putString("mqtt_broker", MQTT_BROKER);
    preferences.putUShort("mqtt_port", MQTT_PORT);
    preferences.putString("mqtt_user", MQTT_USER);
    preferences.putString("mqtt_pass", MQTT_PASSWORD);
    preferences.putString("mqtt_status", MQTT_STATUS_TOPIC);
    preferences.putString("mqtt_logs", MQTT_LOGS_TOPIC);
    preferences.putString("mqtt_hw", MQTT_HARDWARE_TOPIC);
    preferences.putString("mq_log_task", MQTT_LOGGER_TASK_TOPIC);
    preferences.putString("mqtt_oled_task", MQTT_OLED_TASK_TOPIC);
    preferences.putString("mqtt_led_task", MQTT_LED_TASK_TOPIC);
    preferences.putString("mqtt_wifi_task", MQTT_WIFI_TASK_TOPIC);
    preferences.putString("mqtt_eth_task", MQTT_ETH_TASK_TOPIC);
    preferences.putString("mq_ota_task", MQTT_ARDUINO_OTA_TASK_TOPIC);
    preferences.putString("mqtt_ntp_task", MQTT_NTP_TASK_TOPIC);
    preferences.putString("mq_mqttc_task", MQTT_MQTT_CLIENT_TASK_TOPIC);
    preferences.putString("mq_web_task", MQTT_WEB_SERVER_TASK_TOPIC);
    preferences.putString("mq_sd_task", MQTT_SD_CARD_TASK_TOPIC);
    preferences.putString("mq_sensor_task", MQTT_SENSOR_TASK_TOPIC);

    preferences.putString("mqtt_modem_task", MQTT_MODEM_TASK_TOPIC);
    preferences.putString("mqtt_dmr_task", MQTT_DMR_TASK_TOPIC);
    preferences.putString("mqtt_dstar_task", MQTT_DSTAR_TASK_TOPIC);
    preferences.putString("mqtt_ysf_task", MQTT_YSF_TASK_TOPIC);
    preferences.putString("mqtt_p25_task", MQTT_P25_TASK_TOPIC);
    preferences.putString("mqtt_nxdn_task", MQTT_NXDN_TASK_TOPIC);
    preferences.putString("mq_pocsag_task", MQTT_POCSAG_TASK_TOPIC);
    preferences.putString("mq_dapnet_task", MQTT_DAPNET_TASK_TOPIC);
    preferences.putString("mqtt_sub", MQTT_SUBSCRIBE_TOPIC);
    preferences.putUShort("mqtt_hw_int", MQTT_SEND_HARDWARE_INFO);
    preferences.putBool("mqtt_hw_log", MQTT_HARDWARE_INFO_LOG);

    // Web Server Settings
    preferences.putUShort("web_port", WEB_SERVER_PORT);
    preferences.putString("web_user", WEB_USERNAME);
    preferences.putString("web_pass", WEB_PASSWORD);

    // MMDVM Serial Pin Settings
    preferences.putInt("mmdvm_rx", MMDVM_RX_PIN);
    preferences.putInt("mmdvm_tx", MMDVM_TX_PIN);
    preferences.putInt("mmdvm_boot", MMDVM_BOOT_PIN);
    preferences.putInt("mmdvm_rst", MMDVM_RESET_PIN);
    preferences.putInt("mmdvm_wakeup", MMDVM_WAKEUP_PIN);
    preferences.putInt("mmdvm_baud", MMDVM_SERIAL_BAUD);
    preferences.putBool("modem_debug", MMDVM_DEBUG);
    preferences.putUChar("modem_led", MLED_FIRMWARE);
    preferences.putInt("rx_offset", MMDVM_RX_FREQ_OFFSET);
    preferences.putInt("tx_offset", MMDVM_TX_FREQ_OFFSET);

    // Hardware Settings
    preferences.putInt("led_pin", LED_PIN);
    preferences.putInt("button_pin", BUTTON_PIN);
    preferences.putBool("oled_en", OLED_ENABLED);
    preferences.putInt("i2c_sda", I2C_SDA_PIN);
    preferences.putInt("i2c_scl", I2C_SCL_PIN);
    preferences.putInt("oled_addr", OLED_I2C_ADDRESS);
    preferences.putInt("oled_w", OLED_WIDTH);
    preferences.putInt("oled_h", OLED_HEIGHT);

    // SD Card Settings
    preferences.putBool("sdcard_en", SDCARD_ENABLED);
    preferences.putInt("spi_miso", SPI_MISO_PIN);
    preferences.putInt("spi_mosi", SPI_MOSI_PIN);
    preferences.putInt("spi_sclk", SPI_SCLK_PIN);
    preferences.putInt("sd_cs", SD_CS_PIN);

    // Ethernet SPI Settings
    preferences.putInt("eth_miso", ETH_MISO_PIN);
    preferences.putInt("eth_mosi", ETH_MOSI_PIN);
    preferences.putInt("eth_sclk", ETH_SCLK_PIN);
    preferences.putInt("eth_cs", ETH_CS_PIN);
    preferences.putInt("eth_int", ETH_INT_PIN);
    preferences.putInt("eth_rst", ETH_RST_PIN);
    preferences.putInt("eth_addr", ETH_ADDR);
    preferences.putInt("eth_cto", ETH_CONNECT_TIMEOUT);

    // MMDVM RF Calibration Settings
    preferences.putInt("mmdvm_txdly", MMDVM_TX_DELAY);
    preferences.putInt("mmdvm_rxlvl", MMDVM_RX_LEVEL);
    preferences.putInt("mmdvm_txlvl", MMDVM_TX_LEVEL);

    // ArduinoOTA Settings
    preferences.putBool("ota_en", ARDUINO_OTA_ENABLED);
    preferences.putString("ota_pass", ARDUINO_OTA_PASSWORD);
    preferences.putInt("ota_port", ARDUINO_OTA_PORT);

    preferences.putBool("initialized", true);
    addLogMessage("[Settings] First boot - saved defaults to NVS");
  }

  preferences.end();

  // Why the last restart happened ("Brownout" = the supply dipped, e.g. a weak cell under TX)
  esp_reset_reason_t resetReason = esp_reset_reason();
  const char *resetReasons[] = {"Unknown", "Power-on", "External", "Software", "Panic", "Interrupt WDT", "Task WDT", "Other WDT", "Deepsleep", "Brownout", "SDIO"};
  addLogMessage(String("[System] Started, last reset: ") + (resetReason < 11 ? resetReasons[resetReason] : "Unknown"));

  // Log current settings
  addLogMessage("[Settings] Callsign: " + userCallsign + "-" + String(userDmrSsid) + " DMR ID: " + String(userDmrId));
  addLogMessage("[Settings] Modes - DMR:" + String(modeDmrEnabled ? "ON" : "OFF") + " DSTAR:" + String(modeDstarEnabled ? "ON" : "OFF") + " YSF:" + String(modeYsfEnabled ? "ON" : "OFF") + " P25:" + String(modeP25Enabled ? "ON" : "OFF") + " NXDN:" + String(modeNxdnEnabled ? "ON" : "OFF") + " POCSAG:" + String(modePocsagEnabled ? "ON" : "OFF"));
}

/*
 * Save settings to NVS
 */
// ---- Checked NVS writes (saveSettings). Preferences::put*() returns the bytes written, 0 = failed
// (e.g. NVS full). Exception: putString("") also returns 0, so an empty string is not a failure.
// The last result is shown as a red bar on every web page (navigation) when something failed.
int    settingsSaveFailures = 0;
String settingsSaveFailedKey = "";

static void nvsCheck(size_t written, const char *key) {
  if (written > 0) return;
  if (settingsSaveFailures++ == 0) settingsSaveFailedKey = key;
  addLogMessage(String("[Settings] ERROR: could not save ") + key + " (NVS full?)");
}

static void nvsPutString(const char *key, const String &value) {
  size_t written = preferences.putString(key, value);
  if (written == 0 && value.length() > 0) nvsCheck(0, key);
}

void saveSettings()
{
  settingsSaveFailures = 0;
  settingsSaveFailedKey = "";
  preferences.begin("mmdvm", false);
  nvsCheck(preferences.putBool("mode_dmr", modeDmrEnabled), "mode_dmr");
  nvsCheck(preferences.putBool("mode_dstar", modeDstarEnabled), "mode_dstar");
  nvsCheck(preferences.putBool("mode_ysf", modeYsfEnabled), "mode_ysf");
  nvsCheck(preferences.putBool("mode_p25", modeP25Enabled), "mode_p25");
  nvsCheck(preferences.putBool("mode_nxdn", modeNxdnEnabled), "mode_nxdn");
  nvsCheck(preferences.putBool("mode_m17", modeM17Enabled), "mode_m17");
  nvsCheck(preferences.putBool("mode_pocsag", modePocsagEnabled), "mode_pocsag");
  nvsCheck(preferences.putBool("dapnet_en", dapnetEnabled), "dapnet_en");
  nvsCheck(preferences.putBool("cwid_en", cwidEnabled), "cwid_en");
  nvsCheck(preferences.putUChar("cwid_int", cwidIntervalMin), "cwid_int");
  nvsCheck(preferences.putBool("cwid_boot", cwidAtBoot), "cwid_boot");
  nvsCheck(preferences.putUChar("tft_timeout", tftScreenTimeoutMin), "tft_timeout");
  nvsCheck(preferences.putBool("tft_flip", tftFlip), "tft_flip");
  nvsCheck(preferences.putUChar("tft_bright", tftBrightness), "tft_bright");
  nvsCheck(preferences.putBool("tft_batsave", tftBatterySaver), "tft_batsave");
  nvsCheck(preferences.putBool("tft_bigcall", tftBigCall), "tft_bigcall");
  nvsCheck(preferences.putBool("tft_menuwheel", tftMenuWheel), "tft_menuwheel");
  nvsCheck(preferences.putUChar("pwr_mode", powerMode), "pwr_mode");
  nvsCheck(preferences.putInt("enc_a", encoderAPin), "enc_a");
  nvsCheck(preferences.putInt("enc_b", encoderBPin), "enc_b");
  nvsPutString("enc_board", BOARD.id);   // the encoder pins above belong to this board
  nvsCheck(preferences.putUInt("pocsag_freq", pocsagFrequency), "pocsag_freq");
  nvsCheck(preferences.putBool("pocsag_espnow", pocsagServerEspNow), "pocsag_espnow");
  nvsPutString("dapnet_server", dapnetServer);
  nvsCheck(preferences.putUShort("dapnet_port", dapnetPort), "dapnet_port");
  nvsPutString("dapnet_cs", dapnetNodeCs);
  nvsPutString("dapnet_key", dapnetAuthKey);
  nvsCheck(preferences.putUInt("dapnet_ric", dapnetRic), "dapnet_ric");
  nvsPutString("pocsag_wlist", pocsagWhitelist);
  nvsPutString("pocsag_blist", pocsagBlacklist);
  nvsCheck(preferences.putBool("pocsag_cn", pocsagChinesePager), "pocsag_cn");
  nvsPutString("hp_user", hampagerUser);
  nvsPutString("hp_pass", hampagerPassword);
  nvsPutString("hp_txg", hampagerTxGroup);
  nvsPutString("callsign", userCallsign);
  nvsCheck(preferences.putUInt("dmr_id", userDmrId), "dmr_id");
  nvsCheck(preferences.putUChar("dmr_ssid", userDmrSsid), "dmr_ssid");
  nvsCheck(preferences.putUInt("dmr_rx_freq", dmrRxFreq), "dmr_rx_freq");
  nvsCheck(preferences.putUInt("dmr_tx_freq", dmrTxFreq), "dmr_tx_freq");
  nvsCheck(preferences.putUChar("dmr_color_code", dmrColorCode), "dmr_color_code");
  nvsCheck(preferences.putUChar("dmr_rf_power", dmrRfPower), "dmr_rf_power");

  // DMR Server Settings
  nvsCheck(preferences.putBool("dmr_srv_espnow", dmrServerEspNow), "dmr_srv_espnow");
  nvsPutString("dmr_server", dmrServer);
  nvsPutString("dmr_srv2", dmrServer2);
  nvsCheck(preferences.putUShort("dmr_port", dmrPort), "dmr_port");
  nvsCheck(preferences.putUShort("dmr_lport", dmrLocalPort), "dmr_lport");
  nvsPutString("dmr_pass", dmrPassword);
  nvsCheck(preferences.putBool("dmr_single", dmrSingleTg), "dmr_single");
  nvsCheck(preferences.putBool("dmr_ta_on", dmrTalkerAlias), "dmr_ta_on");
  nvsCheck(preferences.putBool("dmr_self", dmrSelfOnly), "dmr_self");
  nvsPutString("dmr_xlx_num", dmrXlxNum);
  nvsPutString("dmr_xlx_host", dmrXlxHost);
  nvsCheck(preferences.putUChar("dmr_xlx_mod", dmrXlxModuleWanted), "dmr_xlx_mod");
  nvsCheck(preferences.putUShort("dmr_hist_size", dmrHistorySize), "dmr_hist_size");
  nvsCheck(preferences.putUShort("dmr_act_tout", dmrActivityTimeout), "dmr_act_tout");
  nvsCheck(preferences.putUShort("dmr_usr_cache", dmrUserCacheSize), "dmr_usr_cache");
  nvsCheck(preferences.putUShort("dmr_cs_cache", dmrCallsignCacheSize), "dmr_cs_cache");
  nvsCheck(preferences.putUShort("dmr_api_tout", dmrApiTimeout), "dmr_api_tout");

  // Hotspot Settings
  nvsPutString("hs_callsign", hotspotCallsign);
  nvsPutString("hs_suffix", hotspotSuffix);
  nvsPutString("hs_latitude", hotspotLatitude);
  nvsPutString("hs_longitude", hotspotLongitude);
  nvsCheck(preferences.putInt("hs_height", hotspotHeight), "hs_height");
  nvsPutString("hs_location", hotspotLocation);
  nvsPutString("hs_desc", hotspotDescription);
  nvsPutString("hs_url", hotspotUrl);

  // DMR API Settings
  nvsPutString("dmr_api_url", dmrApiUrl);
  nvsPutString("qrz_lookup_url", qrzLookupUrl);

  // WiFi Station Settings (6 slots)
  nvsPutString("wifi_s0_lbl", wifiSlotLabel[0]);
  nvsPutString("wifi_ssid", wifiSlotSsid[0]);
  nvsPutString("wifi_pass", wifiSlotPass[0]);
  nvsPutString("wifi_s1_lbl", wifiSlotLabel[1]);
  nvsPutString("wifi_ssid1", wifiSlotSsid[1]);
  nvsPutString("wifi_pass1", wifiSlotPass[1]);
  nvsPutString("wifi_s2_lbl", wifiSlotLabel[2]);
  nvsPutString("wifi_ssid2", wifiSlotSsid[2]);
  nvsPutString("wifi_pass2", wifiSlotPass[2]);
  nvsPutString("wifi_s3_lbl", wifiSlotLabel[3]);
  nvsPutString("wifi_ssid3", wifiSlotSsid[3]);
  nvsPutString("wifi_pass3", wifiSlotPass[3]);
  nvsPutString("wifi_s4_lbl", wifiSlotLabel[4]);
  nvsPutString("wifi_ssid4", wifiSlotSsid[4]);
  nvsPutString("wifi_pass4", wifiSlotPass[4]);
  nvsPutString("wifi_s5_lbl", wifiSlotLabel[5]);
  nvsPutString("wifi_ssid5", wifiSlotSsid[5]);
  nvsPutString("wifi_pass5", wifiSlotPass[5]);

  // WiFi AP Settings
  nvsPutString("wifi_ap_ssid", wifiApSsid);
  nvsPutString("wifi_ap_pass", wifiApPassword);
  nvsCheck(preferences.putUChar("wifi_ap_ch", wifiApChannel), "wifi_ap_ch");
  nvsCheck(preferences.putUChar("wifi_max_ret", wifiMaxRetries), "wifi_max_ret");

  // Ethernet Settings
  nvsCheck(preferences.putBool("eth_enabled", ethEnabled), "eth_enabled");
  nvsCheck(preferences.putBool("eth_debug", ethDebug), "eth_debug");

  // Telegram Settings
  nvsCheck(preferences.putBool("tg_en", telegramEnabled), "tg_en");
  nvsPutString("tg_token", telegramBotToken);
  nvsPutString("tg_chat_id", telegramChatId);
  nvsCheck(preferences.putBool("tg_ric_en", telegramRicForwardEnabled), "tg_ric_en");
  nvsCheck(preferences.putBool("tg_112_fwd", telegram112Forward), "tg_112_fwd");
  nvsCheck(preferences.putBool("mqtt_112_fwd", mqtt112Forward), "mqtt_112_fwd");
  nvsPutString("tg_ric_list", telegramRicList);
  nvsCheck(preferences.putUShort("tg_ric_cool", telegramRicCooldown), "tg_ric_cool");

  // WireGuard VPN Settings
  nvsCheck(preferences.putBool("wg_en", wgEnabled), "wg_en");
  nvsPutString("wg_local_ip", wgLocalIp);
  nvsPutString("wg_priv_key", wgPrivateKey);
  nvsPutString("wg_pub_key", wgPublicKey);
  nvsPutString("wg_endpoint", wgEndpoint);
  nvsCheck(preferences.putUShort("wg_ep_port", wgEndpointPort), "wg_ep_port");
  nvsPutString("wg_dns", wgDns);
  nvsPutString("wg_allowed_ips", wgAllowedIps);
  
  // DNS Settings
  nvsCheck(preferences.putBool("dns_fb_en", dnsFallbackEnabled), "dns_fb_en");
  nvsPutString("dns_fb_ip", dnsFallbackIp);

  // mDNS Settings
  nvsCheck(preferences.putBool("mdns_en", mdnsEnabled), "mdns_en");
  nvsPutString("mdns_host", mdnsHostname);

  // NTP Settings
  nvsCheck(preferences.putBool("ntp_en", ntpEnabled), "ntp_en");
  nvsPutString("ntp_srv", ntpServer);
  nvsCheck(preferences.putInt("ntp_gmt", ntpGmtOffsetSec), "ntp_gmt");
  nvsCheck(preferences.putInt("ntp_dst", ntpDaylightOffsetSec), "ntp_dst");
  nvsPutString("ntp_tz", ntpTimezone);
  nvsCheck(preferences.putUInt("ntp_sync", ntpSyncIntervalMs), "ntp_sync");

  // MQTT Settings
  nvsCheck(preferences.putBool("mqtt_en", mqttEnabled), "mqtt_en");
  nvsPutString("mqtt_broker", mqttBroker);
  nvsCheck(preferences.putUShort("mqtt_port", mqttPort), "mqtt_port");
  nvsPutString("mqtt_user", mqttUser);
  nvsPutString("mqtt_pass", mqttPassword);
  nvsPutString("mqtt_status", mqttStatusTopic);
  nvsPutString("mqtt_logs", mqttLogsTopic);
  nvsPutString("mqtt_hw", mqttHardwareTopic);
  nvsPutString("mqtt_sub", mqttSubscribeTopic);
  nvsCheck(preferences.putUShort("mqtt_hw_int", mqttSendHardwareInfo), "mqtt_hw_int");
  nvsCheck(preferences.putBool("mqtt_hw_log", mqttHardwareInfoLog), "mqtt_hw_log");
  nvsPutString("mqtt_cmd_tok", mqttCommandToken);
  nvsPutString("mq_log_task", mqttLoggerTaskTopic);
  nvsPutString("mqtt_oled_task", mqttOledTaskTopic);
  nvsPutString("mqtt_led_task", mqttLedTaskTopic);
  nvsPutString("mqtt_wifi_task", mqttWifiTaskTopic);
  nvsPutString("mqtt_eth_task", mqttEthTaskTopic);
  nvsPutString("mq_ota_task", mqttArduinoOtaTaskTopic);
  nvsPutString("mqtt_ntp_task", mqttNtpTaskTopic);
  nvsPutString("mq_mqttc_task", mqttMqttClientTaskTopic);
  nvsPutString("mq_web_task", mqttWebServerTaskTopic);
  nvsPutString("mq_sd_task", mqttSdCardTaskTopic);
  nvsPutString("mq_sensor_task", mqttSensorTaskTopic);
  nvsPutString("mqtt_wg_task", mqttWgTaskTopic);

  nvsPutString("mqtt_modem_task", mqttModemTaskTopic);
  nvsPutString("mqtt_dmr_task", mqttDmrTaskTopic);
  nvsPutString("mqtt_dstar_task", mqttDstarTaskTopic);
  nvsPutString("mqtt_ysf_task", mqttYsfTaskTopic);
  nvsPutString("mqtt_p25_task", mqttP25TaskTopic);
  nvsPutString("mqtt_nxdn_task", mqttNxdnTaskTopic);
  nvsPutString("mq_pocsag_task", mqttPocsagTaskTopic);
  nvsPutString("mq_dapnet_task", mqttDapnetTaskTopic);

  // Web Server Settings
  nvsCheck(preferences.putBool("web_en", webEnabled), "web_en");
  nvsCheck(preferences.putUShort("web_port", webServerPort), "web_port");
  nvsPutString("web_user", webUsername);
  nvsPutString("web_pass", webPassword);

  // Hardware Settings
  nvsCheck(preferences.putInt("led_pin", ledPin), "led_pin");
  nvsCheck(preferences.putInt("button_pin", buttonPin), "button_pin");
  nvsCheck(preferences.putBool("oled_en", oledEnabled), "oled_en");
  nvsCheck(preferences.putBool("oled_sh1106", oledSh1106), "oled_sh1106");
  nvsCheck(preferences.putInt("i2c_sda", i2cSdaPin), "i2c_sda");
  nvsCheck(preferences.putInt("i2c_scl", i2cSclPin), "i2c_scl");
  nvsCheck(preferences.putInt("oled_addr", oledI2cAddress), "oled_addr");
  nvsCheck(preferences.putInt("oled_w", oledWidth), "oled_w");
  nvsCheck(preferences.putInt("oled_h", oledHeight), "oled_h");

  // SD Card Settings
  nvsCheck(preferences.putBool("sdcard_en", sdcardEnabled), "sdcard_en");
  nvsCheck(preferences.putInt("spi_miso", spiMisoPin), "spi_miso");
  nvsCheck(preferences.putInt("spi_mosi", spiMosiPin), "spi_mosi");
  nvsCheck(preferences.putInt("spi_sclk", spiSclkPin), "spi_sclk");
  nvsCheck(preferences.putInt("sd_cs", sdCsPin), "sd_cs");

  // Ethernet SPI Settings
  nvsCheck(preferences.putInt("eth_miso", ethMisoPin), "eth_miso");
  nvsCheck(preferences.putInt("eth_mosi", ethMosiPin), "eth_mosi");
  nvsCheck(preferences.putInt("eth_sclk", ethSclkPin), "eth_sclk");
  nvsCheck(preferences.putInt("eth_cs", ethCsPin), "eth_cs");
  nvsCheck(preferences.putInt("eth_int", ethIntPin), "eth_int");
  nvsCheck(preferences.putInt("eth_rst", ethRstPin), "eth_rst");
  nvsCheck(preferences.putInt("eth_addr", ethAddr), "eth_addr");
  nvsCheck(preferences.putInt("eth_cto", ethConnectTimeout), "eth_cto");

  // MMDVM Serial Pin Settings
  nvsCheck(preferences.putInt("mmdvm_rx", mmdvmRxPin), "mmdvm_rx");
  nvsCheck(preferences.putInt("mmdvm_tx", mmdvmTxPin), "mmdvm_tx");
  nvsCheck(preferences.putInt("mmdvm_boot", mmdvmBootPin), "mmdvm_boot");
  nvsCheck(preferences.putInt("mmdvm_rst", mmdvmResetPin), "mmdvm_rst");
  nvsCheck(preferences.putInt("mmdvm_wakeup", mmdvmWakeupPin), "mmdvm_wakeup");
  nvsCheck(preferences.putInt("mmdvm_baud", mmdvmBaudrate), "mmdvm_baud");
  nvsCheck(preferences.putBool("modem_debug", mmdvmDebug), "modem_debug");
  nvsCheck(preferences.putUChar("modem_led", modemLed), "modem_led");
  nvsCheck(preferences.putInt("rx_offset", mmdvmRxOffset), "rx_offset");
  nvsCheck(preferences.putInt("tx_offset", mmdvmTxOffset), "tx_offset");
  nvsCheck(preferences.putUShort("rf_tot", rfTotSeconds), "rf_tot");

  // MMDVM RF Calibration Settings
  nvsCheck(preferences.putInt("mmdvm_txdly", mmdvmTxDelay), "mmdvm_txdly");
  nvsCheck(preferences.putInt("mmdvm_rxlvl", mmdvmRxLevel), "mmdvm_rxlvl");
  nvsCheck(preferences.putInt("mmdvm_txlvl", mmdvmTxLevel), "mmdvm_txlvl");

  // ArduinoOTA Settings
  nvsCheck(preferences.putBool("ota_en", arduinoOtaEnabled), "ota_en");
  nvsPutString("ota_pass", arduinoOtaPassword);
  nvsCheck(preferences.putInt("ota_port", arduinoOtaPort), "ota_port");
  nvsCheck(preferences.putBool("fw_banner", fwBannerEnabled), "fw_banner");
  nvsCheck(preferences.putUChar("fw_chk_h", fwCheckHours), "fw_chk_h");

  // ESP-NOW Settings
  nvsCheck(preferences.putBool("espnow_sender", espnowSenderEnabled), "espnow_sender");
  nvsPutString("espnow_mac", espnowReceiverMac);
  nvsCheck(preferences.putBool("espnow_debug", espnowDebug), "espnow_debug");
  nvsCheck(preferences.putBool("espnow_dmr", espnowDmrEnabled), "espnow_dmr");
  nvsCheck(preferences.putBool("espnow_pocsag", espnowPocsagEnabled), "espnow_pocsag");
  nvsCheck(preferences.putUChar("espnow_dmrhops", espnowDmrHops), "espnow_dmrhops");
  nvsPutString("espnow_coord", espnowCoordinator);
  nvsPutString("mesh_home_name", meshHomeName);
  nvsPutString("mesh_home_salt", meshHomeSalt);
  nvsPutString("mesh_home_key", meshHomeKey);
  nvsCheck(preferences.putBool("mesh_home_ntf", meshHomeNotice), "mesh_home_ntf");
  nvsCheck(preferences.putBool("mesh_ch1_ntf", meshCh1Notice), "mesh_ch1_ntf");

  nvsCheck(preferences.putBool("initialized", true), "initialized");
  preferences.end();
  // Unchanged values are not written: ESP-IDF NVS compares before writing (no flash wear at boot)
  if (settingsSaveFailures == 0)
    addLogMessage("[Settings] NVS up to date");
  else
    addLogMessage("[Settings] ERROR: " + String(settingsSaveFailures) + " setting(s) could not be saved, first: " +
                  settingsSaveFailedKey + " (NVS full?)");
}

/*
 * The Wi-Fi driver stores its own copy of the last network (SSID, password, AP info) in the
 * nvs.net80211 namespace, about 64 NVS entries, while the firmware already keeps its own list.
 * With WiFi.persistent(false) it is no longer written; erase what older versions left there.
 */
static void nvsDropWifiDriverCopy()
{
  nvs_iterator_t it = nullptr;
  bool any = nvs_entry_find(NVS_DEFAULT_PART_NAME, "nvs.net80211", NVS_TYPE_ANY, &it) == ESP_OK;
  nvs_release_iterator(it);
  if (!any) return;
  nvs_handle_t h;
  if (nvs_open("nvs.net80211", NVS_READWRITE, &h) != ESP_OK) return;
  if (nvs_erase_all(h) == ESP_OK && nvs_commit(h) == ESP_OK)
    addLogMessage("[Settings] Freed the Wi-Fi driver's copy of the network (NVS)");
  nvs_close(h);
}

/*
 * Arduino Setup - Initialize all system modules
 */
void setup()
{
#if BOARD_HAS_TFT
  tftReleaseSleepPins();             // woken by a button after Switch off / an empty battery
#endif
  Serial.begin(115200);
  delay(1000);

  // Initialize logger first to capture all messages
  initLogger();

  addLogMessage("");
  addLogMessage("==========================================");
  addLogMessage("ESP32 MMDVM Web Server - Modular RTOS");
  logOriginBanner();
  addLogMessage("==========================================");

  // HTTPS (mbedTLS) buffers in PSRAM, before any network connection is made
  initTlsPsram();
#if HEAP_DEBUG
  heapDebugInit();
#endif
  addLogMessage("");

  // Mount internal flash filesystem (LittleFS) for config snapshots.
  // Format on first use if not yet initialised; uses the 'spiffs' partition.
  if (!LittleFS.begin(true)) {
    addLogMessage("[LittleFS] Mount failed — internal flash snapshots unavailable");
  } else {
    addLogMessage("[LittleFS] Mounted (" + String(LittleFS.totalBytes() / 1024) + " KB total, " +
                  String((LittleFS.totalBytes() - LittleFS.usedBytes()) / 1024) + " KB free)");
  }

  // "Clean start" requested from the Admin page: erase the complete NVS before anything uses it
  nvsCleanStartIfRequested();

  // The firmware keeps its own Wi-Fi list: the driver must not store a second copy in NVS
  WiFi.persistent(false);
  nvsDropWifiDriverCopy();

  // Load settings from NVS (or defaults on first boot)
  loadSettings();
  // Multi-mode core: pick the active voice mode (NVS) and set the mode flags to match (src/mmdvm/MODES.md)
  mmdvmModeBoot();
  // Write keys that are missing in NVS (new firmware version, first boot). Unchanged values are
  // skipped by ESP-IDF NVS itself (it compares before writing), so this causes no flash wear.
  saveSettings();

  addLogMessage("[Setup] Starting system modules...");
  // addLogMessage("");

  // Initialize firmware versions
  initFirmwareVersions();
  addLogMessage("[Setup] Firmware version: " + firmwareVersion);
  addLogMessage("[Setup] Board: " + String(BOARD.name) + " (" + String(BOARD.id) + ")");

  // Serial task: Improv Wi-Fi (web flasher "connect to Wi-Fi" step) + hidden origin command.
  // Early, so the web flasher finds it within its wait time after flashing.
  initImprovTask();

  // Display task: OLED or TFT, depending on the board profile.
  // The board check keeps the pins of other hardware safe (e.g. no I2C on TFT bus pins).
  if (oledEnabled && BOARD.display == BoardDisplay::OledSsd1306I2c)
  {
    addLogMessage("[Setup] OLED enabled - initializing OLED display");
    initOledTask();
  }
#if BOARD_HAS_TFT
  addLogMessage("[Setup] TFT display - initializing TFT task");
  initTftTask();
#endif

  // LED status indicator task (not on boards without a status LED, e.g. GPIO 38 = backlight)
  if (LED_PIN >= 0)
  {
    addLogMessage("[Setup] Initializing LED task");
    initLedTask();
  }

  // Initialize WiFi task
  addLogMessage("[Setup] Initializing WiFi task");
  initWiFiTask();
  // An update that failed for lack of memory is downloaded now, before DMR, the modem and the web
  // server start (restarts into the new firmware on success), see system_fwupdate.h
  fwBootUpdate();

  // Optionally initialize Ethernet (can run alongside WiFi)
  if (ethEnabled && BOARD.hasEthernet)
  {
    addLogMessage("[Setup] Ethernet enabled - will connect in parallel with WiFi");
    initEthTask();
  }

  // Initialize WireGuard VPN (if enabled)
  if (wgEnabled)
  {
    addLogMessage("[Setup] WireGuard enabled - initializing WireGuard VPN");
    initWireguardTask();
  }

  // Initialize Telegram task only if enabled at boot (can also be started on-demand via web UI)
  if (telegramEnabled)
  {
    addLogMessage("[Setup] Initializing Telegram task");
    initTelegramTask();
  }

  // Initialize MQTT client (if enabled)
  if (mqttEnabled)
  {
    addLogMessage("[Setup] MQTT enabled - initializing MQTT client");
    initMqttTask();
  }
  // Initialize ArduinoOTA task (if enabled)
  if (arduinoOtaEnabled)
  {
    addLogMessage("[Setup] ArduinoOTA enabled - initializing ArduinoOTA task");
    initArduinoOtaTask();
  }
  if (espnowSenderEnabled || dmrServerEspNow || pocsagServerEspNow)
  {
    addLogMessage("[Setup] UniversalMesh enabled (sender=" +
                  String(espnowSenderEnabled ? "yes" : "no") +
                  " dmr-relay=" + String(dmrServerEspNow ? "yes" : "no") +
                  " pocsag-relay=" + String(pocsagServerEspNow ? "yes" : "no") + ")");
    initEspNow();
    // ESP-NOW discovery responder — always active so transmitters can find this device
    initEspNowDiscovery();
  }
  // Initialize NTP time synchronization
  if (ntpEnabled)
  {
    addLogMessage("[Setup] Initializing NTP time sync");
    initNtpTask();
  }

  // Web server task
  addLogMessage("[Setup] Initializing Web Server task");
  initWebServerTask();

  // Initialize SD Card (if enabled)
  if (sdcardEnabled && BOARD.hasSdCard)
  {
    addLogMessage("[Setup] SD Card enabled - initializing SD Card");
    initSdCardTask();
  }

  // Sensor monitoring task
  // addLogMessage("[Setup] Initializing Sensor task");
  // initSensorTask();

  // Initialize MMDVM Modem BEFORE protocol tasks
  // addLogMessage("");
  addLogMessage("[Setup] Initializing MMDVM Modem...");
  initModemTask();

  // Wait for modem to be ready (max 10 seconds)
  addLogMessage("[Setup] Waiting for modem initialization...");
  int modemWaitCount = 0;
  while (!mmdvmReady && modemWaitCount < 100)
  {
    vTaskDelay(100 / portTICK_PERIOD_MS);
    modemWaitCount++;
  }

  if (mmdvmReady && modemPresent)
  {
    addLogMessage("[Setup] MMDVM Modem ready!");
  }
  else if (mmdvmReady)
  {
    addLogMessage("[Setup] No modem found - running without RF (network, display and web interface work)");
  }
  else
  {
    addLogMessage("[Setup] WARNING: Modem not ready, continuing anyway...");
  }

  // Initialize MMDVM protocol tasks (based on NVS settings)
  // addLogMessage("");
  addLogMessage("[Setup] Initializing MMDVM Protocol Tasks...");

  // DMR task always runs: it parks itself while another mode is active, so switching modes needs
  // no reboot. The mode core runs YSF and switches between the modes (src/mmdvm/MODES.md).
  initDmrTask();
  initDmrLookupTask();
  initModeCore();

  if (modeDstarEnabled)
  {
    initDstarTask();
  }

  if (modeP25Enabled)
  {
    initP25Task();
  }

  if (modeNxdnEnabled)
  {
    initNxdnTask();
  }

  // POCSAG TX task — only if POCSAG mode is enabled
  if (modePocsagEnabled) {
    initPocsagTask();

    // DAPNET network client — only if DAPNET is also enabled
    if (dapnetEnabled) {
      initDapnetTask();
    }
  }

  addLogMessage("[Setup] All system modules initialized!");
  addLogMessage("[Setup] RTOS scheduler managing all tasks");
  initPower();
  addLogMessage("[Setup] --- System is up and running ---");
  HEAP_MARK("setup done");
}

/*
 * Arduino Loop - EMPTY!
 *
 * This is the beauty of RTOS:
 * No complex loop with millis() checks, no state machines, no blocking delays!
 * The RTOS scheduler handles everything automatically.
 *
 * In a plain loop, this would be filled with:
 * - if (millis() - lastWiFiCheck > 5000) { checkWiFi(); }
 * - if (millis() - lastLedToggle > 1000) { toggleLED(); }
 * - server.handleClient();
 * - etc...
 *
 * And if WiFi reconnection blocks, EVERYTHING stops!
 */
void loop()
{
  // RTOS tasks do all the work.
  // This loop is actually part of the "idle" task.
  // (Serial input: Improv Wi-Fi + hidden origin command are handled by the serial task, system_improv.cpp)
  powerTick();
  // Free memory in the log every 5 min (and 1 min after boot), so a slow leak shows as a trend before it
  // ends in a reboot. Largest block: a download needs one piece of ~16 KB for TLS (system_dirgate.cpp).
  static unsigned long lastHeapLog = 0;
  static bool firstHeapLog = true;
  if (firstHeapLog ? millis() >= 60000UL : millis() - lastHeapLog >= 5UL * 60000UL) {
    firstHeapLog = false;
    lastHeapLog = millis();
    addLogMessage("[System] Memory: " + String(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024) + " KB free, lowest " +
                  String(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024) + " KB, largest block " +
                  String(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) / 1024) + " KB, PSRAM " +
                  String(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024) + " KB free");
  }
  vTaskDelay(1000 / portTICK_PERIOD_MS);
}
