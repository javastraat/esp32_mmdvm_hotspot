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
 * ESP32 RTOS MMDVM Configuration
 * Place all configuration parameters here
 */

#ifndef CONFIG_H
#define CONFIG_H

// Firmware version: in include/version.h (only system_firmware.cpp includes it, so a version
// change does not recompile everything that includes this file)

// ========================================
// Default User Settings
// ========================================
// Default callsign
#define DMR_CALLSIGN "N0CALL"
// Default DMR ID (not used in this demo, but can be implemented in the future)
#define DMR_ID 1234567
// DMR SSID for owner callsign in owner.txt
#define DMR_SSID 0

// ========================================
// NETWORK CONFIGURATION
// ========================================

// ===== WiFi Configuration =====
#define WIFI_SLOT_LABEL "Default"       // WiFi Slot Label
#define WIFI_SSID ""             // Your WiFi SSID (empty = set it via the web flasher, setup AP or web UI)
#define WIFI_PASSWORD "" // Your WiFi password

#define WIFI_SLOT1_LABEL "Home" // WiFi Slot 1 Label
#define WIFI_SSID1 ""           // Your WiFi SSID
#define WIFI_PASSWORD1 ""       // Your WiFi password

#define WIFI_SLOT2_LABEL "Mobile" // WiFi Slot 2 Label
#define WIFI_SSID2 ""             // Your WiFi SSID
#define WIFI_PASSWORD2 ""         // Your WiFi password

#define WIFI_SLOT3_LABEL "Work" // WiFi Slot 3 Label
#define WIFI_SSID3 ""           // Your WiFi SSID
#define WIFI_PASSWORD3 ""       // Your WiFi password

#define WIFI_SLOT4_LABEL "Friends" // WiFi Slot 4 Label
#define WIFI_SSID4 ""              // Your WiFi SSID
#define WIFI_PASSWORD4 ""          // Your WiFi password

#define WIFI_SLOT5_LABEL "Other" // WiFi Slot 5 Label
#define WIFI_SSID5 ""            // Your WiFi SSID
#define WIFI_PASSWORD5 ""        // Your WiFi password

// WiFi Soft AP fallback - Starts if no WiFi/Ethernet after retries
#define WIFI_AP_SSID "MMDVM-Setup"
#define WIFI_AP_PASSWORD "mmdvm1234" // Min 8 characters
#define WIFI_AP_CHANNEL 1
#define WIFI_MAX_RETRIES 5 // Start AP after this many failed attempts

// Ethernet Configuration
#define ETH_ENABLED false // Set to true to enable Ethernet (can run alongside WiFi)
#define ETH_DEBUG false   // Set to true to enable Ethernet debug messages
#ifndef HEAP_DEBUG
#define HEAP_DEBUG false  // Set to true to log internal heap usage ("[HEAP]" lines), diagnostics only
#endif            // (or build the PlatformIO environment eth-elite-heapdebug)

// Fallback DNS Server (added after DHCP, used if primary DNS fails)
#define DNS_FALLBACK_ENABLED true
#define DNS_FALLBACK_IP "8.8.8.8" // Google DNS (or use "1.1.1.1" for Cloudflare)

// mDNS Settings
#define ENABLE_MDNS true           // Enable mDNS (find hotspot by hostname)
#define MDNS_HOSTNAME "esp32-mmdvm" // mDNS hostname

// NTP Time Synchronization Configuration
#define NTP_ENABLED true
#define NTP_SERVER "pool.ntp.org"    // NTP server (pool.ntp.org picks a nearby server worldwide)
#define NTP_GMT_OFFSET_SEC 3600      // GMT+1 (1 hour = 3600 seconds)
#define NTP_DAYLIGHT_OFFSET_SEC 0    // Daylight saving time offset in seconds
#define NTP_TIMEZONE "CET-1CEST,M3.5.0,M10.5.0/3" // POSIX time zone (Central Europe, summer time automatic);
                                                // "" = use the two offsets above. List: src/web/include/timezones.h
#define NTP_SYNC_INTERVAL_MS 3600000 // Sync every hour (3600000 ms)

