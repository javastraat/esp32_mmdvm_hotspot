# ESP32 MMDVM Hotspot

### Commercial Use, Licensing & A Note to Device Manufacturers

**Nice device, not-so-nice story behind it.**

It is disappointing to see my software being used in commercially sold devices without anyone ever taking the time to contact me.

The manufacturer took my software, put it on their hardware and started selling it as part of a commercial product. Yet, apparently, they couldn't even be bothered to host and maintain their own firmware update files. Instead, their devices were pulling firmware updates directly from my original GitHub repository.

This creates a problem for customers: try updating the device, and you may find that it no longer works as expected. My standard firmware is made for an OLED display, so on these devices the screen simply goes dark. Because these are fellow hams, we have since added a separate build for the ST7789 screen (see below), so owners can get their device running.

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

The TFT build is tested on the LilyGO T-Display-S3, and these commercially sold devices now have their own dedicated build (correct knob, modem and screen pins out of the box, no longer sharing a build with the bare LilyGO) — fully supported, not just an early test. Please let us know if something still doesn't work.

**The door is still open.**

I would genuinely welcome a conversation with the manufacturer. There is still an opportunity to turn this situation into something positive and build a fantastic product together.

73 and keep the spirit of amateur radio alive!

**PD2EMC**

#### Commercially sold devices seen on YouTube

