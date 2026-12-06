# ESP32 MMDVM Hotspot

### Commercial Use, Licensing & A Note to Device Manufacturers

**Nice device, not-so-nice story behind it.**

It is disappointing to see my software being used in commercially sold devices without anyone ever taking the time to contact me.

The manufacturer took my software, put it on their hardware and started selling it as part of a commercial product. Yet, apparently, they couldn't even be bothered to host and maintain their own firmware update files. Instead, their devices were pulling firmware updates directly from my original GitHub repository.

This creates a problem for customers: try updating the device, and you may find that it no longer works as expected. My original firmware was never developed for the ST7789 display used in these devices, and does not provide proper support for that hardware.

If your firmware gets corrupted or you need to investigate the alternative firmware developed for this hardware, you can find it here:

https://github.com/fernandofatech/esp32-mmdvm-tft-firmware-fabrica

*(A backup of the seller's factory firmware, shared by a fellow radio amateur to help owners recover their devices. It was not made by us and is not supported by us.)*

The original project and source code can be found here:

https://github.com/javastraat/esp32_mmdvm_hotspot

**A missed opportunity for collaboration**

What makes this particularly unfortunate is that this could have been handled very differently.

Whoever developed and manufactures these devices could simply have contacted me. We could have discussed a commercial licensing agreement, potentially arranged exclusive rights, and worked together to adapt and improve the software specifically for their hardware.

Imagine what we could have achieved by working together. We could have made this one of the greatest DMR hotspot products available.

I created this software because I love DMR, amateur radio and our hobby. This project has always been about contributing something useful to the amateur radio community, not about making money.

**My licensing position remains simple:**

- The original software remains free for licensed amateur radio operators to use.
- Commercial use, redistribution and integration into products for sale require a separate agreement with me, subject to the project license (see [LICENSE](LICENSE)).
- I am open to discussing commercial licensing, cooperation and even exclusive arrangements.
- I want to see this project grow, but I also believe that the people putting their time and effort into developing software deserve recognition and respect.

Until I have properly adapted, improved and tested the firmware for the ST7789-based hardware, I cannot guarantee that the original software will work on these commercially sold devices.

**The door is still open.**

I would genuinely welcome a conversation with the manufacturer. There is still an opportunity to turn this situation into something positive and build a fantastic product together.

73 and keep the spirit of amateur radio alive!

**PD2EMC**

#### Commercially sold devices seen on YouTube

These videos show ESP32 MMDVM hotspots (1.9" LCD / ST7789) that run a modified version of this software and are sold without our permission:

- [New ESP32 MMDVM Hotspot](https://www.youtube.com/watch?v=LwIYA7dw45U) — HamTech M0FXB
- [New ESP32 MMDVM Hotspot](https://www.youtube.com/watch?v=-me04dVFnAc) — HamTech M0FXB
- [ESP32 MMDVM HOPTSPOT](https://www.youtube.com/watch?v=Fb3lHycx_xw) — HamTech M0FXB

*We do not endorse, sell or support these devices, and we have no connection to the purchase links in the video descriptions. Do not use the firmware update in the web interface on these devices: it installs the official OLED firmware, and the display will stop working. Black screen? How to flash the official firmware for this screen over USB: [FLASH-TFT.md](FLASH-TFT.md), or use the [web flasher](https://javastraat.github.io/esp32_mmdvm_hotspot/).*

---

<p align="center">
  <img src="images/esp32-mmdvm-logo.png" alt="ESP32 MMDVM Hotspot Logo" width="200"/>
</p>

A FreeRTOS-based ESP32 firmware for a multi-mode digital voice modem hotspot. Designed for amateur radio operators, it currently supports DMR (network→RF transmit), POCSAG, and DAPNET, with a responsive web interface, MQTT integration, WireGuard VPN, SD card database support, and over-the-air firmware updates.


## Current Firmware Version

| Channel | Version |
|---------|---------|
| Stable  | `20260301_ESP32` |
| Beta    | `20260301_ESP32_BETA` |


## Implemented Modes

| Mode | Status | Notes |
|------|--------|-------|
| **DMR** | ⚠️ Partial | Network→RF TX working. RF→Network RX is work in progress. |
| **POCSAG** | ✅ Implemented | RF paging transmitter, queue management, whitelist/blacklist |
| **DAPNET** | ✅ Implemented | TCP paging network, message history, RIC filtering |
| D-Star | ❌ Not in firmware | Framework stub only |
| YSF (System Fusion) | ❌ Not in firmware | Framework stub only |
| P25 | ❌ Not in firmware | Framework stub only |
| NXDN | ❌ Not in firmware | Framework stub only |


## Features

### Radio & Protocols


### Network Connectivity


### Time & Synchronisation


### Web Interface


### MQTT Integration


### Firmware Updates


### Storage


### Display & Indicators


### Monitoring & Logging


### Configuration Management



## Hardware Requirements



## Default Pin Configuration

| Function | Pin | Notes |
|----------|-----|-------|
| MMDVM TX | 43 | UART to modem |
| MMDVM RX | 44 | UART from modem |
| MMDVM Boot | 4 | Bootloader trigger |
| MMDVM Reset | 13 | Hard reset |
| OLED SDA | 17 | I2C data |
| OLED SCL | 18 | I2C clock |
| LED | 38 | Status indicator |
| Button | 0 | OLED toggle |
| SD MISO | 9 | SPI |
| SD MOSI | 11 | SPI |
| SD SCLK | 10 | SPI |
| SD CS | 12 | SPI |
| ETH MISO | 47 | W5500 SPI |
| ETH MOSI | 21 | W5500 SPI |
| ETH SCLK | 48 | W5500 SPI |
| ETH CS | 45 | W5500 SPI |
| ETH INT | 14 | W5500 interrupt |

All pins are configurable via the web interface.

Full pinouts, hardware details and the GPIO comparison with the commercially sold 1.9" TFT version: see [HARDWARE.md](HARDWARE.md).

## Default Credentials

| Setting | Default |
|---------|---------|
| Web username | `admin` |
| Web password | `pi-star` |
| WiFi AP SSID | `MMDVM-Setup` |
| WiFi AP password | `mmdvm1234` |
| ArduinoOTA password | `mmdvm` |
| DMR callsign | `N0CALL` |
| DMR ID | `1234567` |


## Getting Started

1. Flash the firmware to your ESP32
2. Connect to the `MMDVM-Setup` WiFi access point (password: `mmdvm1234`)
3. Open a browser and navigate to `http://192.168.4.1`
4. Log in with `admin` / `pi-star`
5. Go to **Network → WiFi** and configure your home WiFi credentials
6. Go to **Modes → DMR** and set your callsign and DMR ID
7. Go to **Mode Select** and enable DMR
8. Reboot — the hotspot will connect to BrandMeister


## Web Interface Pages

| Page | URL | Description |
|------|-----|-------------|
| Home | `/` | Overview and first-time setup wizard |
| Status | `/system-status` | System metrics, network, modem, MQTT, WireGuard |
| Settings | `/system-settings` | Settings menu aggregator |
| Mode Select | `/mode-select` | Enable / disable radio protocols |
| DMR | `/mode-dmr` | Callsign, DMR ID, SSID, server, frequencies, color code |
| POCSAG / DAPNET | `/mode-pocsag` | Frequency, DAPNET server/auth, RIC, whitelist/blacklist |
| D-Star | `/mode-dstar` | Placeholder — not yet implemented |
| YSF | `/mode-ysf` | Placeholder — not yet implemented |
| P25 | `/mode-p25` | Placeholder — not yet implemented |
| NXDN | `/mode-nxdn` | Placeholder — not yet implemented |
| WiFi | `/system-wifi` | 6-slot credential management, AP settings, WiFi scan |
| Firmware | `/system-firmware` | OTA download/flash for ESP32 and modem |
| Admin | `/system-admin` | Logs, factory reset, service restart, reboot |
| MQTT | `/system-mqtt` | Broker, auth, topics, hardware interval, command token |
| WireGuard | `/system-wireguard` | Keys, endpoint, DNS, allowed IPs |
| SD Card | `/system-sdcard` | Status, database download/sync, file browser |
| Serial Monitor | `/system-serialmonitor` | MMDVM UART settings, baud rate, pins |
| System Info | `/system-info` | Chip model, memory, partitions |
| RF Settings | `/settings-mmdvm` | RX/TX frequency, color code, RF power, CW ID |


## MQTT Commands

When MQTT is enabled the device subscribes to the configured command topic. **A token is always required** — commands without a valid token are rejected. Configure a token under **System → MQTT → Command Token**.

```json
{"cmd": "reboot", "token": "your_token"}
{"cmd": "get_hardware", "token": "your_token"}
{"cmd": "get_status", "token": "your_token"}
```

| Command | Description |
|---------|-------------|
| `reboot` | Restart the ESP32 immediately |
| `get_hardware` | Publish hardware info JSON to the hardware topic |
| `get_status` | Publish `{"status":"online","uptime_seconds":N}` to the status topic |

On connect the device publishes an announce message listing all available commands and confirming that a token is required.


## RTOS Architecture

The firmware runs on FreeRTOS with tasks pinned to specific cores:


A separate low-priority **DMR Database** task runs on Core 0 and performs blocking SQLite / HTTP lookups asynchronously so DMR keepalives are never delayed.


## Configuration

Settings are stored in NVS (Non-Volatile Storage) and persist across reboots. Compile-time defaults live in `include/config.h`. Priority order:

1. NVS (set via web interface or config import)
2. `config.h` defaults (compile-time fallback)

Configuration can be exported as a `key=value` text file and re-imported, or saved as named snapshots on SD card or LittleFS.


## License

**Amateur Radio Non-Commercial License** — Copyright (c) 2025-2026 PD2EMC and PD8JO.

- **Free for every licensed radio amateur** to use, study, modify and share, non-commercially.
- **Keep the credits:** PD2EMC & PD8JO must stay credited, and modified versions are shared under the same license, with source.
- **No commercial use without our written consent.** This includes selling the software, and selling hotspots or other hardware with it installed, by any manufacturer, seller or distributor, in any country or marketplace.

Full terms: [LICENSE](LICENSE). Third-party components (MMDVM modem firmware, WireGuard and others) keep their own licenses: see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

For commercial licensing, contact the authors.
 # ESP32 MMDVM Hotspot

 A modular, web-configurable, multi-mode digital voice and paging hotspot for amateur radio, built on ESP32 with FreeRTOS. Supports DMR, D-STAR, YSF, P25, NXDN, POCSAG, DAPNET, MQTT, WireGuard VPN, and more.

 ## Project Overview

 - **Platform:** ESP32 (FreeRTOS, Arduino framework)
 - **Web UI:** Responsive, modern interface for configuration, monitoring, and management
 - **Storage:** Internal flash (LittleFS) and SD card support
 - **Firmware Updates:** OTA for both ESP32 and MMDVM modem
 - **Security:** WireGuard VPN, user authentication

 ## Main Folders (excluding legacy, Python, and shell scripts)

 ### src/web/pages/

 #### Pages (UI Screens)
 - **main.h**: Main dashboard and landing page. Shows callsign, device hostname, feature highlights, and setup wizard for first-time users.
 - **system_files.h**: System Files page. File browsers for LittleFS and SD card, bootlogos installer, and file management tools.
 - **system_status.h**: System Status page. Live status cards for station info, WiFi, Ethernet, MMDVM hardware, and more.
 - **system_info.h**: System Information page. Hardware, firmware, memory, and task details.
 - **system_hardware.h**: Hardware Settings page. Configure GPIO pins, OLED, SD card, and save/reboot controls.
 - **mode_*.h, service_*.h**: Additional pages for each digital mode and service (DMR, D-STAR, YSF, P25, NXDN, POCSAG, DAPNET, MQTT, Telegram, WireGuard).

 #### Cards (Dashboard/Info Cards)
 - **Main Page**: "On Air" status, Last 15 Calls, DAPNET Messages, POCSAG Queue.
 - **System Files**: LittleFS File Browser, SD Card Browser, Bootlogos Installer.
 - **System Status**: Station Information, WiFi Status, Ethernet Status, MMDVM Hardware Status.
 - **System Info**: System Hardware, Memory, Task Stack Usage, All Tasks.
 - **System Hardware**: LED & Button Settings, OLED Settings, SD Card Settings.

 ### Source code layout

 - **esp32_mmdvm_hotspot.ino**: Main sketch (stays in the root, required by the Arduino IDE).
 - **include/config.h**: Central configuration header for all system and hardware settings.
 - **src/system/**: Core system modules (system_*.h/cpp) for WiFi, Ethernet, webserver, OLED, SD card, logger, NTP, firmware, modem, origin, plus the modem flasher and SD card handlers.
 - **src/mmdvm/**: Digital voice and paging protocols (DMR, POCSAG, DAPNET, YSF, D-Star, P25, NXDN).
 - **src/services/**: Network services: MQTT, Telegram, WireGuard, ESP-NOW, UniversalMesh.
 - **src/web/handlers/**: HTTP API endpoint handlers (web_handlers_*.h/cpp) for admin, config, WiFi, bootlogos, snapshots, and more.
 - **src/web/pages/**, **src/web/include/**, **src/web/api/**: Web UI pages, shared styles/navigation, and API pages.
 - **src/wireguard/**, **lib/**: Third-party code (see THIRD_PARTY_NOTICES.md).

 Every `#include` uses a path from the repository root (for example `"src/system/system_wifi.h"`), so the project builds the same way in the Arduino IDE, arduino-cli and PlatformIO.

 ### Other folders

 - **firmware/**: Firmware update files and MMDVM modem firmware.
 - **images/**: Bootlogos and UI assets.
 - **boards/**: Board definitions and partition tables.
 - **factory-setup/**: Factory setup sketches and configs.
 - **receivers/**: Separate ESP-NOW receiver firmware (LilyGO T-Watch 2020, Ulanzi TC001, M5Dial), one folder per device.
 - **test-sketches/**: Standalone test sketches (ESP-NOW transmitter/sniffer, T-Display-S3 screen test, ...).

 ## Web UI Features

 - **Navigation**: Sidebar/menu for all pages.
 - **Live Status**: Real-time cards for radio activity, hardware, and network.
 - **File Management**: Upload, download, delete, and organize files on both flash and SD card.
 - **Bootlogos**: Download and install logo packs directly from the web UI.
 - **Hardware Settings**: Configure pins and peripherals with instant feedback.
 - **OTA Updates**: Update firmware for both ESP32 and modem from the browser.
 - **Snapshots**: Save/load full configuration snapshots to flash or SD card.

## License

**Amateur Radio Non-Commercial License** — Copyright (c) 2025-2026 PD2EMC and PD8JO.

- **Free for every licensed radio amateur** to use, study, modify and share, non-commercially.
- **Keep the credits:** PD2EMC & PD8JO must stay credited, and modified versions are shared under the same license, with source.
- **No commercial use without our written consent.** This includes selling the software, and selling hotspots or other hardware with it installed, by any manufacturer, seller or distributor, in any country or marketplace.

Full terms: [LICENSE](LICENSE). Third-party components (MMDVM modem firmware, WireGuard and others) keep their own licenses: see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

For commercial licensing, contact the authors.

## Resources and Documentation

### Official Resources
- **MMDVM Project:** https://github.com/g4klx/MMDVM
- **MMDVMHost:** https://github.com/g4klx/MMDVMHost  
- **BrandMeister Network:** https://brandmeister.network/
- **Pi-Star:** https://www.pistar.uk/
- **ESP32 Arduino:** https://github.com/espressif/arduino-esp32

### Hardware Vendors
- **JumboSPOT:** https://www.amateurwireless.com/
- **MMDVM_HS:** https://github.com/juribeparada/MMDVM_HS
- **ZUMspot:** https://www.zumspot.com/

*These are sources of MMDVM modem hardware. Our own development setup uses a JumboSPOT modem board on top of an ETH-Elite ESP32 board, which is why it is listed here. We have no business relationship with any vendor, and none of them is licensed to sell devices with this software.*

### DMR Resources  
- **RadioID.net Database:** https://radioid.net/
- **BrandMeister Dashboard:** https://brandmeister.network/

---

**73 and enjoy your ESP32 MMDVM Hotspot!**

*This project is for licensed amateur radio operators only. Not for commercial use.*

**Developed by PD2EMC & PD8JO**