// MQTT Configuration
#define MQTT_ENABLED false
#define MQTT_BROKER "10.0.0.1" // MQTT broker IP or hostname
#define MQTT_PORT 1883             // MQTT broker port (default: 1883)
#define MQTT_USER ""               // MQTT username (leave empty if no auth)
#define MQTT_PASSWORD ""           // MQTT password (leave empty if no auth)
// MQTT Client ID (will be generated using mDNS hostname for uniqueness)
//
// MQTT Topics
#define MQTT_STATUS_TOPIC "mmdvm/status"     // Topic for status messages
#define MQTT_LOGS_TOPIC "mmdvm/logs"         // Topic for log messages
#define MQTT_HARDWARE_TOPIC "mmdvm/hardware" // Topic for hardware info messages
#define MQTT_SUBSCRIBE_TOPIC "mmdvm/command" // Topic to subscribe to (leave empty to not subscribe)
#define MQTT_CMD_ANNOUNCE true               // Publish available commands on connect (set to false to disable)
#define MQTT_CMD_TOKEN ""                    // Command token for mqtt commands (

// System/Hardware Task Topics
#define MQTT_LOGGER_TASK_TOPIC "mmdvm/task/logger"
#define MQTT_OLED_TASK_TOPIC "mmdvm/task/oled"
#define MQTT_LED_TASK_TOPIC "mmdvm/task/led"
#define MQTT_WIFI_TASK_TOPIC "mmdvm/task/wifi"
#define MQTT_ETH_TASK_TOPIC "mmdvm/task/eth"
#define MQTT_ARDUINO_OTA_TASK_TOPIC "mmdvm/task/arduino_ota"
#define MQTT_NTP_TASK_TOPIC "mmdvm/task/ntp"
#define MQTT_MQTT_CLIENT_TASK_TOPIC "mmdvm/task/mqtt_client"
#define MQTT_WEB_SERVER_TASK_TOPIC "mmdvm/task/web_server"
#define MQTT_SD_CARD_TASK_TOPIC "mmdvm/task/sd_card"
#define MQTT_SENSOR_TASK_TOPIC "mmdvm/task/sensor" // For optional sensor task

// MMDVM/Protocol Task Topics
#define MQTT_MODEM_TASK_TOPIC "mmdvm/task/modem"
#define MQTT_DMR_TASK_TOPIC "mmdvm/task/dmr"
#define MQTT_DSTAR_TASK_TOPIC "mmdvm/task/dstar"
#define MQTT_YSF_TASK_TOPIC "mmdvm/task/ysf"
#define MQTT_P25_TASK_TOPIC "mmdvm/task/p25"
#define MQTT_NXDN_TASK_TOPIC "mmdvm/task/nxdn"
#define MQTT_POCSAG_TASK_TOPIC "mmdvm/task/pocsag"
#define MQTT_DAPNET_TASK_TOPIC "mmdvm/task/dapnet"
// WireGuard MQTT Task Topic
#define MQTT_WG_TASK_TOPIC "mmdvm/task/wireguard"
#define MQTT_112_FORWARD true                 // Default: publish UniversalMesh 112 messages on MQTT_MESH_112_TOPIC
#define MQTT_MESH_112_TOPIC "mmdvm/mesh/112"   // UniversalMesh 112 emergency messages (received and sent), JSON

// MQTT Settings
#define MQTT_SEND_HARDWARE_INFO 30  // Seconds between sending hardware info messages
#define MQTT_HARDWARE_INFO_LOG true // When true, exclude hardware info from serial log (reduce spam)

// Telegram Bot Configuration
#define TELEGRAM_ENABLED false
#define TELEGRAM_BOT_TOKEN ""          // Bot token from @BotFather
#define TELEGRAM_CHAT_ID ""            // Chat ID (user or group)
#define TELEGRAM_RIC_FORWARD_ENABLED false
#define TELEGRAM_112_FORWARD true    // Default: forward received UniversalMesh 112 messages to Telegram
#define TELEGRAM_RIC_LIST ""           // Comma-separated RICs to forward, e.g. "1234567,7654321"
#define TELEGRAM_RIC_COOLDOWN 60       // Minimum seconds between forwards per RIC

// WireGuard VPN Configuration
#define WG_ENABLED false
#define WG_LOCAL_IP "10.0.0.2"       // WireGuard interface IP address
#define WG_PRIVATE_KEY ""            // Device WireGuard private key (base64)
#define WG_PUBLIC_KEY ""             // Peer WireGuard public key (base64)
#define WG_ENDPOINT ""               // Server endpoint (IP or hostname)
#define WG_ENDPOINT_PORT 51820       // Server endpoint port
#define WG_DNS "10.0.0.1"           // DNS server for WireGuard
#define WG_ALLOWED_IPS "0.0.0.0/0"

