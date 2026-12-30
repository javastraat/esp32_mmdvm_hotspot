# ESP32 MMDVM Hotspot User Manual

How to set up and use the ESP32 MMDVM Hotspot: installing, the web pages, and the screen and buttons. In a hurry? The [Quick Guide](quickguide.md) is two pages ([PDF to print](quickguide.pdf)). Every card, setting and TFT screen is in the [full manual](usermanual-full.md).

---

## Hardware Requirements
- An **ESP32-S3** board with PSRAM and 16 MB flash (8 MB for one devkit build). The supported boards are in the [README](README.md#hardware-requirements)
- **MMDVM_HS** compatible modem (UART)
- *(Optional)* 1.9" colour TFT, or an SSD1306/SH1106 OLED display (I2C, 128×64)
- *(Optional)* W5500 Ethernet module (SPI)
- *(Optional)* MicroSD card module (SPI)

### Default Pin Configuration
For the ETH-Elite. The TFT boards use other pins: see [HARDWARE.md](HARDWARE.md).

| Function      | Pin | Notes                |
|-------------- |-----|---------------------|
| MMDVM TX      | 43  | UART to modem       |
| MMDVM RX      | 44  | UART from modem     |
| MMDVM Boot    | 4   | Bootloader trigger  |
| MMDVM Reset   | 13  | Hard reset          |
| OLED SDA      | 17  | I2C data            |
| OLED SCL      | 18  | I2C clock           |
| LED           | 38  | Status indicator    |
| Button        | 0   | OLED toggle         |
| SD MISO       | 9   | SPI                 |
| SD MOSI       | 11  | SPI                 |
| SD SCLK       | 10  | SPI                 |
| SD CS         | 12  | SPI                 |
| ETH MISO      | 47  | W5500 SPI           |
| ETH MOSI      | 21  | W5500 SPI           |
| ETH SCLK      | 48  | W5500 SPI           |
| ETH CS        | 45  | W5500 SPI           |
| ETH INT       | 14  | W5500 interrupt     |

All pins are configurable via the web interface.

---

## Firmware Installation
1. Install the firmware with the **web flasher**: open <https://javastraat.github.io/esp32_mmdvm_hotspot/> in Chrome or Edge, choose your device (ETH-Elite, or 1.9" TFT hotspot / LilyGO T-Display-S3), hold the BOOT button while plugging in the USB cable and click **Connect**. Keep *Erase device* ticked: this removes all old settings. The same page fixes a black screen on the 1.9" TFT hotspot. A written guide with the command-line alternative is in [FLASH-TFT.md](FLASH-TFT.md).
2. Power on the device. It will start in WiFi AP mode (`MMDVM-Setup`, password: `mmdvm1234`).
3. Connect to the AP and open `http://192.168.4.1` in your browser.
4. Log in with default credentials: `admin` / `pi-star`.
5. On a TFT board open **Modem Settings**, choose the **Board preset** (*1.9" TFT hotspot (commercial board)*, or *LilyGO T-Display-S3 + JumboSPOT*) and save. The ETH-Elite needs no preset.
6. The **Setup Wizard** (`/setup`) opens by itself on a new hotspot. Opened over the access point it starts with **Your Wi-Fi**: search, pick your network (or your phone's hotspot) and type its password; it is joined after the reboot. Then callsign and DMR ID, then **your radio** (DMR, Yaesu C4FM, NXDN, P25, D-Star or M17) and **where you want to talk** (DMR talkgroups, a YSF, NXDN, P25, D-Star or M17 reflector). The pair picks the active mode, cross modes included: a Yaesu on DMR talkgroups is C4FM > DMR, a P25 radio on a YSF reflector is P25 > YSF. Pairs that would need a vocoder are greyed out, and the page says how to set the radio (for example "set your Yaesu to VW"). The BrandMeister server and password are only asked for DMR talkgroups; the colour code (DMR radio), RAN (NXDN radio) or NAC (P25 radio) follows the radio. After **Save & Reboot** a reflector mode opens its own page, where you pick the reflector (the list downloads the first time).

Later updates: use the **Firmware** page. The device downloads the file for its own board (`update.bin` for the ETH-Elite, `update_tft.bin` for TFT boards) and refuses a file made for another board.

---

## Default Credentials
| Setting            | Default         |
|--------------------|----------------|
| Web username       | `admin`        |
| Web password       | `pi-star`      |
| WiFi AP SSID       | `MMDVM-Setup`  |
| WiFi AP password   | `mmdvm1234`    |
| ArduinoOTA password| `mmdvm`        |
| DMR callsign       | `N0CALL`       |
| DMR ID             | `1234567`      |

---

## Web Interface: Pages & Cards
The web UI is accessible from any browser on the local network. It provides configuration, monitoring, and management features.

### Main Pages
| In the menu | Pages |
|---|---|
| **Home** and **Live View** | the current call, the last 15 calls, modes and services; the world map |
| **Information** | Serial Monitor (log), System Status, System Info, Band Conditions, License |
| **Modes** | DMR, D-Star, YSF / C4FM, M17, NXDN, P25, POCSAG |
| **Cross Modes** | a radio in one mode on the network of another, for example C4FM > DMR |
| **Network** | WiFi Config, Network Config (name, time zone, web login), WireGuard VPN, UniversalMesh |
| **Messaging** | DAPNET, HamPager, Telegram, Watch List, Net Reminder, MQTT |
| **Settings** | Setup Wizard, Hotspot Config (callsign, DMR ID, location, quiet hours), Modem Settings (frequency, colour code, power), Hardware Settings |
| **System** | files, server lists, Firmware, Backup/Restore, Extras (boot logos), Administration |

All pages with their addresses are in the [README](README.md#web-interface-pages).

### Dashboard Cards: Detailed Explanations

#### Home Page Cards
- **On Air Status:** Shows current transmission state, active mode, and last heard station (callsign, name, city, state, country).
- **Last 15 Calls:** List of recent calls: time, duration, BER, loss, callsign, name, city and state, country, and talkgroup (last column). The star next to a callsign puts it on your watch list: you get a Telegram message when it is heard, a star on the call screen (TFT) or a notice after the call (OLED), and a page if you want. See Messaging > **Watch List**.
- **Modes:** the Active mode list (grouped by radio), what is running now: the active mode with its state (CONNECTED etc.) and right under it POCSAG (ENABLED or DISABLED), which runs next to any voice mode. Under **Switch to** are the other modes, grouped by the radio they are for: DMR radio, Yaesu C4FM, NXDN radio, P25 radio, D-Star / M17. Click one to make it active (you confirm first).
- **DAPNET Messages:** Recent paging messages received via DAPNET.
- **POCSAG Queue:** Current queue of POCSAG messages waiting for transmission.

#### System Status Cards
- **Station Information:** Callsign, DMR ID, SSID, and operational status.
- **WiFi Status:** Current connection, signal strength, IP address, and slot info.
- **Ethernet Status:** Link state, IP address, and hardware info (if enabled).
- **MMDVM Hardware Status:** Modem connection, firmware version, UART health.
- **MQTT Status:** Broker connection, last publish/subscribe, command token state.
- **WireGuard Status:** VPN tunnel state, endpoint, allowed IPs, DNS.
- **System Health:** ESP32 temperature, heap usage, PSRAM, per-task stack.

#### DMR Page Cards
- **DMR Activity:** Current call, last 15 calls, talker alias, and call history.
- **XLX Reflector:** use an XLX reflector (number + module, with a **Browse…** search) as the DMR network.
- **Talkgroups:** last talkgroup called from your radio, **Disconnect talkgroups (4000)** (the hotspot sends the 4000 call itself, no contact needed on the radio) and **One talkgroup at a time** (off by default).

#### YSF Page Cards
- **YSF:** make YSF the active voice mode (one mode at a time, no reboot), pick a reflector (list, search, country, favourites, or a host by hand), link state and last callers.

#### D-Star, P25, NXDN and M17 Page Cards
- One voice mode at a time: DMR, YSF, D-Star, P25, NXDN or M17, switched without a reboot (Home page, the mode's page, or the TFT menu **Mode**).
- **D-Star:** link a DCS, XLX or XRF reflector and module (list, search, favourites, a name typed by hand, or your own reflector with **Own host**, saved). UR commands from the radio link, unlink, report and echo. REF (DPlus) is not supported.
- **P25 / NXDN:** link a talkgroup (list, search, favourites, a number, or a host by hand); NAC (P25) or RAN (NXDN) of your radio; follow the talkgroup of the radio.
- **M17:** link a reflector and module (list, search, or a host by hand), parrot test.
- D-Star, P25, NXDN and M17 come from Fernando's Community Edition, all credit to him.

#### Cross Modes (menu Cross Modes)
- A radio in one mode talks on a network of another, both ways, without a vocoder (DN, DMR and NXDN carry the same AMBE+2 voice, VW and P25 the same IMBE voice: only the error correction is re-packed). Each is a mode of its own, made active with the bar at the top of its page.
- **C4FM > DMR:** a Yaesu in DN (not VW) on a DMR talkgroup, through your DMR network login. Pick the talkgroup by number or from the BrandMeister list; the hotspot links it at once. Calls on the talkgroup come back to the Yaesu with the DMR station's callsign. From Fernando's Community Edition, all credit to him.
- **NXDN > DMR:** an NXDN radio (4800, the NXDN page's RAN) on a DMR talkgroup, through your DMR network login. Pick the talkgroup as for C4FM > DMR. Talk on any NXDN group: it goes to the talkgroup with your DMR ID. DMR calls come back on the NXDN group you called last; a DMR caller above ID 65519 shows on the radio as 65519 (the hotspot shows the real caller).
- **DMR > NXDN:** your DMR radio on an NXDN reflector (the NXDN page's reflector; the list is on this page too). Call any talkgroup on TS2: it goes to the reflector with your NXDN ID (set it on the page: NXDN IDs have 16 bits, so your DMR ID usually doesn't fit). The reflector comes back on the talkgroup you called last (TG 9 until then). No DMR network login while it runs.
- **C4FM > NXDN:** a Yaesu in DN on an NXDN reflector (the NXDN page's reflector; the list is on this page too). Talk in DN: it goes to the reflector with your NXDN ID (the same setting as DMR > NXDN). Reflector calls come back to the Yaesu with the caller's callsign.
- **NXDN > YSF:** an NXDN radio (4800, the NXDN page's RAN) on a YSF reflector or FCS room (the YSF page's reflector). Talk on any group: it goes to the reflector with your callsign. The reflector comes back on the NXDN group you called last (TG 1 until then). Only DN callers can be heard.
- **C4FM > P25:** a Yaesu in VW (voice wide, not DN) on a P25 reflector (the P25 page's reflector and NAC; the list is on this page too). Talk in VW: it goes to the reflector with your DMR ID. Reflector calls come back to the Yaesu with the caller's callsign.
- **P25 > YSF:** a P25 radio (the P25 page's NAC) on a YSF reflector or FCS room (the YSF page's reflector). Talk on any talkgroup: it goes to the reflector in VW with your callsign. The reflector comes back on the P25 talkgroup you called last (TG 1 until then). Only VW callers can be heard; encrypted calls are not sent.
- **DMR > YSF:** your DMR radio on a YSF reflector or FCS room (the YSF page's reflector; the list is on this page too). Call any talkgroup on TS2: it goes to the reflector with your callsign. The reflector comes back on the talkgroup you called last (TG 9 until then): put it in your radio's RX group list. No DMR network login while it runs. Only DN callers on the reflector can be heard; VW / FR callers are counted and named on the page.

#### Live View Page
- **Live View** (navigation bar, next to Home): world map with your location and the caller's country lit up, arc with a travelling dot, distance, recent callers, fullscreen for a TV or tablet. Works on every board. Map and script are cached by the browser.

#### Web Player
- **🔊 button** in the top bar of every page (or `/player`): opens a small player window that plays the current call through this hotspot in your browser. **DMR**, **M17**, **P25**, **D-Star**, **YSF** (DN and VW), **NXDN** and the cross modes; encrypted calls stay silent. Press Play, set the volume; **Auto volume** evens out soft and loud stations. The sound is about half a second behind.
- The voice decoder (`voice.js`) is kept on the hotspot in LittleFS (`/player/voice.js.gz`): handed over by the browser the first time, or downloaded from GitHub when the radio is quiet (Server Lists page, "Web player decoder").
- Thanks to Junqiang Shi VA3BPF for the AMBE+2 decoder for DMR, YSF DN and NXDN (dmr-vocoder, from OpenDMR, used with his permission for amateur radio: https://github.com/va3bpf/OpenDMR/issues/572), to Codec 2 (David Rowe and contributors), RadioFoundry's IMBE and D-Star decoders (The RadioFoundry Authors, with parts from mbelib), fernandofatech's C4FM/DMR conversion and NXDN code and the M17 Project's M17Web idea. Licences: the License page and `THIRD_PARTY_NOTICES.md`.

#### POCSAG/DAPNET Page Cards
- **POCSAG Queue:** Messages queued for RF transmission, with RIC and type. Pages you send yourself go before the ones from DAPNET.
- **DAPNET History:** Last 15 messages received from DAPNET network.

#### WiFi Page Cards
- **WiFi Status:** List of available networks, current slot, AP settings.

#### Firmware Page Cards
- **Firmware Status:** Current ESP32 and modem firmware versions, OTA partition info, update progress.

#### Admin Page Cards
- **Log Viewer:** Circular buffer of last 50 log messages, with timestamps and severity.
- **System Actions:** Buttons for factory reset, reboot, restart services, clear logs.

#### MQTT Page Cards
- **MQTT Status:** Broker connection, last publish/subscribe, command token.

#### WireGuard Page Cards
- **WireGuard Status:** Tunnel state, endpoint, allowed IPs, DNS.

#### SD Card Page Cards
- **SD Card Status:** Mounted state, total/free space, filesystem info.
- **File Browser:** Browse, upload, download, and delete files on SD card.

#### Serial Monitor Page Cards
- **Serial Status:** UART connection, baud rate, RX/TX pins, modem health.

#### System Info Page Cards
- **System Info:** ESP32 model, memory usage, partition info, task stack usage.

#### RF Settings Page Cards
- **RF Settings:** RX/TX frequency, color code, RF power, CW ID configuration.
- **TX level:** how strongly the modem modulates (not the power), 128 is normal. If your radio decodes the hotspot badly, change it in steps of about 5, press **Apply now** and listen again. It works at once or after the current transmission, no reboot. TFT boards: also with the knob, **Radio > TX level**. The YSF, D-Star, M17, P25 and NXDN pages can have their own TX level; 0 there means this one.

---

## Configuration Management
- **Export/Import:** Download/upload all settings as a `key=value` text file.
- **Snapshots:** Save/load/delete named configuration snapshots to SD card or LittleFS. TFT boards: also with the knob, **System > Snapshots** (flash).
- **Factory Reset:** Erase all settings and reboot to defaults.

---

## MQTT Integration
- **Publish:** System status, logs, hardware info, DMR activity, POCSAG events.
- **Subscribe:** Command topic (token required).
- **Commands:**
  - `reboot`: Restart ESP32
  - `get_hardware`: Publish hardware info
  - `get_status`: Publish online status

---

## OTA Firmware Updates
- **ESP32 OTA:** Download and flash stable/beta/factory images from GitHub.
- **TFT boards:** the same online update from the knob menu (**System > Firmware update**); push to reboot into it when it is ready.
- **MMDVM Modem OTA:** UART bootloader flash from URL or direct upload.
- **ArduinoOTA:** Optional network upload from Arduino IDE.
- **Partition Switch:** Manual switch via web UI.

---

## OLED Boards: the Button
For the ETH-Elite and the S3 OLED boards (no menu, one button).
- **Press:** brightness: full → mid → dim → off. With a 112 alarm on the screen the press closes it; during phone setup it stops it.
- **Hold 1-4 s:** sends a CW ID.
- **Hold 5 s:** **Set up with phone**: the setup Wi-Fi (MMDVM-Setup) starts at once, also while the hotspot is connected, and the screen shows a QR code to join it (it changes to the name, password and 192.168.4.1 every few seconds). The phone camera joins it, then the web page opens by itself: the setup wizard on a new hotspot, the Wi-Fi page on one that is set up already (add your phone's hotspot on the road). 10 minutes, longer while a phone is on it. While you hold, the screen counts down to the 5 s.
- **On the road** (none of the saved networks in reach): after 15 s the screen says "No network yet" with this hint; hold 5 s instead of waiting for all the networks to fail.
- **Triple press during the start-up logo:** reset all settings (press 3 times again to confirm).

---

## TFT Boards: Screen and Knob
For the 1.9" TFT pocket hotspot and the LilyGO T-Display-S3 (details: usermanual-full.md, section 13).

<table>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/page-call-zoom.png" width="250" alt="The main page during a call"><br><sub>The main page during a call</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/menu-talkgroups.png" width="250" alt="The menu: turn and push"><br><sub>The menu: turn and push</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/mode-dmr.png" width="250" alt="The Mode page"><br><sub>The Mode page</sub></td>
</tr>
</table>

*Pictures of every screen are in usermanual-full.md, section 13. The callsigns and networks in them are made up.*

- **Turn** (or button 2): next page: Main (live call / last heard), Recent Calls, Conditions (the HF bands, when switched on under Information > Band Conditions or Settings > Conditions), Today (calls, calls per hour, airtime, busiest talkgroups), Status (network, Wi-Fi, IP address, services).
- **Push:** brightness on the pages; open or change an item in the menu.
- **Hold:** open the menu / one page back.
- **Menu groups:** Talkgroups (or the reflectors of the mode), Mode, Radio, Network, Settings, System, Pager while POCSAG is on, and UniversalMesh while it is on. **Settings > Menu style** switches between **wheel** (the default: large icons that turn with the knob, with a line that says what each one does) and **simple** (a list).
- **What is in the menu** (only what applies to the active mode): Link TG (the talkgroup just heard, DMR), the reflector or talkgroup picker of the mode (DMR favourites and talkgroups from the BrandMeister list, YSF, D-Star and M17 reflectors, P25 / NXDN talkgroups; **Search** in all of them, in DMR also for a number that is not in the list; turn slowly for one row, spin fast for ten), Mode (switched without a reboot; the last item there switches POCSAG on or off, next to the voice mode), Disconnect talkgroups (DMR), Static talkgroups (DMR on BrandMeister / TGIF with the API key saved on the DMR page: add from the talkgroup list, make the linked talkgroup static, remove statics). Watch list (the last callers: push one to put it on the list or take it off; My list with Screen, Telegram, Pager and Remove; type one). Then System, Battery (charge, and "Battery is full" calibration when a full battery doesn't show 100 %; it also learns this by itself after a 3 h charge), Power, Brightness (remembered), Battery saver (on battery Full shows as Mid, on by default), Screen off, Screen timeout, Quiet hours (on / off and the times), Conditions on / off, Time zone, Rotate 180, Call screen (map, or big text: callsign, flag, name, place and country in large type), Boot logo (preview and choose the start-up logo; downloads the logo pack first when there is none), Radio setup, Frequency (push a digit, turn it, then Apply twice; no reboot; only the amateur band in use, without the satellite parts), Color code (DMR), RF power, Pager (while POCSAG is on: Send page to your own number, one you used before or one you type, with a ready-made or typed text; Received: the last pages from DAPNET, yours in green; Sent: what went out and what still waits for a call to end), Services (under Network: DAPNET, Telegram and MQTT on or off at once, WireGuard and UniversalMesh with a restart; green = works, orange = no connection, grey = off; a Telegram test message; servers and passwords stay on the web page), UniversalMesh (while it is on: the Ch 1 / 112 inbox, push on a message for Back / Delete / Delete all, Send Ch 1, Send 112, Mesh info, Coordinator, Ch 1 on screen on / off; with unread messages it is the first item), Calibrate (DMR: the modem's RX offset by the bit error rate of your key-ups; push saves, hold cancels), TX level (steps of 5, push applies it without a reboot), Snapshots (**Save this setup** under a name; push on a saved one for Load / Delete / Back; loading keeps Wi-Fi and login and restarts), Wi-Fi networks (search, type the password with the knob, then pick slot and name), Set up with phone (starts the setup Wi-Fi now and shows a QR code to join it; the web page then opens by itself; 10 minutes, longer while a phone is on it), Web page (QR code), Firmware update, Send CW ID, Restart hotspot (push twice), Switch off (with a battery, push twice; a push on the knob starts it again), About, Back. Menu design from Fernando's Community Edition.
- **Top bar:** STARTING (orange) is normal for the first seconds after switching on, while the modem starts; NO MODEM (red) means it did not answer at all. An envelope shows unread UniversalMesh messages: orange, blue for an unread Home message, red for an unread 112. On the left is a short name of the page, for example **TG 204** (the linked talkgroup) or **RF SETUP** (Radio setup).
- **UniversalMesh 112:** a received 112 is a red full screen until you push (2 minutes at most); a Ch 1 or Home message shows as a short notice after the call.

---

## Advanced Features
- **WireGuard VPN:** Secure tunnel, configurable endpoint, allowed IPs, DNS.
- **SD Card Database:** DMR user database in CSV/SQLite formats (ETH-Elite only; boards without an SD card look callsigns up online).
- **OLED Display:** Live call info, Talker Alias, async database lookup results.
- **NVS Viewer/Repair:** Inspect and repair NVS keys.
- **UniversalMesh coordinator:** with more than one nearby, choose the one to use on the UniversalMesh page (Mesh Status > Use coordinator) or with the knob (UniversalMesh > Coordinator). *Automatic* takes the first one that answers. Only coordinators on the Wi-Fi channel of your hotspot are listed.
- **UniversalMesh Home channel:** an encrypted channel of your own, inside your Wijk. Fill in the same name, salt and key as on your coordinator (UniversalMesh page). A green dot means something was heard on it, so they are right. The messages are in the inbox, marked Home; **Send Home** sends one, on the page or in the knob menu.
- **UniversalMesh pop-ups:** choose if a new Ch 1 or Home message shows on the screen (UniversalMesh page, *Pop-ups on the screen*, or the UniversalMesh menu with the knob). Off: it still comes into the inbox. A 112 always shows.
- **UniversalMesh messages:** Channel 1 chat and 112 emergency messages in an inbox (the last 20, kept across a reboot), on the UniversalMesh page (Mesh Messages: read, send Ch 1 or 112, delete one with ×, Clear messages) and in the knob menu on TFT boards. Received 112s can be forwarded to Telegram (Telegram page, Forward 112) and are published on MQTT topic `mmdvm/mesh/112` (MQTT page, Publish 112); both on by default.
- **Boot Screen Maker:** System Extras page: make your own boot logo from your callsign (with an optional second line) or a picture. TFT: in colour, shown right away; OLED: black and white, shown at the next boot. Each logo is kept under a name, so it can be chosen again later (TFT: knob menu > Settings > Boot logo). Default goes back to the normal boot screen. TFT version from Fernando's Community Edition.
- **Monitoring:** Chip temperature, heap usage, PSRAM, per-task stack.

---

## Troubleshooting
- **Cannot connect to AP:** Check ESP32 power and reset. Ensure device is in AP mode.
- **Web UI not loading:** Confirm browser is connected to AP and using correct IP.
- **No RF output:** Verify modem wiring and enable mode in web UI.
- **SD card not detected:** Check wiring and format card as FAT32.
- **Firmware update fails:** Use correct image/channel and ensure stable power.
- **Black screen on a 1.9" TFT device:** the standard (OLED) firmware was installed, for example with the *Update* button of the factory firmware. Flash the TFT build with the web flasher (see Firmware Installation).
- **No serial port in the web flasher:** use a USB data cable (not charge-only) and hold the BOOT button while plugging in the USB cable.
- **"Wrong firmware" message during an update:** the file is for another board. Use the update from the Firmware page of this device, or flash with the web flasher.

---

## License

**Amateur Radio Non-Commercial License**

This project is open source for amateur radio use only. 

**You are free to:**
- Use the software for amateur radio operations
- Study, modify, and improve the code
- Share and distribute modifications
- Contribute improvements back to the project

**Under the following conditions:**
- **Non-Commercial:** You may NOT use this software for commercial purposes
- **Amateur Radio Only:** This software is intended exclusively for licensed amateur radio operators
- **Attribution:** You must give appropriate credit to the original authors (PD2EMC & PD8JO)
- **Share Alike:** If you modify and distribute this software, you must use the same license

**Specifically prohibited:**
- Commercial sale of this software or derivatives
- Commercial hardware products using this software without explicit permission
- Use by unlicensed individuals for radio transmission
- Any commercial exploitation of the codebase

**Legal Requirements:**
- Valid amateur radio license required for operation
- Compliance with local radio regulations mandatory
- Proper station identification required per your jurisdiction

For commercial licensing inquiries, contact the authors.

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

### DMR Resources  
- **DMR Database (ours):** https://dmr-database.github.io/
- **RadioID.net Database:** https://radioid.net/
- **BrandMeister Dashboard:** https://brandmeister.network/

---

**73 and enjoy your ESP32 MMDVM Hotspot!**

*This project is for licensed amateur radio operators only. Not for commercial use.*

**Developed by PD2EMC & PD8JO**