These videos show ESP32 MMDVM hotspots (1.9" LCD / ST7789) that run a modified version of this software and are sold without our permission:

- [New ESP32 MMDVM Hotspot](https://www.youtube.com/watch?v=LwIYA7dw45U) — HamTech M0FXB
- [New ESP32 MMDVM Hotspot](https://www.youtube.com/watch?v=-me04dVFnAc) — HamTech M0FXB
- [ESP32 MMDVM HOPTSPOT](https://www.youtube.com/watch?v=Fb3lHycx_xw) — HamTech M0FXB

*We do not endorse or sell these devices, and we have no connection to the purchase links in the video descriptions. But we made this software for the amateur radio community, so we gladly help fellow hams get their device running: there is an official build for this screen, and it installs from your browser with the [web flasher](https://javastraat.github.io/esp32_mmdvm_hotspot/) (written guide: [FLASH-TFT.md](FLASH-TFT.md)). Black screen? That is the standard (OLED) firmware on a colour-screen device, for example after pressing the "Update" button of the factory firmware. Flashing the TFT build with the web flasher fixes it. Once it runs our TFT build, the Firmware page updates it normally. Did something go wrong and do you want the original firmware back? A full dump of the seller's factory firmware, shared by a fellow radio amateur, is here: <https://github.com/fernandofatech/esp32-mmdvm-tft-firmware-fabrica> (not made or supported by us).*

---

<p align="center">
  <img src="images/esp32-mmdvm-logo-trans.png" alt="ESP32 MMDVM Hotspot Logo" width="200"/>
</p>

A FreeRTOS-based ESP32 firmware for a multi-mode digital voice modem hotspot. Designed for amateur radio operators, it currently supports DMR on BrandMeister (network→RF and RF→network), POCSAG, and DAPNET, with a responsive web interface, MQTT integration, WireGuard VPN, SD card database support, and over-the-air firmware updates. It runs on the ETH-Elite (OLED) board and on boards with a 1.9" colour TFT (LilyGO T-Display-S3 pinout).

**Install it from your browser:** [web flasher](https://javastraat.github.io/esp32_mmdvm_hotspot/) (Chrome or Edge, no tools needed).


## Current Firmware Version

The latest versions are in [version.txt](version.txt) (stable) and [version_beta.txt](version_beta.txt) (beta). The **Firmware** page of the web interface shows the installed and the latest version.


## Implemented Modes

| Mode | Status | Notes |
|------|--------|-------|
| **DMR** | ✅ Implemented | BrandMeister, network→RF and RF→network, call history with BER, auto-reconnect. RF late entry and the ESP-NOW relay are still in testing. |
| **POCSAG** | ✅ Implemented | RF paging transmitter, queue management, whitelist/blacklist |
| **DAPNET** | ✅ Implemented | TCP paging network, message history, RIC filtering |
| **YSF (System Fusion)** | ✅ Implemented | Reflector protocol (YSFP/YSFD/YSFU) with relink, public reflector list with search/favourites, late-entry callsigns. Runs on the new multi-mode core: DMR or YSF active at a time, switched without a reboot (see `src/mmdvm/MODES.md`) |
| D-Star | ❌ Not in firmware | Framework stub only |
| P25 | ❌ Not in firmware | Framework stub only |
| NXDN | ❌ Not in firmware | Framework stub only |


## Features

### Radio & Protocols

- DMR on BrandMeister: network→RF and RF→network, group/private call flag, call history with BER, CW ID, DMR test transmission
- Disconnect talkgroups (the hotspot sends the 4000 call itself, from the DMR page or the TFT menu) and an optional "one talkgroup at a time" mode
- Network audio paced by the modem's own queue, so long calls stay clean (`DMR_TX_FLOW_CONTROL` in `include/config.h`, 0 = the old fixed timer)
- The modem is reset by its RESET pin at every start, so it never stays silent after an OTA restart
- POCSAG transmitter with queue and whitelist/blacklist, DAPNET client
- Country, name and flag lookup from the callsign (DMR database on the SD card of the ETH-Elite, online RadioID lookup, callsign prefix table)
- MMDVM modem firmware (MMDVM_HS_Hat) can be flashed over the air from the web interface

### Network Connectivity

- WiFi with 6 stored networks and a setup access point, Ethernet (W5500, ETH-Elite board), mDNS
- WireGuard VPN, MQTT, Telegram notifications
- ESP-NOW: send calls and pages to small satellite displays (for example a T-Watch), optional DMR relay

### Time & Synchronisation

- NTP time sync with time zone setting

### Web Interface

- Dashboard with live "On Air" status, last 15 calls, modes and services at a glance
- Live view of the display on the home page: the OLED (ETH-Elite) and the TFT screen (TFT boards), with power and brightness controls. TFT boards also have screen timeout and rotation
- Login with basic authentication, file browsers for flash and SD card, serial monitor, system information

### MQTT Integration

- Status, call events and hardware information as MQTT messages, and remote commands protected by a token

### Firmware Updates

- Over-the-air updates for the ESP32 (stable and beta) and for the modem, from the **Firmware** page; on TFT boards also from the knob menu (**Firmware update**, push to reboot into it)
- The device only accepts the firmware file made for its own board
- Install or repair over USB with the [web flasher](https://javastraat.github.io/esp32_mmdvm_hotspot/)

### Storage

- Internal flash (LittleFS) on all boards
- microSD card on the ETH-Elite only (DMR user database, snapshots). The 1.9" TFT boards have no SD card: they use the larger flash storage and online lookups instead

### Display & Indicators

- 128×64 OLED (ETH-Elite) or 1.9" colour TFT (call screen with world map and flags, status, system, paging)
- TFT pages: main (live call / last heard), Recent Calls, Today (calls, airtime, busiest talkgroups), Status; knob menu with power profile, brightness (remembered), rotate, radio setup, disconnect talkgroups, Wi-Fi (search and type a new password with the knob), web page QR code, firmware update, CW ID. See usermanual-full.md section 13
- Status LED, buttons (long press = CW ID), rotary encoder and battery gauge on supported boards

### Monitoring & Logging

- Log viewer, serial monitor, memory and task statistics on the System Info page

### Configuration Management

- Settings in NVS, export/import as text, named snapshots on flash or SD card, "Clean Start" (erase all settings at the next boot)


## Hardware Requirements

An ESP32-S3 board with 16 MB flash and PSRAM, plus an MMDVM_HS-compatible modem board (UART). Supported boards:

| Board | Display | Status | Web flasher choice | Update file |
|-------|---------|--------|--------------------|-------------|
| ETH-Elite ESP32-S3 + JumboSPOT | OLED, Ethernet, SD card | Reference hardware, developed and tested here | ETH-Elite | `update.bin` |
| LilyGO T-Display-S3 + MMDVM_HS modem (bare board, no encoder) | 1.9" colour TFT | Supported, tested | LilyGO | `update_tft.bin` |
| 1.9" TFT hotspot sold on AliExpress / eBay | 1.9" colour TFT, knob, battery | Supported, its own dedicated build | 1.9" TFT hotspot | `update_tft_commercial.bin` |
| Generic ESP32-S3 devkit + MMDVM board (OLED, no Ethernet/SD) | OLED | Experimental, confirmed on one test unit (16 MB flash); 8 MB untested | ESP32-S3 devkit (16/8 MB) | `update_s3_oled_16mb.bin` / `update_s3_oled_8mb.bin` |

Modem firmware: MMDVM_HS_Hat v1.6.1 (v1.5.2 also works). All pins are listed in [HARDWARE.md](HARDWARE.md).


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

### 1. Install the firmware

**Web flasher (easiest).** Open <https://javastraat.github.io/esp32_mmdvm_hotspot/> in Chrome or Edge, choose your device, hold the BOOT button while plugging in the USB cable, and click **Connect**. This erases all settings. It also fixes a black screen on the 1.9" TFT hotspot (that happens when the standard OLED firmware was installed). A written guide with the command-line alternative: [FLASH-TFT.md](FLASH-TFT.md).

**Already running the official firmware?** Update from the **Firmware** page. The device downloads the file for its own board and refuses a file made for another board.

**Build it yourself:** see [Building from source](#building-from-source).

### 2. First setup

1. Connect to the `MMDVM-Setup` WiFi access point (password: `mmdvm1234`)
2. Open a browser and navigate to `http://192.168.4.1`
3. Log in with `admin` / `pi-star`
4. Enter your callsign and DMR ID in the **First-time Setup** card on the home page (later under **Settings → Hotspot Config**, where you can also set the SSID 0-99 and your location)
5. On a LilyGO T-Display-S3 (no built-in modem): **Settings → Modem Settings → Board preset**, choose *LilyGO T-Display-S3 + JumboSPOT* and Save. The ETH-Elite and the commercial 1.9" TFT hotspot need no preset - their builds already default to the right pins
6. Go to **Modes → DMR Mode**, tick **Enable DMR**, check the BrandMeister server, your hotspot password (the one from BrandMeister Selfcare, default `passw0rd`), the RX/TX frequency and the colour code, and save
7. **Last:** go to **Network → WiFi Config**, add your home WiFi and click **Save All & Reboot**. The hotspot leaves its setup network, joins your WiFi and connects to BrandMeister. Reconnect your phone or computer to your home WiFi and open `http://esp32-mmdvm.local` (or the IP address shown on the device screen or in your router)

If the hotspot cannot join your WiFi (wrong password), the `MMDVM-Setup` network comes back after a few attempts, so you can correct it.

### Firmware files

| File in `firmware/` | Use |
|---------------------|-----|
| `update.bin`, `update_beta.bin` | OTA update for the ETH-Elite (stable / beta) |
| `update_tft.bin`, `update_tft_beta.bin` | OTA update for the LilyGO T-Display-S3 (bare board, stable / beta) |
| `update_tft_commercial.bin`, `update_tft_commercial_beta.bin` | OTA update for the commercial 1.9" TFT hotspot (stable / beta) |
| `update_s3_oled_16mb.bin`, `update_s3_oled_8mb.bin` (and `_beta`) | OTA update for the generic ESP32-S3 devkit board, per flash size (stable / beta) |
| `factory_eth_elite.bin`, `factory_tft.bin`, `factory_tft_commercial.bin`, `factory_s3_oled_16mb.bin`, `factory_s3_oled_8mb.bin` (and `_beta`) | Complete USB image (bootloader, partition table and firmware), flashed at address `0x0`. Used by the web flasher |
| `mmdvm/` | MMDVM modem firmware |

### Building from source

- **PlatformIO** (pinned core and libraries, see [platformio.ini](platformio.ini)): `pio run -e eth-elite`, `pio run -e tdisplay-s3`, `pio run -e tft-commercial`, or `pio run -e s3-oled-16mb` / `s3-oled-8mb`; add `-t upload` to flash over USB.
- **Arduino IDE / arduino-cli:** the ETH-Elite build; board definitions are in [boards/](boards/).
- **Release builds** (maintainers): `./build-firmware.sh [normal|beta|both] [--no-push] [--no-commit] [--no-tft]` builds the update files and USB images, checks the board markers and updates the version files and the web flasher manifests.


## Web Interface Pages

| Page | URL | Description |
|------|-----|-------------|
| Home | `/` | Overview and first-time setup wizard |
| Status | `/system-status` | System metrics, network, modem, MQTT, WireGuard |
| Settings | `/system-settings` | Settings menu aggregator |
| Hotspot Config | `/system-hotspot` | Callsign, DMR ID, SSID, hotspot location |
| DMR | `/mode-dmr` | Enable DMR, BrandMeister server and password, frequencies, color code |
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

The firmware runs on FreeRTOS with tasks pinned to specific cores, keeping modem/RF timing isolated from networking and the web interface:

| Core | Tasks |
|---|---|
| **Core 1** — modem and RF-driven protocols, never blocked by network/web work | MODEM, DMR, D-Star, YSF, P25, NXDN, POCSAG, TFT display (TFT boards), Serial (Improv Wi-Fi) |
| **Core 0** — networking, storage and services | WiFi, Ethernet, Web Server, OLED display, SD Card, NTP, ArduinoOTA, DAPNET, MQTT, Telegram, WireGuard, ESP-NOW, Sensor, LED |

A separate low-priority **DMR Database** task runs on Core 0 and performs blocking SQLite / HTTP lookups asynchronously so DMR keepalives are never delayed.


## Configuration

Settings are stored in NVS (Non-Volatile Storage) and persist across reboots. Compile-time defaults live in `include/config.h`. Priority order:

1. NVS (set via web interface or config import)
2. `config.h` defaults (compile-time fallback)

Configuration can be exported as a `key=value` text file and re-imported, or saved as named snapshots on SD card or LittleFS.


## Project Overview

- **Platform:** ESP32 (FreeRTOS, Arduino framework)
- **Web UI:** Responsive, modern interface for configuration, monitoring, and management
- **Storage:** Internal flash (LittleFS); microSD card on the ETH-Elite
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

- **firmware/**: Firmware update files, USB flash images and MMDVM modem firmware.
- **docs/**: GitHub Pages site: the [web flasher](https://javastraat.github.io/esp32_mmdvm_hotspot/) (ESP Web Tools) and its manifests.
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
- **DMR Database (ours):** https://dmr-database.github.io/
- **RadioID.net Database:** https://radioid.net/
- **BrandMeister Dashboard:** https://brandmeister.network/

### Community forks

[fernandofatech/esp32-mmdvm-hotspot-ce](https://github.com/fernandofatech/esp32-mmdvm-hotspot-ce) is an
independently maintained "Community Edition" fork with a lot of its own work: full i18n (6 languages),
a documentation/install site, a serial console, CPU/Wi-Fi power profiles, talkgroup favourites with
link/unlink/disconnect from the TFT, a "Today" stats screen, an on-device firmware updater, and more.
Full credit to Fernando for all of it. He has also sent us several pull requests directly, merged with
full authorship credit. Unofficially, we've crowned it *the* official Community Edition 🙂

Adapted into this repo so far, reimplemented against our own menu/event architecture and backends (idea
and layout credited to his fork, see the relevant source file headers):
- **Radio setup**, **Wi-Fi networks** and **Web page (QR code)** TFT menu screens
- **Power profiles** (performance/balanced/saver) — `src/system/system_power.cpp`
- **Brightness** and **Rotate 180** as TFT menu items — idea from his knob menu
- **Firmware update** from the TFT menu — idea from his on-device updater, built on our own OTA code
- **Wi-Fi search + on-screen keyboard** (find networks in range, type the password with the knob)
  and a **Today** page (calls, airtime, longest call, busiest talkgroups) — our own implementation
  of ideas we saw on his fork, not his code

His own PRs, merged with full authorship credit:
- **Disconnect talkgroups (4000)**, one TG at a time — `src/mmdvm/mmdvm_dmr.cpp`
- **Multi-mode core and YSF (System Fusion)**: one voice mode (DMR or YSF) active at a time,
  switched without a reboot; full YSF reflector protocol with relink, favourites and search. See
  `src/mmdvm/MODES.md`

Not ported yet (open, see `todo.md` for engineering notes — bigger lifts, since we don't have the
underlying data model/backend he built for these): talkgroup favourites (a saved list to actively
link to — disconnect/unlink above is done, picking a favourite isn't), serial console, i18n.
D-Star, P25 and NXDN are untouched in his fork too — same mode code as upstream.

---

**73 and enjoy your ESP32 MMDVM Hotspot!**

*This project is for licensed amateur radio operators only. Not for commercial use.*

**Developed by PD2EMC & PD8JO**