// Web server port
#define WEB_ENABLED true
const int WEB_SERVER_PORT = 80;
#define WEB_USERNAME "admin"                             // Web interface username
#define WEB_PASSWORD "pi-star"                           // Default web interface password

// CW ID Configuration (for regulatory station identification)
#define CWID_ENABLED        false
#define CWID_INTERVAL_MIN   10             // Transmit every 10 minutes
#define CWID_AT_BOOT        false          // CW ID once at startup (only with a real callsign)

// ========================================
// DMR RELEVANT CONFIGURATION

// ===== DMR Configuration =====
// BrandMeister Servers
//#define DMR_SERVER "44.131.4.1"  // BrandMeister US
//#define DMR_SERVER "44.137.42.20"  // BrandMeister 2041
// #define DMR_SERVER "45.248.50.1"   // BrandMeister Australia
#define DMR_SERVER "api.brandmeister.network"  // Main BrandMeister hub
#define DMR_PORT 62031    // BrandMeister default port
#define DMR_SERVER2 ""     // Backup server on the same network (same port and password), "" = none

// Net->RF pacing. 1: send a frame only when the modem reports room in its DMR queue (GET_STATUS),
// like MMDVMHost (hasDMRSpace) and the factory firmware of the 1.9" TFT hotspot. 0: legacy fixed
// 55 ms timer - on busy talkgroups the modem went silent after a few minutes of unbroken TX (still
// "transmitting", no audio until a mode switch); modem-paced it held 6+ minutes (WorldNet 2026-12-12).
#ifndef DMR_TX_FLOW_CONTROL
#define DMR_TX_FLOW_CONTROL 1
#endif
#define DMR_LOCAL_PORT 0  // Local UDP port for hotspot (0 = ephemeral port for NAT compatibility)
// Your DMR credentials
#define DMR_PASSWORD "passw0rd"  // Your hotspot password from BrandMeister
//
#define DMR_HISTORY_SIZE 15               // Number of recent transmissions to display (shown on home page)
#define DMR_ACTIVITY_TIMEOUT 3000         // Timeout for active transmission display in milliseconds
#define DMR_USER_CACHE_SIZE 100            // Number of DMR user info lookups to cache
#define DMR_CALLSIGN_CACHE_SIZE 100        // Number of callsign lookups to cache
#define DMR_API_TIMEOUT 3000              // API request timeout in milliseconds
// #define DEBUG_DMR_LOOKUP                // Uncomment to log SQLite query strings (verbose)
// DMR Network Timing
#define DMR_LOGIN_TIMEOUT 10000          // Login timeout in milliseconds
#define DMR_LOGIN_MAX_RETRIES 3          // Max login retry attempts
#define DMR_KEEPALIVE_INTERVAL 5000      // Keepalive interval in milliseconds
#define DMR_MASTER_TIMEOUT 30000         // No packet from the master for this long = connection lost, reconnect
// ===== Hotspot Information =====
#define HOTSPOT_CALLSIGN DMR_CALLSIGN
#define HOTSPOT_SUFFIX "HS"      // Suffix for hotspot callsign
#define HOTSPOT_LATITUDE "0.0"     // Your latitude (decimal degrees)
#define HOTSPOT_LONGITUDE "0.0"    // Your longitude (decimal degrees)
#define HOTSPOT_HEIGHT 0         // Antenna height in meters
#define HOTSPOT_LOCATION "Home"  // Location description
#define HOTSPOT_DESCRIPTION "ESP32 MMDVM Hotspot"
#define HOTSPOT_URL ""                     // Default URL (empty)

// ===== DMR User Database API Settings =====
#define DMR_API_URL "https://radioid.net/api/dmr/user/?id="  // RadioID.net API endpoint
#define QRZ_LOOKUP_URL "https://www.qrz.com/db/"  // QRZ.com callsign lookup URL

// DMR Server Mode — set true on the remote node to receive from ESP-NOW instead of BrandMeister
#define DMR_SERVER_ESPNOW false

// ESP-NOW Configuration
#define ESPNOW_SENDER true                              // Compile-time: include ESP-NOW sender code
#define ESPNOW_RECEIVER false                           // Reserved for future receiver-side integration
#define ESPNOW_RECEIVER_MAC_STR "E4:B3:23:F1:42:B4"   // Default receiver MAC (stored in NVS, edit via web UI)
#define ESPNOW_DEBUG false                              // Default: suppress No ACK log spam
#define ESPNOW_DMR true
#define ESPNOW_POCSAG false
#define MESH_CH1_NOTICE true                            // Default: UniversalMesh Ch 1 messages show on the screen (112 always does)
#define ESPNOW_DMR_HOPS 0                               // Mesh hops for DMR (TTL): 0 = heard by every node in range, repeated by none

// Alternative APIs:
// #define DMR_API_URL "https://database.radioid.net/api/dmr/user/?id="  // Alternative RadioID mirror
// #define DMR_API_URL "https://ham-digital.org/api/dmr/user/?id="       // Ham-Digital.org API
// ========================================
//
// ========================================
// HARDWARE CONFIGURATION
// ========================================
// Default pins come from the board profile (src/boards/, selected in src/boards/board.h).
// The names below stay the same for the rest of the firmware. Actual pins are stored in NVS
// and can be changed in the web UI (Hardware Settings).
#include "src/boards/board.h"

// Built-in LED pin
const int LED_PIN = BOARD.ledPin;

// Button pin for OLED toggle
const int BUTTON_PIN = BOARD.buttonPin;

// OLED Configuration
#define OLED_ENABLED (BOARD.display == BoardDisplay::OledSsd1306I2c)  // default from the board profile
const int I2C_SDA_PIN = BOARD.i2cSdaPin;
const int I2C_SCL_PIN = BOARD.i2cSclPin;
const int OLED_I2C_ADDRESS = BOARD.oledI2cAddress; // I2C address for OLED display (0x3C or 0x3D)
const int OLED_WIDTH = BOARD.oledWidth;           // OLED display width
const int OLED_HEIGHT = BOARD.oledHeight;         // OLED display height

// SD Card Configuration
#define SDCARD_ENABLED (BOARD.hasSdCard)  // default from the board profile
#define SPI_MISO_PIN (BOARD.spiMisoPin)
#define SPI_MOSI_PIN (BOARD.spiMosiPin)
#define SPI_SCLK_PIN (BOARD.spiSclkPin)
#define SD_MISO_PIN SPI_MISO_PIN
#define SD_MOSI_PIN SPI_MOSI_PIN
#define SD_SCLK_PIN SPI_SCLK_PIN
#define SD_CS_PIN (BOARD.sdCsPin)

// Ethernet SPI Pins (W5500 module)
const int ETH_MISO_PIN = BOARD.ethMisoPin;
const int ETH_MOSI_PIN = BOARD.ethMosiPin;
const int ETH_SCLK_PIN = BOARD.ethSclkPin;
const int ETH_CS_PIN = BOARD.ethCsPin;
const int ETH_INT_PIN = BOARD.ethIntPin;
const int ETH_RST_PIN = BOARD.ethRstPin;
const int ETH_ADDR = BOARD.ethAddr;
const int ETH_CONNECT_TIMEOUT = 90000; // 90 seconds timeout for Ethernet connection

// ========================================
// MMDVM MODEM HARDWARE CONFIGURATION
// ========================================

// MMDVM Serial Communication (Serial2)
#define MMDVM_SERIAL_BAUD 115200
#define MMDVM_DEBUG false   // Log raw modem control commands + NAKs ("[MODEM-DBG]"), diagnostics only
const int MMDVM_RX_PIN = BOARD.mmdvmRxPin;       // ESP32 RX from MMDVM TX
const int MMDVM_TX_PIN = BOARD.mmdvmTxPin;       // ESP32 TX to MMDVM RX
const int MMDVM_BOOT_PIN = BOARD.mmdvmBootPin;   // BOOT0 pin for bootloader control
const int MMDVM_RESET_PIN = BOARD.mmdvmResetPin; // RESET pin for modem reset
const int MMDVM_ENC_A_PIN = BOARD.encoderAPin;   // rotary encoder A (-1 = no knob on this board)
const int MMDVM_ENC_B_PIN = BOARD.encoderBPin;   // rotary encoder B

// MMDVM Modem Firmware URLs
// 1.6.6 is built for the single MMDVM_HS_Hat with a 14.7456 MHz crystal; the newest for other modems is 1.6.1
#define MMDVM_FIRMWARE_SINGLE_V166_URL "https://github.com/javastraat/esp32_mmdvm_hotspot/raw/refs/heads/main/firmware/mmdvm/mmdvm_hs_hat_fw-v1.6.6.bin"
#define MMDVM_FIRMWARE_SINGLE_V161_URL "https://github.com/javastraat/esp32_mmdvm_hotspot/raw/refs/heads/main/firmware/mmdvm/mmdvm_hs_hat_fw.bin"
// The same, but the blinking service LED of the modem is always on / always off (14.7456 MHz, MMDVM_HS_Hat)
#define MMDVM_FIRMWARE_SINGLE_V161_LED_ON_URL "https://github.com/javastraat/esp32_mmdvm_hotspot/raw/refs/heads/main/firmware/mmdvm/mmdvm_hs_hat_fw-led-on.bin"
#define MMDVM_FIRMWARE_SINGLE_V161_LED_OFF_URL "https://github.com/javastraat/esp32_mmdvm_hotspot/raw/refs/heads/main/firmware/mmdvm/mmdvm_hs_hat_fw-led-off.bin"
#define MMDVM_FIRMWARE_DUAL_V161_URL "https://github.com/javastraat/esp32_mmdvm_hotspot/raw/refs/heads/main/firmware/mmdvm/mmdvm_hs_dual_hat_fw.bin"
#define MMDVM_FIRMWARE_SINGLE_V152_URL "https://github.com/javastraat/esp32_mmdvm_hotspot/raw/refs/heads/main/firmware/mmdvm/generic_gpio_fw152.bin"

// MMDVM Modem Configuration
const int MMDVM_WAKEUP_PIN = BOARD.mmdvmWakeupPin; // keeps modem awake (continuous UART activity required)
const int MMDVM_TX_DELAY = 20;    // TX delay (0-50)
const int MMDVM_RX_LEVEL = 128;   // RX level (0-255)
const int MMDVM_TX_LEVEL = 128;   // TX level (0-255)

// RF Configuration
#define MMDVM_RX_INVERT false   // RX signal inversion
#define MMDVM_TX_INVERT false   // TX signal inversion
#define MMDVM_PTT_INVERT false  // PTT signal inversion
#define MMDVM_RF_LEVEL 100      // RF output power percentage (0-100)


// Frequency Settings (for software-defined MMDVM hats)
#define MMDVM_FREQUENCY 434000000  // Frequency in Hz (e.g., 434 MHz)
#define MMDVM_TX_FREQ_OFFSET 0     // TX frequency correction in Hz (default; adjustable in Modem Settings)
#define MMDVM_RX_FREQ_OFFSET 0     // RX frequency correction in Hz (default; adjustable in Modem Settings)

// DMR Network Settings (can be overridden via web interface or NVS)
#define DMR_RX_FREQ 434000000 // RX Frequency in Hz (434 MHz)
#define DMR_TX_FREQ 434000000 // TX Frequency in Hz (434 MHz)
#define DMR_COLOR_CODE 1      // DMR Color Code (0-15)
#define DMR_RF_POWER 100      // RF power level (0-255, typically 100)

// POCSAG Settings
#define POCSAG_FREQUENCY 439987500 // POCSAG Frequency in Hz (434 MHz)
#define POCSAG_INVERT_POLARITY false // Set true to invert POCSAG frame polarity

// POCSAG API Rate Limiting
#define POCSAG_API_RATE_LIMIT     10     // max requests per window
#define POCSAG_API_RATE_WINDOW_MS 60000  // 60-second window

// DAPNET / POCSAG Network Settings
#define POCSAG_SERVER_ESPNOW false                       // true = receive POCSAG pages via ESP-NOW instead of DAPNET
#define DAPNET_ENABLED      false
#define DAPNET_SERVER       "dapnet.afu.rwth-aachen.de"
#define DAPNET_PORT         43434
#define DAPNET_NODE_CS      ""   // defaults to userCallsign at runtime
#define DAPNET_AUTH_KEY     ""
#define POCSAG_WHITELIST    ""
#define POCSAG_BLACKLIST    ""
#define POCSAG_CHINESE_PAGER false                      // true = YD/T 1053 text (GB2312 + SI/SO) for Chinese pagers

// HamPager — outgoing DAPNET messages via HTTP REST API (http://hampager.de)
#define HAMPAGER_USER       ""
#define HAMPAGER_PASSWORD   ""
#define HAMPAGER_TXG        "all"   // default transmitter group
#define HAMPAGER_URL        "http://hampager.de/api/calls"

// ========================================
// SD CARD DATABASE CONFIGURATION
// ========================================

// SD Card Database Settings
#define SDCARD_DATABASE_DIR "/database"
#define SDCARD_CSV_FILE "/database/radioid.csv"
#define SDCARD_SQLITE_FILE "/database/esp32_database.db"

// Database Download URLs
// Remote URLs for DMR database files
#define SDCARD_CSV_URL "https://raw.githubusercontent.com/DMR-Database/dmr-database-appdata/refs/heads/main/radioid.csv"
#define SDCARD_SQLITE_URL "https://raw.githubusercontent.com/DMR-Database/dmr-database-appdata/refs/heads/main/esp32_database.db"

// Local server for testing (uncomment to use):
// #define SDCARD_CSV_URL "http://192.168.2.173/dmr-database/radioid.csv"
// #define SDCARD_SQLITE_URL "http://192.168.2.173/dmr-database/esp32_database.db"

// ========================================
// WEB INTERFACE CONFIGURATION
// ========================================

// Footer Links Configuration
#define FOOTER_LINK1_TEXT "GitHub Project"
#define FOOTER_LINK1_URL "https://github.com/javastraat/esp32_mmdvm_hotspot"
#define FOOTER_LINK2_TEXT "DMR Database"
#define FOOTER_LINK2_URL "https://dmr-database.github.io"
#define FOOTER_LINK3_TEXT "einstein.amsterdam"
#define FOOTER_LINK3_URL "https://einstein.amsterdam"
#define FOOTER_LINK4_TEXT "pd8jo.nl"
#define FOOTER_LINK4_URL "https://pd8jo.nl"
// Copyright text
#define COPYRIGHT_TEXT "&copy; 2025-2026 PD2EMC & PD8JO" // Footer copyright text

// ========================================
// FIRMWARE OTA CONFIGURATION
// ========================================

// ArduinoOTA - Upload from Arduino IDE over network
#define ARDUINO_OTA_ENABLED true
#define ARDUINO_OTA_PASSWORD "mmdvm" // Leave empty for no password, or set like "admin"
#define ARDUINO_OTA_PORT 3232        // Default ArduinoOTA port

// OTA Update URLs
#define OTA_VERSION_URL "https://raw.githubusercontent.com/javastraat/esp32_mmdvm_hotspot/refs/heads/main/version.txt"
#define OTA_VERSION_BETA_URL "https://raw.githubusercontent.com/javastraat/esp32_mmdvm_hotspot/refs/heads/main/version_beta.txt"
#define OTA_UPDATE_URL "https://raw.githubusercontent.com/javastraat/esp32_mmdvm_hotspot/refs/heads/main/firmware/update.bin"
#define OTA_UPDATE_BETA_URL "https://raw.githubusercontent.com/javastraat/esp32_mmdvm_hotspot/refs/heads/main/firmware/update_beta.bin"

// #define OTA_VERSION_URL "http://192.168.2.220:3000/einstein/esp32-rtos-mmdvm/raw/branch/main/version.txt"
// #define OTA_VERSION_BETA_URL "http://192.168.2.220:3000/einstein/esp32-rtos-mmdvm/raw/branch/main/version_beta.txt"
// #define OTA_UPDATE_URL "http://192.168.2.220:3000/einstein/esp32-rtos-mmdvm/raw/branch/main/firmware/update.bin"
// #define OTA_UPDATE_BETA_URL "http://192.168.2.220:3000/einstein/esp32-rtos-mmdvm/raw/branch/main/firmware/update_beta.bin"


#define OTA_UPDATE_FACTORY_URL "https://raw.githubusercontent.com/javastraat/esp32_mmdvm_hotspot/refs/heads/main/firmware/factory-setup.bin"
#define OTA_FIRMWARE_BASE_URL "https://github.com/javastraat/esp32_mmdvm_hotspot/releases/download/"
#define OTA_FIRMWARE_FACTORY_URL "https://github.com/javastraat/esp32_mmdvm_hotspot/raw/refs/heads/main/firmware/factory/factory-setup.ino.bin"

// #define OTA_FIRMWARE_RTOS_URL "http://192.168.2.220:3000/einstein/esp32-rtos-mmdvm/raw/branch/main/firmware/update.bin"
// #define OTA_FIRMWARE_RTOS_URL_BETA "http://192.168.2.220:3000/einstein/esp32-rtos-mmdvm/raw/branch/main/firmware/update_beta.bin"
#define OTA_FIRMWARE_RTOS_URL "https://raw.githubusercontent.com/javastraat/esp32_mmdvm_hotspot/refs/heads/main/firmware/update.bin"
#define OTA_FIRMWARE_RTOS_URL_BETA "https://raw.githubusercontent.com/javastraat/esp32_mmdvm_hotspot/refs/heads/main/firmware/update_beta.bin"

// Update file for THIS board (online update + size check). ETH-Elite keeps the old names (existing
// devices fetch those); other boards have their own files. The version files are shared: all builds are
// made together by build-firmware.sh. Every build carries a board marker (src/system/fw_board_check.h),
// so a file for another board is refused before it is activated.
#if defined(BOARD_TDISPLAY_S3)
  #define OTA_BOARD_UPDATE_URL      "https://raw.githubusercontent.com/javastraat/esp32_mmdvm_hotspot/refs/heads/main/firmware/update_tft.bin"
  #define OTA_BOARD_UPDATE_BETA_URL "https://raw.githubusercontent.com/javastraat/esp32_mmdvm_hotspot/refs/heads/main/firmware/update_tft_beta.bin"
#elif defined(BOARD_TFT_COMMERCIAL)
  #define OTA_BOARD_UPDATE_URL      "https://raw.githubusercontent.com/javastraat/esp32_mmdvm_hotspot/refs/heads/main/firmware/update_tft_commercial.bin"
  #define OTA_BOARD_UPDATE_BETA_URL "https://raw.githubusercontent.com/javastraat/esp32_mmdvm_hotspot/refs/heads/main/firmware/update_tft_commercial_beta.bin"
#elif defined(BOARD_S3_OLED) && defined(BOARD_S3_OLED_8MB_OPI)
  #define OTA_BOARD_UPDATE_URL      "https://raw.githubusercontent.com/javastraat/esp32_mmdvm_hotspot/refs/heads/main/firmware/update_s3_oled_8mb_opi.bin"
  #define OTA_BOARD_UPDATE_BETA_URL "https://raw.githubusercontent.com/javastraat/esp32_mmdvm_hotspot/refs/heads/main/firmware/update_s3_oled_8mb_opi_beta.bin"
#elif defined(BOARD_S3_OLED) && defined(BOARD_S3_OLED_8MB)
  // NOT the same file as the 16 MB build: PlatformIO's flash-size setting changes compiled
  // ESP-IDF flash/cache driver code, not just upload metadata (confirmed 2026-12-07) - the two
  // flash sizes need their own OTA files, they are not byte-compatible.
  #define OTA_BOARD_UPDATE_URL      "https://raw.githubusercontent.com/javastraat/esp32_mmdvm_hotspot/refs/heads/main/firmware/update_s3_oled_8mb.bin"
  #define OTA_BOARD_UPDATE_BETA_URL "https://raw.githubusercontent.com/javastraat/esp32_mmdvm_hotspot/refs/heads/main/firmware/update_s3_oled_8mb_beta.bin"
#elif defined(BOARD_S3_OLED) && defined(BOARD_S3_OLED_16MB_OPI)
  #define OTA_BOARD_UPDATE_URL      "https://raw.githubusercontent.com/javastraat/esp32_mmdvm_hotspot/refs/heads/main/firmware/update_s3_oled_16mb_opi.bin"
  #define OTA_BOARD_UPDATE_BETA_URL "https://raw.githubusercontent.com/javastraat/esp32_mmdvm_hotspot/refs/heads/main/firmware/update_s3_oled_16mb_opi_beta.bin"
#elif defined(BOARD_S3_OLED)
  #define OTA_BOARD_UPDATE_URL      "https://raw.githubusercontent.com/javastraat/esp32_mmdvm_hotspot/refs/heads/main/firmware/update_s3_oled_16mb.bin"
  #define OTA_BOARD_UPDATE_BETA_URL "https://raw.githubusercontent.com/javastraat/esp32_mmdvm_hotspot/refs/heads/main/firmware/update_s3_oled_16mb_beta.bin"
#else
  #define OTA_BOARD_UPDATE_URL      OTA_UPDATE_URL
  #define OTA_BOARD_UPDATE_BETA_URL OTA_UPDATE_BETA_URL
#endif



#define OTA_TIMEOUT 30000 // 30 seconds timeout for OTA downloads

// Logger Configuration
#define LOG_BUFFER_SIZE 50      // Number of log lines to keep
#define LOG_LINE_MAX_LENGTH 128 // Max characters per line

// ========================================
// MMDVM PROTOCOL CONFIGURATION
// ========================================

// Multi-Protocol Support
// Enable/disable protocols (requires appropriate MMDVM firmware)
// These are default values - can be changed via web interface
#define DEFAULT_MODE_DMR false    // DMR mode (functional) - OFF by default, enable via web interface
#define DEFAULT_MODE_DSTAR false  // D-Star mode (not yet implemented)
#define DEFAULT_MODE_YSF false    // YSF/Fusion mode (not yet implemented)
#define DEFAULT_MODE_P25 false    // P25 mode (not yet implemented)
#define DEFAULT_MODE_NXDN false   // NXDN mode (not yet implemented)
#define DEFAULT_MODE_M17 false    // M17 mode (needs MMDVM_HS 1.6+), src/mmdvm/mmdvm_m17.cpp
#define DEFAULT_MODE_POCSAG false // POCSAG paging mode (not yet implemented)

// ========================================
// RTOS TASK CONFIGURATION
// ========================================

// Task priorities (0-24, higher = more priority)
const int WIFI_TASK_PRIORITY = 2;
const int ETH_TASK_PRIORITY = 2;
const int WEBSERVER_TASK_PRIORITY = 2;
const int SDCARD_TASK_PRIORITY = 2;
const int OLED_TASK_PRIORITY = 1;
const int LED_TASK_PRIORITY = 1;
const int SENSOR_TASK_PRIORITY = 1;
const int NTP_TASK_PRIORITY = 1;
const int MQTT_TASK_PRIORITY = 1;
const int ARDUINO_OTA_TASK_PRIORITY = 1;
const int MODEM_TASK_PRIORITY = 5; // Very high priority - modem must be responsive
// WireGuard Task Settings
const int WG_TASK_PRIORITY = 1;
const int TELEGRAM_TASK_PRIORITY = 1;
const int TELEGRAM_TASK_STACK = 8192; // Needs extra headroom for TLS stack

// MMDVM Protocol task priorities
const int MMDVM_DMR_PRIORITY = 3; // High priority - real-time protocol
const int MMDVM_DSTAR_PRIORITY = 3;
const int MMDVM_YSF_PRIORITY = 3;
const int MMDVM_P25_PRIORITY = 3;
const int MMDVM_NXDN_PRIORITY = 3;
const int MMDVM_POCSAG_PRIORITY = 2; // Lower - paging is less time-critical

// Task stack sizes (words - 1 word = 4 bytes on ESP32)
// e.g., 10000 words = 40KB actual stack
const int WIFI_TASK_STACK = 7000;    // measured ~2.7 KB used (2026-12-04)
const int ETH_TASK_STACK = 10000;
const int WEBSERVER_TASK_STACK = 10000;
const int SDCARD_TASK_STACK = 6000;  // measured ~2.7 KB used (2026-12-04)
const int OLED_TASK_STACK = 5000;    // measured ~2.2 KB used, DMR off (2026-12-04)
const int LED_TASK_STACK = 3072;     // in PSRAM; 2000 left only 196 bytes (2026-12-29)
const int SENSOR_TASK_STACK = 4000;
const int NTP_TASK_STACK = 4096;
const int MQTT_TASK_STACK = 4096;
const int ARDUINO_OTA_TASK_STACK = 4096;
const int MODEM_TASK_STACK = 8000;   // measured ~2.2 KB used incl. init, DMR off (2026-12-04)
// WireGuard Task Settings
const int WG_TASK_STACK = 8192;

// MMDVM Protocol task stack sizes (words)
const int MMDVM_DMR_STACK = 12000;
const int MMDVM_DSTAR_STACK = 8000;
const int MMDVM_YSF_STACK = 8000;
const int MMDVM_P25_STACK = 8000;
const int MMDVM_NXDN_STACK = 8000;
const int MMDVM_POCSAG_STACK = 6000;
const int MMDVM_DAPNET_PRIORITY = 1; // Low - network IO, not time-critical
const int MMDVM_DAPNET_STACK = 6144; // Extra headroom for mbedTLS HMAC-MD5

// Task timing intervals (milliseconds)
const int WIFI_CONNECT_TIMEOUT = 15000; // WiFi connection timeout (30 seconds)
const int WIFI_CHECK_INTERVAL = 5000;
const int ETH_CHECK_INTERVAL = 5000;
const int SDCARD_CHECK_INTERVAL = 60000; // Check SD card status every 60 seconds
const int OLED_UPDATE_INTERVAL = 1000;
const int LED_ON_TIME = 200;
const int LED_OFF_TIME = 800;
const int SENSOR_READ_INTERVAL = 2000;
const int MQTT_RECONNECT_INTERVAL = 5000; // MQTT reconnect attempt interval

#endif // CONFIG_H
