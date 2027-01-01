# ESP32 MMDVM Hotspot — Full User Manual

This manual provides a complete guide to every feature, page, card, and configuration option in the ESP32 MMDVM Hotspot firmware. Pictures of all TFT screens are in [section 13](#13-tft-boards-screen-and-knob). Only want the basics? See the [Quick Guide](quickguide.md) ([PDF, two pages](quickguide.pdf)).

---

## Table of Contents
1. [Introduction](#1-introduction)
2. [Hardware Overview](#2-hardware-overview)
3. [Getting Started](#3-getting-started)
4. [Web Interface Overview](#4-web-interface-overview)
5. [Main Page (Detailed)](#5-main-page-detailed)
6. [System Info Page (Detailed)](#6-system-info-page-detailed)
7. [System Hardware Page (Detailed)](#7-system-hardware-page-detailed)
8. [System Status Page (Detailed)](#8-system-status-page-detailed)
9. [System Files Page (Detailed)](#9-system-files-page-detailed)
10. [Serial Monitor Page (Detailed)](#10-serial-monitor-page-detailed)
11. [Mode Pages (DMR, YSF, D-Star, P25, NXDN, M17, POCSAG, DAPNET) (Detailed)](#11-mode-pages-dmr-ysf-d-star-p25-nxdn-m17-pocsag-dapnet-detailed)
12. [Service Pages (WiFi, Firmware, Admin, MQTT, WireGuard, SD Card) (Detailed)](#12-service-pages-wifi-firmware-admin-mqtt-wireguard-sd-card-detailed)
13. [TFT Boards: Screen and Knob](#13-tft-boards-screen-and-knob)
14. [Advanced Usage Scenarios & Best Practices](#14-advanced-usage-scenarios--best-practices)

Also: [License](#license) | [Resources and Documentation](#resources-and-documentation)

---

## 1. Introduction
The ESP32 MMDVM Hotspot is a digital voice modem supporting multiple amateur radio modes. It features a modular web interface for configuration, monitoring, and management.

## 2. Hardware Overview
- ESP32 microcontroller
- OLED display (optional)
- SD card slot
- Ethernet (W5500)
- Status LED
- User button
- MMDVM modem (UART)

## 3. Getting Started
- Install the firmware with the web flasher at <https://javastraat.github.io/esp32_mmdvm_hotspot/> (Chrome or Edge; ETH-Elite, 1.9" TFT hotspot or LilyGO T-Display-S3). See [FLASH-TFT.md](FLASH-TFT.md) for a written guide
- On a TFT board choose the **Board preset** under Modem Settings (the ETH-Elite needs none)
- Power up the device
- Connect to WiFi or Ethernet
- Access the web interface via browser
- Run the Setup Wizard (`/setup`, opens by itself on a new hotspot): over the access point first the Wi-Fi network to join after the reboot (search + password; a wrong password brings the setup Wi-Fi back after a minute or two, which then opens the Wi-Fi page), then callsign and DMR ID, your radio and where you want to talk (this picks the active mode, cross modes included), the BrandMeister password for DMR talkgroups, frequency and colour code / RAN / NAC, board and location. For a reflector mode the browser opens that mode's page after the reboot: pick a reflector there

## 4. Web Interface Overview
The web UI is organized into pages, each with dashboard cards displaying status, configuration, or controls. Navigation is via the sidebar or top menu.

---

## 5. Main Page (Detailed)

### Main Page Overview
The Main Page is the central dashboard for your ESP32 MMDVM Hotspot. It provides:
- Real-time monitoring of digital voice and paging activity
- Quick access to recent calls and messages
- Initial setup and configuration controls
- Status of all enabled modes and services

#### How to Use the Main Page
1. **Check your callsign and device hostname** at the top to confirm you are connected to the correct hotspot.
2. **Review the Welcome Card** for a summary of supported features and hardware.
3. **Complete the First-time Setup Card** if prompted, entering your callsign and DMR ID. This is required for operation.
4. **Monitor the On Air Card** for live transmission status, including current mode, last heard station, and timer.
5. **View the Last 15 Calls Card** to see recent DMR activity. Use the duration filter to focus on longer transmissions.
6. **Check the Last Received DAPNET Card** for incoming paging messages (if DAPNET is enabled).
7. **Manage the POCSAG Queue Card** to see messages waiting for transmission.
8. **Review the Last 15 Transmitted POCSAG Card** for a history of sent pager messages.
9. **Preview the OLED Display Card** to see what is shown on the physical OLED screen.
10. **Check the Modes Card** for the status of all enabled digital voice and paging modes.
11. **Review the Services Card** for the status of MQTT, WireGuard, and other system services.

#### Troubleshooting the Main Page
- If your callsign is not displayed, complete the First-time Setup Card.
- If no modes are enabled, go to the Modes Card and enable at least one digital voice or paging mode.
- If you do not see recent calls or messages, check your network connection and modem status.
- For issues with the OLED display, verify hardware connections and settings in the System Hardware Page.
- For service issues (MQTT, WireGuard), check the Services Card for error messages and configuration status.

#### Advanced Tips
- Use the duration filter in the Last 15 Calls Card to focus on longer transmissions, which may indicate important activity.
- Hover over status indicators in the Modes and Services Cards for more details.
- Use the browser’s refresh function to update live data if auto-refresh is disabled.

---

### Welcome Card
**Header:** `<h3>Welcome to ESP32 MMDVM</h3>`
**Purpose:**
- Provides a friendly introduction to the hotspot and its capabilities.
- Lists all supported digital modes:
	- **DMR**: Digital Mobile Radio, for worldwide talkgroups and amateur radio communication.
	- **DAPNET**: Decentralized Amateur Paging Network, for receiving paging messages.
	- **POCSAG**: RF Pager Transmitter, for sending local paging messages.
- Highlights connectivity options:
	- **MQTT**: For publishing activity and integrating with automation platforms.
	- **WireGuard**: For secure remote access via VPN.
	- **WiFi/Ethernet**: For flexible network connections.
- Details hardware features:
	- **OLED Display**: Shows live call info and system status.
	- **SD Card**: Stores DMR user database and logs.

**Example Scenario:**
When first accessing the hotspot, users see this card to understand what the device can do and how it connects to their radio and network.

**Advanced Usage:**
Refer to this card for a summary of all available features before configuring the device.

### First-time Setup Card
**Header:** `<h3 style='color:#dc3545;'>&#9888; First-time Setup</h3>`
**Purpose:**
- Prompts the user to enter their **callsign** and **DMR ID**.
- Includes input fields for both values and a save button.
- Required for initial configuration; the device will not operate until these are set.

**Fields:**
- **Callsign**: Your amateur radio callsign (3-10 characters, uppercase).
- **DMR ID**: Your unique DMR identifier (1-7 digits).

**Example Scenario:**
On first boot, the hotspot displays this card. Enter your callsign and DMR ID, then click Save & Continue. The device reloads and is ready for use.

**Advanced Usage:**
If you need to change your callsign or DMR ID later, revisit this card via the setup menu.

### On Air Card
**Header:** `<div id='onair-card'>` (no explicit h3)
**Purpose:**
- Displays real-time transmission status:
	- **State**: IDLE or active (transmitting/receiving).
	- **Current Mode**: DMR, D-Star, YSF, P25, NXDN, or POCSAG.
	- **Last Heard Station**: Callsign and details of the most recent station.
	- **Timer**: Duration of current transmission.

**Fields:**
- **On Air Badge**: Visual indicator of transmission state.
- **On Air Info**: Details about the current or last transmission: callsign, flag, name and location ("city, state, country"; the state is left out when it is the same as the city or the country, or is "All Regions", and filler words such as Region or District are dropped).
- **Timer**: Shows how long the transmission has been active.

**Example Scenario:**
During a QSO, the On Air Card updates to show your callsign, mode, and transmission duration. When idle, it displays the last heard station.

**Advanced Usage:**
Use this card to monitor live activity and troubleshoot transmission issues.

### Last 15 Calls Card
**Header:** `<h3>Last 15 Calls</h3>`
**Purpose:**
- Shows a table of the most recent 15 DMR calls received by the hotspot.
- Includes detailed columns:
	- **Time**: Timestamp of each call.
	- **Duration**: Length of transmission.
	- **Dur. / BER / Loss**: Length of the transmission, bit error rate and (network calls) lost voice packets.
	- **Callsign**: Station identifier, with its country flag.
	- **Name**: Operator’s name (from DMR database).
	- **City**: City and state/province, e.g. "Fairfield, California" (from DMR database; the state is left out when it is the same as the city or the country, or is "All Regions").
	- **Country**: Country (from DMR database).
	- **TG**: Talkgroup (with its BrandMeister name) or reflector, and RF (your own radio) or NET (from the network).
- Includes a **duration filter** dropdown to focus on longer transmissions.
- The **star** next to a callsign puts it on your [watch list](#watch-list-page), or takes it off (yellow = on the list).

**Fields:**
- **Call History Table**: Displays all columns above.
- **Duration Filter**: Dropdown to filter calls by minimum duration.

**Example Scenario:**
After a busy day, review this card to see who called, how long they transmitted, and where they are from.

**Advanced Usage:**
Use the filter to identify important or lengthy transmissions for logging or follow-up.

### Last Received DAPNET Card
**Header:** `<h3>Last Received DAPNET</h3>`
**Purpose:**
- Displays the most recent DAPNET paging messages received by the hotspot.
- Columns include:
	- **Time**: When the message was received.
	- **RIC**: Recipient Identification Code.
	- **Message**: Paging content.
- Only visible if DAPNET is enabled in the configuration.

**Fields:**
- **DAPNET History Table**: Shows all received messages with details.

**Example Scenario:**
Monitor this card to see emergency or informational pages sent to your station.

**Advanced Usage:**
Use RIC filtering to track messages for specific pagers.

### POCSAG Queue Card
**Header:** `<h3>POCSAG Queue</h3>`
**Purpose:**
- Shows all POCSAG messages waiting to be transmitted.
- Columns include:
	- **RIC**: Recipient Identification Code.
	- **Message**: Paging content.
- Displays queue status (number of messages pending).

**Fields:**
- **POCSAG Queue Table**: List of all pending messages.
- **Queue Status**: Shows how many messages are in the queue (10 at most).

The page that goes out next is on top. Pages you send yourself (this page, the Pager menu on a TFT board, the API) go before the pages from DAPNET or UniversalMesh. When the queue is full, the last of those makes room for yours.

**Example Scenario:**
Send a batch of pages and monitor this card to ensure all messages are transmitted.

**Advanced Usage:**
Use queue management to prioritize urgent messages.

### Last 15 Transmitted POCSAG Card
**Header:** `<h3>Last 15 Transmitted POCSAG</h3>`
**Purpose:**
- Displays a history of the last 15 POCSAG messages sent by the hotspot.
- Columns include:
	- **Time**: When the message was sent.
	- **RIC**: Recipient Identification Code.
	- **Message**: Paging content.

**Fields:**
- **POCSAG TX Table**: List of all transmitted messages.
- **TX Count**: Number of messages sent.

**Example Scenario:**
Verify that important pages were sent successfully by reviewing this card.

**Advanced Usage:**
Use this card for auditing and troubleshooting transmission issues.

### OLED Boards: the Button

The ETH-Elite and the S3 OLED boards have one button and no menu:

| Button | What it does |
|---|---|
| **Press** | brightness: full → mid → dim → off. A 112 alarm on the screen: closes it. Phone setup on the screen: stops it. |
| **Hold 1-4 s** | sends a CW ID |
| **Hold 5 s** | **Set up with phone** (below) |
| **Triple press during the start-up logo** | reset all settings: press 3 times again to confirm, or wait to cancel |

From 1 s on, the screen shows what letting go does now and counts down to the 5 s mark.

**Set up with phone** is the same as the TFT menu item: the setup Wi-Fi (MMDVM-Setup) starts at once, also while the hotspot is connected to Wi-Fi (the home network stays up). The screen shows a QR code to join it for 6 s and then the same as text for 4 s (Wi-Fi name, password, `192.168.4.1`, how many phones are on it, the minutes left); once a phone is on it, only the text. The phone camera joins it, and the captive portal opens the web page: the setup wizard on a new hotspot, or (after the login) the Wi-Fi page on one that is set up already. It runs 10 minutes, and keeps going a minute at a time while a phone is still on it; a press stops it now, a new 5 s hold gives 10 more minutes.

On the road, when none of the saved networks is in reach, the screen says "No network yet" after 15 s, with the hint to hold the button 5 s: no need to wait until every network has failed and the usual fallback access point comes up.

### OLED Display Card
**Header:** `<h3>OLED Display</h3>`
**Purpose:**
- Provides a virtual preview of the physical OLED screen attached to the hotspot.
- Shows:
	- **Live Call Info**: Current transmission details.
	- **Callsign**: Your station identifier.
	- **System Status**: Device health and activity.
- Includes a **canvas** for real-time rendering of the display.

**Fields:**
- **OLED Canvas**: Graphical preview of the OLED output.

**Example Scenario:**
Remotely monitor what is shown on the OLED without being near the device.

**Advanced Usage:**
Use this card to verify display configuration and troubleshoot rendering issues.

### Modes Card
**Header:** `<h3>Modes</h3>`
**Purpose:**
- Shows and switches the one active voice mode (switched without a reboot).
- Shows the state of the active mode: CONNECTED, NOT CONNECTED, NO MODEM, WRONG PASSWORD.
- Shows right under it if POCSAG is on: it is not one of the voice modes and runs next to any of them.
- Lists the other modes under **Switch to**, grouped by the radio they are for, as the Cross Modes menu:
	- **DMR radio:** DMR, DMR > YSF, DMR > NXDN
	- **Yaesu C4FM:** YSF, C4FM > DMR, C4FM > NXDN, C4FM > P25
	- **NXDN radio:** NXDN, NXDN > DMR, NXDN > YSF
	- **P25 radio:** P25, P25 > YSF
	- **D-Star / M17:** D-Star, M17

**Fields:**
- **Active mode**: drop-down list with the same radio groups, plus Off.
- **Active mode row**: the active mode with its state badge ("No voice mode active (Off)" when none).
- **POCSAG row**: ENABLED or DISABLED. Switch it on the POCSAG page, or with the knob under Mode.
- **Mode groups**: one small button per other mode; click it and confirm to make it the active mode. A mode this firmware does not have is greyed out.

**Example Scenario:**
You have a Yaesu and want to talk on BrandMeister: click **C4FM > DMR** under Yaesu C4FM and confirm. The row at the top shows C4FM > DMR and whether it is connected.

**Advanced Usage:**
The settings of each mode (reflector, talkgroup, NAC, RAN) are on its own page under Modes or Cross Modes; this card only switches.

### Services Card
**Header:** `<h3>Services</h3>`
**Purpose:**
- Lists all enabled system services:
	- **MQTT**: For automation and event publishing.
	- **WireGuard**: For secure VPN access.
	- **UniversalMesh**: **CONNECTED** once the hotspot is registered in a Wijk, **NOT CONNECTED** while it still searches for a coordinator. Unread mesh messages change the badge to **N NEW** (orange, blue when a Home message is among them), or **112 NEW** (red) when an unread 112 is among them; that row then moves to the top of the list. Opening the UniversalMesh page reads them.
- Shows status indicators for each service (connected/disconnected, active/inactive).
- Provides configuration links to service settings pages.

**Fields:**
- **Service Status List**: Shows all services and their current state.

**Example Scenario:**
Monitor service health and access configuration for MQTT and VPN.

**Advanced Usage:**
Use this card to troubleshoot service connectivity and automate system events.

---

### Live View page
**Where:** navigation bar → **Live View** (next to Home), or `http://<hotspot>/live`.
**What it shows:** the call screen of the TFT, redrawn sharp in the browser at any size, on every board (also OLED boards, which have no map on the device):
- World map with your location (green dot, from Hotspot Config latitude/longitude) and the caller's country (orange dot). The caller's country lights up while the call is on, a dashed great-circle arc joins the two, and a small dot travels along it: from the caller to you for a network call, from you outwards when your own radio transmits.
- When the two are close (under ~1500 km) the map zooms in to fit both and the caller's whole country.
- Approximate distance (country centre, not the caller's city), talkgroup or mode, time slot.
- Recent Callers (last 6), the current / last heard caller below the map, and a **Fullscreen** button (for a TV or tablet).
**Good to know:**
- The map and script are kept by your browser, so after the first visit the page loads quickly and costs the hotspot very little; the page also stops asking for data while its tab is hidden.
- If your browser can reach GitHub, a sharper map is loaded in the background (nothing is stored on the hotspot).
- Thanks to Fernando (Community Edition) for the country highlight, zoom, traveling dot and caching ideas.

---

### Web player
**Where:** the round **🔊** button in the top bar of every page (next to the theme button), or `http://<hotspot>/player`. It opens in its own small window, so it keeps playing while you use other pages.
**What it does:** plays the call that goes through this hotspot right now, in your browser. The hotspot never turns voice into sound itself: it passes the digital voice frames to the browser, and the browser decodes and plays them.
- **Modes:** **DMR**, **YSF normal mode (DN)**, **NXDN** and the cross modes C4FM > DMR, C4FM > NXDN, NXDN > DMR, NXDN > YSF, DMR > YSF and DMR > NXDN (AMBE+2, VA3BPF's decoder; the hotspot re-packs DN and NXDN voice into the DMR frame layout), **M17** (Codec 2, both voice types), **P25** (IMBE), **D-Star**, **YSF wide mode (VW)** and the cross modes C4FM > P25 and P25 > YSF (IMBE, as P25). Not played: YSF data and V/D mode 1 calls (the player says "no sound").
- **DMR:** both time slots, one call at a time (the first slot with voice, until it has been quiet for a second).
- Calls from a reflector and from your own radio are both played.
- **Encrypted calls stay silent**: P25 - the first quarter of a second of every call waits until the hotspot knows whether the call is encrypted, so not even a burst of noise comes through. DMR - a call whose header has the privacy bit set is left out (the player shows "no sound (encrypted call?)"). NXDN - the same for a call whose header (VCALL) gives a cipher type.
- The card shows the caller, flag, name, location (city, state, country) and mode/talkgroup (the same data as Live View), with **ON AIR** while a call is on.

**How to use it:**
1. Log in to the hotspot (the player uses your login).
2. Click **🔊**, then the green **Play** button. The button turns red: click it again to stop.
3. Use the slider for the volume. **Auto volume** (on by default, remembered by your browser) brings soft and loud stations to the same comfortable level.
4. **Sound:** *Flat* (as decoded), *Radio voice* (300-3000 Hz: less hum and hiss) *Clear* (a little more presence, good with earbuds) or *Custom*: four vertical sliders of ±12 dB (up = louder) (Low 300 Hz, Mid 1 kHz, Presence 2 kHz, High 3.2 kHz). Remembered by your browser.
   The strip under the caller shows the sound as a **waterfall** (0-4 kHz, low at the bottom, newest on the right, like an SDR); click it for **bars** or **off**.

**On the lock screen:** while the player plays, the caller shows as "now playing" (callsign, name, talkgroup or reflector, ON AIR or last heard) on your phone's lock screen and notification area, on a Bluetooth headset or car display, and in your computer's media controls. The play/pause button there (or on your headset) starts and stops listening; in M17, linked to a reflector, it is the talk button's PTT.

**Talking from the player (M17):** while the hotspot is in M17 mode and linked to a reflector, the player shows a blue
**Hold to talk** button. Hold it (or the space bar) and speak: the browser records your microphone, encodes it as Codec 2
and the hotspot sends it to the reflector as a call from your callsign. Let go to stop.
- Network only: the hotspot does not transmit it on RF. A call on the air or from your radio goes first ("Busy").
- **Tap to start, tap to stop** (remembered by your browser) turns it into a switch. While the player plays, the
  **play/pause button of your headset or earbuds** starts and stops talking too: with a phone and a Bluetooth headset,
  that is a Bluetooth handheld for M17.
- One call lasts at most 3 minutes. Only M17: the other modes would need an AMBE+2 or IMBE encoder, and VA3BPF's
  permission covers only his decoder.
- **The microphone needs https.** Browsers open it only on a secure page, and the hotspot itself is plain http. Use an
  https reverse proxy in front of the hotspot (for example Caddy or nginx on a Pi or NAS), or, on your own computer or
  Android phone, allow the hotspot's address in Chrome: `chrome://flags` → *Insecure origins treated as secure* → add
  `http://<hotspot address>` → Relaunch. Without it the player says so when you press the button.
- Thanks to Fernando (fernandofatech, PU2TQF), who built the talk button for his Community Edition.

**Good to know:**
- The sound is about half a second behind the call: the player keeps a small cushion against WiFi hiccups.
- It plays only the current call of the active mode on this hotspot. It is not a scanner for a whole network.
- While no player is open, the hotspot does nothing extra. When a player asks, the hotspot keeps the last voice frames for it in PSRAM (up to 20 KB, about 10 s of P25), only while a player keeps asking.
- **The voice decoder** (`voice.js`, about 201 KB) is kept on the hotspot in LittleFS (`/player/voice.js.gz`), so the browser does not need the internet for it. The first time, a hotspot gets it in one of two ways:
  - The browser loads it from GitHub and hands its copy over to the hotspot (needs internet on the computer, works even during a busy call).
  - The hotspot downloads it from GitHub itself when the radio is quiet. It is listed on the **Server Lists** page as **Web player decoder**, with a Refresh button.
  If you delete the `/player` folder, it comes back the next time someone presses Play. With no room in LittleFS, the player keeps loading the decoder from GitHub.
- **No sound?** Check that the mode is DMR, M17, P25, D-Star, YSF or NXDN, that you are logged in (the player says "Log in to the hotspot in another tab first"), and that your computer's volume is up. "Could not load the voice decoder" means the hotspot has no copy yet and the computer cannot reach GitHub.
- **Listen in VLC:** `tools/hotspot-listen` in the repository is a small Node.js script that plays the same sound as a WAV stream: `node hotspot-listen.js <hotspot address> --user admin --pass <password>`, then in VLC *Media → Open Network Stream* → `http://localhost:8000/`. Logging in this way logs the browser out (the hotspot has one login). VLC shows the caller as the title ("Now Playing"). See its README for the options.

**Thanks:**
- **Junqiang Shi, VA3BPF / BG8AM**, for **dmr-vocoder**, his own AMBE+2-compatible vocoder written for **OpenDMR** (https://github.com/va3bpf/OpenDMR): the DMR, YSF DN and NXDN voice of the player. Used with his written permission for amateur radio (https://github.com/va3bpf/OpenDMR/issues/572). Selling hardware with this firmware on it needs his separate permission for his part; no patent rights are granted (AMBE+2 is DVSI's).
- **Fernando (fernandofatech)**, for the C4FM/DMR voice conversion of his Community Edition (YSF DN voice for the player) and the NXDN frame code (NXDN voice).
- **Codec 2** (M17 voice) by David Rowe and the Codec 2 contributors (LGPL-2.1), with Kiss FFT by Mark Borgerding.
- **RadioFoundry**'s IMBE decoder (P25 and YSF wide mode voice) and 2400 bit/s decoder (D-Star voice) by The RadioFoundry Authors, maintainers Spencer Fowler N4NQV and Alan Barrow KM4BA (MIT), with parts from **mbelib** (ISC).
- The **M17 Project**'s M17Web listener, for the idea of decoding the voice in the browser.
- All licences and notices: the **License** page and `THIRD_PARTY_NOTICES.md` in the project repository.

---

## 6. System Info Page (Detailed)

### System Info Page Overview
The System Info Page is your diagnostic hub for hardware, memory, RTOS tasks, storage, and software. Use it to:
- Check chip model, revision, and temperature
- Monitor heap and PSRAM usage
- Review RTOS task stack usage and health
- Inspect storage partitions and firmware details
- Track uptime, reset reason, and software versions

#### How to Use the System Info Page
1. **Review System Hardware Card** for chip details and temperature. If temperature is out of range, check cooling and environment.
2. **Monitor Memory Card** for heap and PSRAM usage. Low free heap may indicate memory leaks or excessive load.
3. **Check Task Stack Usage Card** for tasks with low stack. Red or orange indicators mean a task is at risk of overflow.
4. **Expand All Tasks Card** for a full table of RTOS tasks. Use this for advanced debugging and performance analysis.
5. **Inspect Storage Card** for flash size, speed, mode, and sketch details. Ensure free space is sufficient for updates.
6. **Review Software Card** for uptime, reset reason, SDK, and build info. Frequent resets may indicate instability.
7. **Check Modem Information Card** (if present) for modem firmware details. Use this for hardware troubleshooting.

#### Troubleshooting the System Info Page
- If heap or PSRAM is low, reduce running services or check for memory leaks.
- If a task shows red/orange stack usage, optimize code or increase stack allocation.
- If storage is nearly full, delete unused files or update firmware partitions.
- If uptime is low or resets are frequent, check power supply and firmware stability.

#### Advanced Tips
- Use the All Tasks table to identify tasks consuming excessive resources.
- Compare build date and firmware version to ensure you are running the latest software.
- Use the Modem Information Card to verify modem compatibility and firmware.

---

#### System Hardware Card
**Header:** `<h3>System Hardware</h3>`
**Purpose:** Shows ESP32 chip model, revision, unique ID, number of CPU cores, frequency, and temperature. Provides a summary of the hardware platform.
**Fields:**
- **Chip Model:** The specific ESP32 variant (e.g., ESP32-WROOM-32, ESP32-S3). Determines available features and compatibility.
- **Revision:** Hardware revision number, useful for identifying silicon bugs or feature changes.
- **Unique ID:** A hexadecimal identifier unique to each ESP32, used for device tracking and network identification.
- **CPU Cores:** Number of processor cores (typically 2 for ESP32), affects multitasking and performance.
- **Frequency:** Operating clock speed in MHz. Higher values mean faster processing but more power consumption.
- **Temperature:** Real-time reading of the chip temperature. Out-of-range values may indicate overheating or environmental issues.
**Step-by-Step Usage:**
1. Open the System Info Page and locate the System Hardware Card.
2. Verify the chip model and revision match your expected hardware.
3. Check the temperature reading; if above 80°C, ensure proper cooling and ventilation.
4. Use the Unique ID for device registration or remote management.
**Troubleshooting:**
- If temperature is not displayed, check sensor connection and firmware version.
- If chip model or revision is incorrect, verify hardware and update firmware.
**Advanced Tips:**
- Use the Unique ID for secure network authentication.
- Compare revision numbers when troubleshooting hardware-specific issues.
**Example Scenario:**
You notice frequent resets; check the temperature field to see if overheating is the cause.

#### Memory Card
**Header:** `<h3>Memory</h3>`
**Purpose:** Displays heap size, free heap, minimum free heap, maximum allocatable heap, and PSRAM details (size, free, max alloc). Useful for monitoring memory usage and diagnosing low-memory conditions.
**Fields:**
- **Heap Size:** Total available RAM for dynamic allocation.
- **Free Heap:** Current unused RAM. Low values may cause instability.
- **Minimum Free Heap:** Lowest recorded free heap since boot. Useful for spotting memory leaks.
- **Maximum Allocatable Heap:** Largest block of memory that can be allocated at once.
- **PSRAM Size:** Total pseudo-static RAM, if available.
- **PSRAM Free:** Unused PSRAM.
- **PSRAM Max Alloc:** Largest allocatable PSRAM block.
**Step-by-Step Usage:**
1. Monitor Free Heap and PSRAM Free during normal operation.
2. If Free Heap drops below 10kB, consider disabling unused services.
3. Use Minimum Free Heap to identify memory leaks over time.
**Troubleshooting:**
- If Free Heap is consistently low, check for runaway tasks or excessive logging.
- If PSRAM is not detected, verify hardware and firmware support.
**Advanced Tips:**
- Use Maximum Allocatable Heap to size large buffers for audio or data processing.
- Track Minimum Free Heap after firmware updates to spot regressions.
**Example Scenario:**
After enabling DMR and DAPNET, Free Heap drops sharply; disable one mode to restore stability.

#### Task Stack Usage Card
**Header:** `<h3>Task Stack Usage</h3>`
**Purpose:** Lists all RTOS tasks with their stack usage, color-coded for low memory. Helps identify tasks at risk of stack overflow.
**Fields:**
- **Task Name:** Identifier for each FreeRTOS task (e.g., Main, WebServer, Modem).
- **Stack Usage:** Amount of stack memory used, shown as a percentage and color-coded (green, orange, red).
- **Stack Free:** Remaining stack space for each task.
- **Priority:** Task scheduling priority.
- **Core:** Which CPU core the task runs on.
**Step-by-Step Usage:**
1. Review the color codes; red means immediate action is needed.
2. Expand the card for full details on all tasks.
3. Increase stack allocation for tasks in orange/red if possible.
**Troubleshooting:**
- If a task overflows, the device may crash or reset. Check stack usage after adding new features.
- If stack usage is high, optimize code or split tasks.
**Advanced Tips:**
- Use this card to tune multitasking performance and avoid resource contention.
**Example Scenario:**
After enabling WireGuard, the WebServer task shows orange; increase its stack size in config.h.

#### All Tasks Card
**Header:** `<h3>All Tasks</h3>`
**Purpose:** Table of all RTOS tasks, showing name, state, priority, core, and stack free. Expandable for full details. Useful for advanced debugging and system monitoring.
**Fields:**
- **Task Name:** Name of each running task.
- **State:** Current state (Running, Blocked, Suspended).
- **Priority:** Scheduling priority.
- **Core:** CPU core assignment.
- **Stack Free:** Remaining stack memory.
**Step-by-Step Usage:**
1. Expand the card to see all running tasks.
2. Identify tasks with low stack free and high priority.
3. Use this info for advanced debugging and performance tuning.
**Troubleshooting:**
- If a task is stuck in Blocked/Suspended, check for resource deadlocks.
- If stack free is low, increase allocation or optimize code.
**Advanced Tips:**
- Use task info to balance load across CPU cores.
**Example Scenario:**
During heavy network traffic, the MQTT task shows low stack free; optimize message handling.

#### Storage Card
**Header:** `<h3>Storage</h3>`
**Purpose:** Shows flash size, speed, mode, sketch size, free space, MD5, and running partition. Useful for firmware management and storage diagnostics.
**Fields:**
- **Flash Size:** Total onboard storage capacity.
- **Flash Speed:** Operating speed in MHz.
- **Flash Mode:** SPI mode (DIO, QIO, etc.).
- **Sketch Size:** Size of the current firmware image.
- **Free Space:** Remaining space for updates and files.
- **MD5:** Hash of the running firmware for integrity checking.
- **Running Partition:** Active firmware partition.
**Step-by-Step Usage:**
1. Check Free Space before performing OTA updates.
2. Verify MD5 after firmware upload to ensure integrity.
3. Use Flash Mode and Speed for advanced hardware tuning.
**Troubleshooting:**
- If Free Space is low, delete unused files or expand storage.
- If MD5 does not match, re-upload firmware.
**Advanced Tips:**
- Use multiple partitions for safe firmware updates.
**Example Scenario:**
OTA update fails due to low Free Space; clear logs and retry.

#### Software Card
**Header:** `<h3>Software</h3>`
**Purpose:** Displays uptime, reset reason, SDK version, Arduino core version, build date/time, and (optionally) firmware version. Useful for tracking system stability and software environment.
**Fields:**
- **Uptime:** Time since last reset.
- **Reset Reason:** Cause of last reset (Power-on, Watchdog, Software, etc.).
- **SDK Version:** ESP-IDF or Arduino core version.
- **Build Date/Time:** When the firmware was compiled.
- **Firmware Version:** Optional, for tracking releases.
**Step-by-Step Usage:**
1. Monitor Uptime for stability; frequent resets may indicate issues.
2. Check Reset Reason after unexpected reboots.
3. Compare SDK and build info to ensure you are running the latest firmware.
**Troubleshooting:**
- If resets are frequent, check power supply and firmware logs.
- If SDK version is outdated, update firmware.
**Advanced Tips:**
- Use build info for bug reporting and diagnostics.
**Example Scenario:**
Device resets every hour; Reset Reason shows Watchdog, indicating a stuck task.

#### Modem Information Card (optional)
**Header:** `<h3>Modem Information</h3>`
**Purpose:** Shows modem hardware, firmware version, build date, crystal, transceiver, author, and Git ID. Only present if modem firmware version tracking is enabled.
**Fields:**
- **Modem Hardware:** Model and revision of the modem board.
- **Firmware Version:** Current modem firmware.
- **Build Date:** When modem firmware was compiled.
- **Crystal:** Reference oscillator frequency.
- **Transceiver:** Type of RF chip used.
- **Author:** Firmware author or maintainer.
- **Git ID:** Source code commit identifier.
**Step-by-Step Usage:**
1. Check Modem Hardware and Firmware Version for compatibility.
2. Use Build Date and Git ID for troubleshooting and support.
**Troubleshooting:**
- If modem is not detected, check hardware connections and firmware compatibility.
- If firmware version is outdated, update modem firmware on the Firmware page. The BOOT and RESET wires to the modem are needed for this.
- "The modem chip is locked by the seller": click **Unlock and update**. This wipes the old modem firmware and writes the one you chose, so first check that it is the right file for your board (single or dual, and the crystal).
- After a failed update, click **Restart hotspot** to use the radio again.
**Advanced Tips:**
- Use Git ID for precise bug tracking and support requests.

**The LEDs on the modem:**
The one that blinks all the time is the service LED:

| Service LED | Meaning |
|---|---|
| A few quick blinks together with the other LEDs | The modem starts (self-test) |
| Slow blinking | The modem has power, but the hotspot has not started it yet |
| Fast blinking | The modem is started, all OK |
| No blinking | The modem hangs or is in update mode, or the LED is set to always on or off (below) |

The other LEDs show transmit, receive and the mode. With more than one mode on, the mode LEDs blink in turn while the modem scans.

Is the blinking annoying, for example in a see-through case? With modem firmware **1.6.2 or newer**, open **Modem Settings** and choose under **Modem LED**: blinking, a short blink every 20 seconds, always on or always off. Click **Apply now**: it is saved and works at once, without a restart. **As the modem firmware** leaves it as it was made. Until the hotspot has started the modem, the LED still blinks slowly.

With older modem firmware the choice is grey. For a single modem with a **14.7456 MHz** crystal (MMDVM_HS_Hat, check the card first), choose **Single MMDVM Modem v1.6.6** on the Firmware page, under **Update Options**, and click **Download & Flash**. After that the choice works.

If you want to stay on 1.6.1, there are two versions of it with a fixed LED:
- **Single MMDVM Modem v1.6.1, LED always on:** a power light. It still blinks slowly until the hotspot has started the modem.
- **Single MMDVM Modem v1.6.1, LED always off.**

When the LED is not blinking all the time, the mode LEDs only light up during a call. These two are for single modems with a **14.7456 MHz** crystal (MMDVM_HS_Hat): check the card first. If on and off are swapped on your board, choose the other one. To go back, choose **Single MMDVM Modem v1.6.1**, the one without an LED text.

**Example Scenario:**
After a firmware update, modem fails to initialize; check Modem Information Card for mismatched versions.

---

## 7. System Hardware Page (Detailed)

### System Hardware Page Overview
The System Hardware Page is where you configure all physical connections and peripherals. Use it to:
- Set GPIO pins for LED and button
- Enable and configure OLED display
- Enable and configure SD card SPI interface
- Save and reboot hardware settings

#### How to Use the System Hardware Page
1. **Set LED & Button Settings Card** to match your hardware wiring. Use Save/Reset buttons to apply or revert changes.
2. **Configure OLED Settings Card** for display type, I2C pins, address, and resolution. Enable OLED for live status.
3. **Configure SD Card Settings Card** for SPI pins and enable SD card for database and file storage.
4. **Click Save All & Reboot** after making changes to apply settings and restart the device.

#### Troubleshooting the System Hardware Page
- If LED or button does not work, check pin assignments and wiring.
- If OLED does not display, verify I2C pins, address, and enable setting.
- If SD card is not detected, check SPI pins and card format.
- Use Reset to Default to restore factory settings if needed.

#### Advanced Tips
- Use advanced pin configuration for custom hardware setups.
- Match OLED resolution to your display for best results.
- Use SD card for large databases and log storage.

---

#### LED & Button Settings Card
**Header:** `<h3>LED & Button Settings</h3>`
**Purpose:** Configure GPIO pins for the status LED and OLED toggle button. Includes input fields for pin numbers and save/reset buttons.
**Fields:**
- **LED Pin:** GPIO number for the status LED. On = network connected, blinking = no network yet, very fast blinking = downloading the user database. The TFT boards do not have this LED. The blinking LED on the modem board is another one, see "The LEDs on the modem" below the Modem Information Card.
- **Button Pin:** GPIO number for the user button. Used to toggle OLED display or trigger user actions.
- **Save Button:** Saves current pin configuration to non-volatile storage.
- **Reset Button:** Restores default pin settings.
**Step-by-Step Usage:**
1. Enter the correct GPIO numbers for your hardware wiring.
2. Click Save to apply changes; the device will update pin assignments immediately.
3. Use Reset to revert to factory defaults if needed.
**Troubleshooting:**
- If LED does not light, check wiring and pin assignment.
- If button is unresponsive, verify pin number and physical connection.
**Advanced Tips:**
- Use alternate GPIOs for custom hardware setups.
- Assign button to trigger additional actions via firmware customization.
**Example Scenario:**
You install a new LED on GPIO 2; update the pin in this card and click Save.

#### OLED Settings Card
**Header:** `<h3>OLED Settings</h3>`
**Purpose:**
- Enable/disable OLED display, configure I2C pins, address, width, and height. Includes advanced pin configuration and save/reset controls.
**Fields:**
- **Enable OLED:** Checkbox to turn OLED display on or off.
- **I2C SDA Pin:** GPIO for I2C data line.
- **I2C SCL Pin:** GPIO for I2C clock line.
- **I2C Address:** Hex address of the OLED module (usually 0x3C or 0x78).
- **Width/Height:** Pixel dimensions of the display (e.g., 128x64).
- **Save Button:** Saves OLED configuration.
- **Reset Button:** Restores default OLED settings.
**Step-by-Step Usage:**
1. Enable OLED and enter correct I2C pins and address for your display.
2. Set width and height to match your OLED module.
3. Click Save to apply changes; the display will update immediately.
4. Use Reset to revert to factory defaults.
**Troubleshooting:**
- If OLED does not display, check wiring, I2C pins, and address.
- If display is garbled, verify width/height settings.
**Advanced Tips:**
- Use custom I2C addresses for multiple displays.
- Adjust resolution for different OLED models.
**Example Scenario:**
You upgrade to a 128x32 OLED; update width/height and save settings.

#### SD Card Settings Card
**Header:** `<h3>SD Card Settings</h3>`
**Purpose:** Enable/disable SD card, configure SPI pins (MISO, MOSI, SCLK, CS). Includes advanced pin configuration and save/reset controls.
**Fields:**
- **Enable SD Card:** Checkbox to turn SD card support on or off.
- **SPI MISO Pin:** GPIO for SPI data in.
- **SPI MOSI Pin:** GPIO for SPI data out.
- **SPI SCLK Pin:** GPIO for SPI clock.
- **SPI CS Pin:** GPIO for chip select.
- **Save Button:** Saves SD card configuration.
- **Reset Button:** Restores default SD card settings.
**Step-by-Step Usage:**
1. Enable SD card and enter correct SPI pin numbers for your hardware.
2. Click Save to apply changes; the device will attempt to mount the SD card.
3. Use Reset to revert to factory defaults.
**Troubleshooting:**
- If SD card is not detected, check hardware and format (FAT32 recommended).
- If file operations fail, verify card integrity and free space.
**Advanced Tips:**
- Use high-speed SD cards for large databases and logs.
- Assign alternate SPI pins for custom hardware.
**Example Scenario:**
You add an SD card module; configure pins and enable support in this card.

#### Save All & Reboot
**Button:** `Save All & Reboot`
**Purpose:** Applies all hardware settings and reboots the device for changes to take effect.
**Step-by-Step Usage:**
1. After configuring LED, OLED, and SD card settings, click Save All & Reboot.
2. Device will restart and apply all new hardware configurations.
**Troubleshooting:**
- If device does not reboot, check power supply and firmware stability.
- If settings are not applied, verify save operations and try again.
**Advanced Tips:**
- Use Save All & Reboot after multiple changes to ensure all settings are synchronized.
**Example Scenario:**
You change both OLED and SD card settings; use this button to apply all changes at once.

---

## 8. System Status Page (Detailed)

### System Status Page Overview
The System Status Page is your live monitor for station identity, network, modem, and VPN health. Use it to:
- Confirm callsign, DMR ID, and enabled modes
- Check WiFi and Ethernet connection status
- Monitor modem health and firmware
- Review WireGuard VPN status

#### How to Use the System Status Page
1. **Review Station Information Card** for callsign, DMR ID, SSID, and enabled modes. Ensure correct configuration.
2. **Check WiFi Status Card** for connection details, signal strength, and AP mode info.
3. **Check Ethernet Status Card** for wired connection status and details (if enabled).
4. **Monitor MMDVM Hardware Status Card** for modem readiness, frequencies, and firmware info.
5. **Review WireGuard Status Card** for VPN connection, endpoint, and allowed IPs.

#### Troubleshooting the System Status Page
- If station info is incorrect, update callsign and DMR ID in setup.
- If WiFi/Ethernet is disconnected, check network settings and cables.
- If modem is not ready, check hardware connections and firmware.
- If VPN is not connected, verify WireGuard configuration and endpoint.

#### Advanced Tips
- Use MAC address and link speed info for advanced network diagnostics.
- Monitor modem build date and Git ID for firmware tracking.
- Use allowed IPs and DNS info for VPN routing.

---

#### Station Information Card
**Header:** `<h3>Station Information</h3>`
**Purpose:** Shows callsign, DMR ID, SSID, and enabled modes. Indicates configuration status and provides a summary of station identity.
**Fields:**
- **Callsign:** Your amateur radio callsign, confirming device identity.
- **DMR ID:** Unique identifier for DMR networks.
- **SSID:** WiFi network name the device is connected to.
- **Enabled Modes:** List of all active digital voice and paging modes.
- **Status Indicator:** Visual cue (color or icon) for configuration completeness.
**Step-by-Step Usage:**
1. Confirm your callsign and DMR ID are correct; update via setup if needed.
2. Check SSID to verify network connection.
3. Review enabled modes to ensure desired operation.
**Troubleshooting:**
- If callsign or DMR ID is missing, complete setup via the First-time Setup Card.
- If SSID is incorrect, reconnect to the correct WiFi network.
**Advanced Tips:**
- Use enabled modes list to quickly verify system configuration after firmware updates.
**Example Scenario:**
You change your DMR ID; verify the update here before transmitting.

#### WiFi Status Card
**Header:** `<h3>WiFi Status</h3>`
**Purpose:** Displays WiFi connection status, SSID, IP address, gateway, subnet, DNS, signal strength, channel, MAC address, and AP mode info. Useful for network diagnostics.
**Fields:**
- **SSID:** Name of the connected WiFi network.
- **IP Address:** Device’s assigned IP on the network.
- **Gateway:** Router IP address.
- **Subnet:** Network mask.
- **DNS:** Domain Name Server address.
- **Signal Strength:** RSSI value, shown as bars or dBm.
- **Channel:** WiFi channel in use.
- **MAC Address:** Device’s hardware network address.
- **AP Mode Info:** Indicates if device is running as an access point.
- **Scan Button:** Initiates scan for available networks.
- **Connect Button:** Connects to selected network.
**Step-by-Step Usage:**
1. Review SSID and signal strength for connection quality.
2. Use Scan to find available networks; select and Connect as needed.
3. Check IP, gateway, and DNS for troubleshooting connectivity.
**Troubleshooting:**
- If signal is weak, move device closer to router.
- If IP is missing, check DHCP settings.
**Advanced Tips:**
- Use AP mode for direct device access in the field.
**Example Scenario:**
You move the hotspot to a new location; use Scan and Connect to join a new WiFi network.

#### Ethernet Status Card
**Header:** `<h3>Ethernet Status</h3>`
**Purpose:** Shows Ethernet connection status, IP, gateway, subnet, DNS, MAC address, link speed, and duplex. Only present if Ethernet is enabled.
**Fields:**
- **Connection Status:** Indicates if Ethernet is active.
- **IP Address:** Device’s wired network IP.
- **Gateway:** Router IP address.
- **Subnet:** Network mask.
- **DNS:** Domain Name Server address.
- **MAC Address:** Hardware address for Ethernet.
- **Link Speed:** Connection speed (e.g., 100Mbps).
- **Duplex:** Full or half duplex mode.
**Step-by-Step Usage:**
1. Confirm connection status is active.
2. Review IP, gateway, and DNS for network diagnostics.
3. Check link speed and duplex for optimal performance.
**Troubleshooting:**
- If connection is down, check cable and router.
- If link speed is low, verify cable and switch compatibility.
**Advanced Tips:**
- Use full duplex for best performance in busy networks.
**Example Scenario:**
You connect the hotspot to a new switch; verify link speed and duplex here.

#### MMDVM Hardware Status Card
**Header:** `<h3>MMDVM Hardware Status</h3>`
**Purpose:** Indicates modem readiness, RX/TX frequency, color code, power level, modem hardware, firmware version, build date, crystal, chip, author, and Git ID. Useful for hardware diagnostics.
**Fields:**
- **Modem Ready:** Shows if modem is initialized and ready.
- **RX/TX Frequency:** Current receive/transmit frequencies.
- **Color Code:** DMR color code in use.
- **Power Level:** RF output power setting.
- **Modem Hardware:** Model and revision.
- **Firmware Version:** Current modem firmware.
- **Build Date:** Firmware compilation date.
- **Crystal:** Reference oscillator frequency.
- **Chip:** RF chip type.
- **Author:** Firmware author.
- **Git ID:** Source code commit identifier.
- **Reboot Modem Button:** Restarts modem hardware.
**Step-by-Step Usage:**
1. Confirm modem is ready before transmitting.
2. Review RX/TX frequencies and color code for correct operation.
3. Use Reboot Modem if hardware is unresponsive.
**Troubleshooting:**
- If modem is not ready, check hardware connections and firmware.
- If frequencies are incorrect, update settings in mode configuration.
**Advanced Tips:**
- Use Git ID for precise bug tracking and support.
**Example Scenario:**
After a firmware update, modem fails to initialize; use Reboot Modem and check status fields.

#### WireGuard Status Card
**Header:** `<h3>WireGuard Status</h3>`
**Purpose:** Shows VPN connection status, local IP, endpoint, port, DNS, and allowed IPs. Useful for secure remote access and VPN diagnostics.
**Fields:**
- **VPN Connection Status:** Indicates if tunnel is active.
- **Local IP:** Device’s VPN-assigned IP.
- **Endpoint:** Remote VPN server address.
- **Port:** WireGuard UDP port.
- **DNS:** VPN DNS server.
- **Allowed IPs:** List of IPs routed through VPN.
- **Connect/Disconnect Button:** Toggles VPN connection.
**Step-by-Step Usage:**
1. Confirm VPN connection status is active for remote access.
2. Review endpoint and allowed IPs for correct routing.
3. Use Connect/Disconnect to manage VPN session.
**Troubleshooting:**
- If VPN does not connect, verify endpoint and credentials.
- If routing is incorrect, update allowed IPs.
**Advanced Tips:**
- Use VPN for secure remote management and telemetry.
**Example Scenario:**
You need to access the hotspot remotely; use Connect to establish VPN and verify local IP.

---

## 9. System Files Page (Detailed)

### System Files Page Overview
The System Files Page is your file manager for internal flash and SD card storage. Use it to:
- Browse, upload, download, and delete files
- Install bootlogo packs
- Manage databases and logs

#### How to Use the System Files Page
1. **Use LittleFS File Browser Card** to manage files in internal flash. Upload new files or download backups.
2. **Use SD Card Browser Card** to manage files on the SD card. Store large databases and logs here.
3. **Use Bootlogos Installer Card** to download and install new bootlogo packs for the OLED display.

#### Troubleshooting the System Files Page
- If files do not upload/download, check browser compatibility and network connection.
- If SD card is not detected, check hardware and format.
- If bootlogo install fails, verify file integrity and storage space.

#### Advanced Tips
- Use SD card for large databases to improve performance.
- Regularly backup configuration and log files.
- Use file browser to update firmware manually if needed.

---

#### LittleFS File Browser Card
**Header:** `<h3>LittleFS File Browser</h3>`
**Purpose:** Browse, upload, download, and delete files stored in internal flash memory.
**Fields:**
- **File List:** Table of all files in internal flash, showing name, size, and date modified.
- **Upload Button:** Opens file picker to upload new files to flash.
- **Download Button:** Downloads selected file to your computer.
- **Delete Button:** Removes selected file from flash storage.
- **Refresh Button:** Reloads file list to show latest changes.
**Step-by-Step Usage:**
1. Use File List to browse available files.
2. Click Upload to add new files (e.g., config, database).
3. Select a file and click Download to save a backup.
4. Select a file and click Delete to remove it.
5. Click Refresh after file operations to update the list.
**Troubleshooting:**
- If upload fails, check file size and format.
- If download does not start, check browser compatibility.
- If delete fails, verify file permissions and free space.
**Advanced Tips:**
- Use file browser to manually update firmware or configuration files.
- Regularly backup important files before making changes.
**Example Scenario:**
You want to update the DMR database; upload the new file and delete the old one.

#### SD Card Browser Card
**Header:** `<h3>SD Card Browser</h3>`
**Purpose:** Browse, upload, download, and delete files stored on the SD card.
**Fields:**
- **File List:** Table of all files on SD card, showing name, size, and date modified.
- **Upload Button:** Opens file picker to upload new files to SD card.
- **Download Button:** Downloads selected file to your computer.
- **Delete Button:** Removes selected file from SD card.
- **Refresh Button:** Reloads file list to show latest changes.
**Step-by-Step Usage:**
1. Use File List to browse SD card contents.
2. Click Upload to add new files (e.g., logs, databases).
3. Select a file and click Download to save a backup.
4. Select a file and click Delete to remove it.
5. Click Refresh after file operations to update the list.
**Troubleshooting:**
- If SD card is not detected, check hardware and format (FAT32 recommended).
- If upload/download fails, check file size and browser compatibility.
- If delete fails, verify file permissions and free space.
**Advanced Tips:**
- Use SD card for large databases and log files to save internal flash space.
- Regularly backup SD card files to your computer.
**Example Scenario:**
You want to archive log files; download them from SD card and delete old entries.

#### Bootlogos Installer Card
**Header:** `<h3>Bootlogos Installer</h3>`
**Purpose:** Download and install bootlogo packs for the device’s display.
**TFT boards:** they use the colour logo pack. You can also choose the logo with the knob: **Settings > Boot logo** ([section 13](#boot-logo)).
**Fields:**
- **Bootlogo List:** Table of available bootlogo packs, showing name and preview.
- **Download Button:** Downloads selected bootlogo pack from server.
- **Install Button:** Installs selected bootlogo pack to device.
- **Delete Button:** Removes bootlogo pack from device storage.
- **Refresh Button:** Reloads bootlogo list to show latest changes.
**Step-by-Step Usage:**
1. Browse Bootlogo List to preview available packs.
2. Click Download to fetch new bootlogo packs.
3. Select a pack and click Install to apply it to the device.
4. Select a pack and click Delete to remove it.
5. Click Refresh after operations to update the list.
**Troubleshooting:**
- If download fails, check network connection and server status.
- If install fails, verify free space and file integrity.
- If delete fails, check file permissions.
**Advanced Tips:**
- Use custom bootlogos for club branding or personal identification.
- Regularly update bootlogos for new features or events.
**Example Scenario:**
You want to display your club logo on startup; download and install the custom bootlogo pack.

#### Boot Screen Maker Card
**Where:** System Extras page (`/system-extra`).
**Purpose:** Make your own boot logo in the browser, from your callsign or a picture. The TFT version comes from Fernando's (PU2TQF) Community Edition, all credit to him; the OLED version was added here.
**Fields:**
- **Text:** your callsign (filled in already) and an optional second line. Or choose a **picture**: fitted in, or cropped to fill the screen.
- **TFT boards:** text and background colour. The logo is 320x170 in colour; the bottom strip with the credits and the version stays.
- **OLED boards:** threshold or dithered, and invert. The logo is 128x64 in black and white.
- **Name:** the name the logo is kept under. It follows the callsign / first line, or the picture's file name, until you type one.
- **Save:** the browser makes the logo file and sends it to the hotspot. **Default** goes back to the normal boot screen.
**Step-by-Step Usage:**
1. Open System Extras and go to Boot Screen Maker.
2. Check the callsign, add a second line or choose a picture, and set the colours.
3. Check the preview and the name, then click Save.
4. TFT: the logo shows for 3 seconds right away, and at every start. OLED: you see it at the next boot.
**Good to know:**
- The hotspot checks the file while it comes in, and only replaces the logo with a complete, valid file. A failed upload leaves the old logo in place.
- Each logo is also kept in the logo folder under its name (`/bootlogos_tft` on TFT boards, `/bootlogos` on OLED boards). It stays in the screen menu's **Boot logo** list (section 13) and in the file browser after you choose another logo. Saving again under the same name replaces it.
- When the flash is nearly full, that copy is skipped (the logo itself is still saved) and the page says why.

---

## 10. Serial Monitor Page (Detailed)

### Serial Monitor Page Overview
The Serial Monitor Page is your live log viewer and UART status monitor. Use it to:
- View real-time serial logs
- Copy and clear log messages
- Monitor UART status and modem health

#### How to Use the Serial Monitor Page
1. **Use Log Viewer Card** to monitor live logs. Enable auto-scroll for continuous updates.
2. **Use Status Bar Card** to check UART status, baud rate, RX/TX pins, and modem health.
3. **Copy or clear logs** as needed for troubleshooting or record-keeping.

#### Troubleshooting the Serial Monitor Page
- If logs do not appear, check UART connections and baud rate settings.
- If modem health is poor, check hardware and firmware.
- If log copy/clear fails, check browser compatibility.

#### Advanced Tips
- Use log viewer to diagnose firmware and hardware issues.
- Monitor RX/TX pin status for UART troubleshooting.
- Save logs before firmware updates for diagnostics.

---

#### Log Viewer Card
**Header:** `<h3>Log Viewer</h3>`
**Purpose:** Shows serial log messages, with auto-scroll, copy, and clear controls.
**Fields:**
- **Log Output:** Scrollable area displaying real-time serial messages from the device.
- **Auto-Scroll Checkbox:** Toggles automatic scrolling to the latest log entry.
- **Copy Button:** Copies all log messages to clipboard for analysis or sharing.
- **Clear Button:** Deletes all current log messages from the viewer (does not affect device logs).
- **Refresh Button:** Reloads log output from the device.
**Step-by-Step Usage:**
1. Monitor Log Output for real-time system and modem events.
2. Enable Auto-Scroll for continuous updates during troubleshooting.
3. Use Copy to save logs before firmware updates or for bug reports.
4. Use Clear to reset the viewer for new sessions.
5. Click Refresh to reload logs after device events.
**Troubleshooting:**
- If logs do not appear, check UART connections and baud rate settings.
- If Copy or Clear fails, check browser compatibility.
**Advanced Tips:**
- Use logs to diagnose firmware, hardware, and network issues.
- Save logs before major configuration changes for diagnostics.
**Example Scenario:**
You encounter a modem error; copy logs and send to support for analysis.

#### Status Bar Card
**Header:** `<h3>Status Bar</h3>`
**Purpose:** Displays UART status, baud rate, RX/TX pins, and modem health.
**Fields:**
- **UART Status:** Indicates if serial connection is active.
- **Baud Rate:** Current communication speed (e.g., 115200).
- **RX Pin:** GPIO number for UART receive.
- **TX Pin:** GPIO number for UART transmit.
- **Modem Health Indicator:** Visual cue (color or icon) for modem status.
- **Reconnect Button:** Attempts to re-establish UART connection if lost.
**Step-by-Step Usage:**
1. Confirm UART Status is active for log monitoring.
2. Check Baud Rate matches your hardware configuration.
3. Use Reconnect if connection drops or logs stop updating.
**Troubleshooting:**
- If UART is inactive, check cable, pin assignments, and device power.
- If modem health is poor, review logs and check hardware.
**Advanced Tips:**
- Use custom baud rates for advanced hardware setups.
- Monitor RX/TX pin status for troubleshooting serial issues.
**Example Scenario:**
You change UART wiring; update RX/TX pins and use Reconnect to restore logging.

---

## 11. Mode Pages (DMR, YSF, D-Star, P25, NXDN, M17, POCSAG, DAPNET) (Detailed)

### Mode Pages Overview
Each Mode Page is dedicated to a specific digital voice or paging mode. Use them to:
- Enable/disable modes
- Configure IDs, frequencies, talkgroups, and network settings
- View live mode status and diagnostics

#### How to Use the Mode Pages
1. **Use Mode Status Card** to enable/disable the mode and review configuration options.
2. **Use Settings Cards** to set IDs, frequencies, talkgroups, and network/server settings for each mode.
3. **Monitor live status** for activity and diagnostics.

#### Troubleshooting the Mode Pages
- If a mode does not activate, check configuration and hardware compatibility.
- If settings do not save, check browser and firmware version.
- If live status is missing, check network and modem health.

#### Advanced Tips
- Use talkgroup and network settings for advanced routing and connectivity.
- Monitor mode status for firmware and hardware diagnostics.
- Use placeholders for future mode expansion.

---

#### Mode Status Card
**Header:** `<h3>Mode Status</h3>`
**Purpose:** Shows enabled/disabled state and configuration options for the selected mode.
**Fields:**
- **Enable/Disable Toggle:** Switch to activate or deactivate the mode.
- **Status Indicator:** Visual cue (color or icon) for mode activity (active, idle, error).
- **Current State:** Text showing if the mode is running, idle, or in error.
- **Mode Info:** Brief summary of mode type and protocol.
- **Save Button:** Applies changes to mode status.
**Step-by-Step Usage:**
1. Use Enable/Disable Toggle to activate the desired mode.
2. Review Status Indicator and Current State for live feedback.
3. Click Save after making changes to apply them.
**Troubleshooting:**
- If mode does not activate, check hardware compatibility and configuration.
- If error is shown, review logs and mode settings.
**Advanced Tips:**
- Use mode toggles to quickly switch between digital voice and paging protocols.
**Example Scenario:**
You want to test DMR; enable the mode and verify status before transmitting.

#### Settings Cards
**Header:** `<h3>Settings</h3>` (varies by mode)
**Purpose:** Configure IDs, frequencies, talkgroups, network/server settings, and other mode-specific parameters.
**Fields (DMR Example):**
- **DMR ID:** Unique identifier for DMR network.
- **Frequency:** RX/TX frequency in MHz.
- **Color Code:** DMR color code.
- **Talkgroup:** Group ID for communication.
- **Network Server:** Address of DMR server.
- **Backup Server:** Optional, a second server of the same network (same port and password). The hotspot logs in there by itself when the first one has not answered for about a minute.
- **Save Button:** Applies configuration changes.
- **Reset Button:** Restores default settings.
**Fields (POCSAG Example):**
- **RIC:** Recipient Identification Code.
- **Message:** Paging content.
- **Frequency:** Transmission frequency.
- **Save Button:** Applies configuration changes.
- **Reset Button:** Restores default settings.
**Fields (DAPNET Example):**
- **DAPNET API Key:** Authentication token for DAPNET.
- **Server Address:** DAPNET server URL.
- **RIC:** Recipient Identification Code.
- **Save Button:** Applies configuration changes.
- **Reset Button:** Restores default settings.
**Step-by-Step Usage:**
1. Enter required parameters (ID, frequency, talkgroup, etc.) for your mode.
2. Click Save to apply changes; mode will restart if needed.
3. Use Reset to revert to factory defaults.
**Troubleshooting:**
- If settings do not save, check browser compatibility and firmware version.
- If mode does not operate, verify all required fields are filled and correct.
**Advanced Tips:**
- Use advanced settings for custom routing, encryption, or network integration.
- Save configuration before firmware updates to avoid data loss.
**Example Scenario:**
You change DMR frequency; update the field and click Save to apply.

---

#### DMR Page: Talkgroups Card
**Header:** `<h3>Talkgroups</h3>`
**Purpose:** Drop the dynamic talkgroups on the network without a 4000 contact on the radio, and optionally keep only one talkgroup linked.
**Fields:**
- **Last talkgroup called from your radio:** the last group call your radio made on slot 2 (none after a reboot).
- **Disconnect talkgroups (4000):** the hotspot sends the call to 4000 itself, straight to the master: a private call on BrandMeister, TGIF and XLX, a group call to TG 4000 on FreeDMR, ADN and SystemX (chosen from the server name). It is refused while your radio is transmitting or when the hotspot is not logged in to a network; the log says why.
- **One talkgroup at a time** (off by default, saved): when your radio calls a different talkgroup than last time, that call goes out unchanged; when it ends, the hotspot sends 4000 and links the new talkgroup again, so only the new one stays linked.
**Step-by-Step Usage:**
1. Stop transmitting on the radio.
2. Click **Disconnect talkgroups (4000)**. Traffic from the dynamic talkgroups stops within a call or two.
3. Turn on **One talkgroup at a time** if you change talkgroups often and want the old ones dropped automatically.
**Troubleshooting:**
- Nothing happens: check the log for "Unlink refused" (radio transmitting) or "not connected to a network".
- Over the ESP-NOW relay these functions are not available.
**Good to know:**
- The relink is a short call to the new talkgroup, so other stations briefly see your ID without audio.
- On TFT boards the same action is in the knob menu (Talkgroups > "Disconnect talkgroups"), see section 13.
- Thanks to Fernando (PU2TQF, Community Edition) for this feature (pull request #10).

---

#### DMR Page: Favourite Talkgroups Card
**Header:** `<h3>Favourite Talkgroups</h3>`
**Purpose:** Keep the talkgroups you use most and link one with a click, without programming a key-up on the radio.
**Fields:**
- **List:** your favourites on the current network; the linked one is green. **Link** links it, ✕ removes it.
- **TG number / Name / Add:** adds one. On BrandMeister an empty name is filled in from the talkgroup list. Adding the same number again changes its name.
- **Star (☆ / ★)** in the BrandMeister Talkgroups card: adds or removes that talkgroup.
**Good to know:**
- Link sends a short call to the talkgroup on TS2 from your ID, so others can briefly see it without audio. It is a **dynamic** link: it drops after the usual time without traffic. For a permanent one use a static talkgroup (Manager card).
- Your radio only plays the talkgroup when it has it on the channel or in its receive group.
- 16 favourites for all networks together. Each belongs to the network it was added on, and only those of the current network are shown.
- Not available with an XLX reflector or over UniversalMesh.
- They are in the configuration export and in snapshots. On TFT boards they are in the knob menu under **Talkgroups** > **DMR talkgroups**.
- The favourites come from Fernando's (PU2TQF) Community Edition, all credit to him.
**Troubleshooting:**
- "DMR is not the active mode": press **Make active** at the top of the page. "Not connected to the DMR network": wait for the login, or check the hotspot password.

---

#### DMR Page: BrandMeister Manager / TGIF Manager Card
**Header:** `<h3>BrandMeister Manager</h3>` (or **TGIF Manager**). Only shown when the DMR network is BrandMeister or TGIF.
**Purpose:** See and change the **static talkgroups** of your hotspot on the network, like the BM Manager of Pi-Star / WPSD, without the network's SelfCare page. A static talkgroup stays linked until you remove it, also after a reboot or a quiet night (a talkgroup linked by a key-up is dynamic and drops after a while).
**Fields:**
- **ID:** the ID the hotspot logs in with (your DMR ID, or DMR ID + ESSID).
- **Static talkgroups:** the list on the network, each with its time slot (and its name on BrandMeister); ✕ removes one.
- **Add static:** a talkgroup number and a time slot. BrandMeister: on a **simplex** hotspot (RX = TX frequency) use **TS0**, offered first: BrandMeister treats it as a DMO device and only TS0 statics are shown in SelfCare and reach it (a TS1 / TS2 static there gets a note in the list). On a duplex hotspot TS2 or TS1. TGIF: the slots your device supports.
- **Dynamic talkgroups** (BrandMeister only): what is linked dynamically now, and **Drop dynamic talkgroups**.
- **Refresh:** reads the lists again.
- **API key:** the key of your account (BrandMeister) or the token of this device (TGIF).
**Step-by-Step Usage:**
1. **BrandMeister:** in SelfCare go to Profile settings > API keys > Add. BrandMeister shows the long key only once: copy all of it. **TGIF:** in TGIF Self Care, Static Talkgroups & API Tokens, create a token for exactly the ID shown on the card (with the ESSID).
2. Open **API key** on the card, paste it and click **Save key**. The list is read at once.
3. Type a talkgroup, choose the slot, click **Add static**. The list shows the new state.
**Troubleshooting:**
- "API key rejected (401)": the key is wrong, expired or removed: create a new one.
- "This key may not change this hotspot (403)": the key belongs to another account, or the ID / ESSID differs from what the network knows.
- "The network does not know this hotspot ID": the hotspot has not logged in to that network yet.
- "The clock is not set yet": wait a minute after a start (the certificate check needs the time).
**Good to know:**
- The key is stored on the hotspot only: it is never sent back to the browser, and the configuration export, the snapshots and the NVS viewer leave it out. **Remove key** deletes it; **Reset All Settings** does too.
- Reading the BrandMeister list needs no key; adding, removing and dropping do. TGIF needs the token for everything.
- The calls go over HTTPS with the certificate checked (Let's Encrypt).
- From Fernando's (PU2TQF) Community Edition, all credit to him.

---

#### DMR Page: Send Text to My Radio Card
Type a message of up to 63 characters and click **Send**: your DMR radio shows it as a text message, as one from another radio. The [Watch List](#watch-list-page) and the [Net Reminder](#net-reminder-page) can send such a text too.
- It goes to the DMR ID of Hotspot Config, so your radio must have that same ID. It comes from 9999.
- Only your own hotspot sends it, on the DMR channel you use with the hotspot (TS2). It does not go to BrandMeister or another network.
- The hotspot must be in DMR mode, or in DMR > YSF or DMR > NXDN. It waits until the radio is quiet and then sends for about 2 seconds. A call from the network that starts in those seconds loses its first words.
- Letters with accents become plain ones.
- The hotspot does not know if your radio got the text. When your radio is off or out of range, the text is lost.

#### DMR Page: XLX Reflector Card
**Header:** `<h3>XLX Reflector</h3>`
**Purpose:** Use an XLX reflector as the DMR network, by number and module, instead of typing a custom server.
**Step-by-Step Usage:**
1. Type the reflector number (e.g. 950), or click **Browse…** to search the reflector list.
2. Choose the module (A-Z) and click **Link**. The status line shows the reflector and whether it is connected.
**Good to know:** the reflector list (from pistar.uk) is downloaded once and kept on the hotspot, refreshed when it is a week old. Idea from Fernando's Community Edition fork.

---

#### One voice mode at a time
The hotspot runs **one voice mode at a time**: **DMR** (default), **YSF** (System Fusion), **D-Star**, **P25**, **NXDN** or **M17**. Switch on the Home page mode selector, on the mode's own page (**Make active**), or on TFT boards in the knob menu (**Mode**). Switching needs no reboot: the old mode leaves its network and the new one connects; DMR reconnects as soon as you switch back, and YSF, D-Star, P25, NXDN and M17 link their saved reflector or talkgroup when they become active (setting **Link the saved … at start**). (Multi-mode core and YSF: pull request #12 from Fernando; the D-Star, P25, NXDN and M17 modes and pages come from his Community Edition, all credit to him.)

#### TX level
**Purpose:** set how strongly the modem modulates (the deviation, not the power). 128 is normal. Only change it when your radio decodes the hotspot badly.
**Step-by-Step Usage:**
1. Open **Modem Settings** and find **TX level** in the RF Settings card. (TFT boards: also with the knob, Menu > **Radio** > **TX level**, see section 13.)
2. Change it in steps of about 5 and click **Apply now**. There is no reboot: it works at once, or after the current transmission. The page says when the modem has confirmed it.
3. Listen on your radio and repeat until it decodes well. Much higher or lower than 128 makes it worse.
**Good to know:** this is the global level: DMR always uses it. The YSF, D-Star, M17, P25 and NXDN pages can have their own TX level; 0 there means the global one. POCSAG pages always go out at 128.

#### YSF Page
**Purpose:** make YSF the active mode, pick a reflector, YSF settings, link state and last callers.
**Step-by-Step Usage:**
1. Choose a reflector: from the list, by search, by country, from your favourites, or type a host by hand.
2. Link. The status shows the reflector and the link state; the hotspot relinks by itself after a network problem.
3. Mark reflectors you use often as favourites (also used by the TFT menu **YSF reflectors**).

#### D-Star Page
**Purpose:** make D-Star the active mode, link a DCS, XLX or XRF reflector and module, D-Star settings, link state and last callers.
**Step-by-Step Usage:**
1. Choose a reflector from the list (search, type DCS / XLX or XRF, favourites only), or type its name in **Link to** (for example `XLX123`) and pick the module (A-Z).
2. Click **Link**. The status shows the reflector, the protocol (XLX reflectors are linked over DCS, XRF over DExtra) and the link state.
3. A reflector that is not in the list (your own XLX, a test reflector): type its name, its module and its address in **Own host**, then **Link**. The name decides the protocol (XRF = DExtra port 30001, DCS / XLX = DCS port 30051). The own host is saved with the reflector, so the hotspot links it again after a restart; linking a reflector from the list, or **Unlink reflector**, takes it away.
4. Set your radio: RPT1 = your callsign with the hotspot module (shown as **Hotspot (RPT1)**, module B by default), RPT2 = your callsign with G (**Gateway (RPT2)**), UR = CQCQCQ.
**Commands from the radio** (in the UR field, the way ircDDBGateway takes them): `XLX123BL` links XLX123 module B, `       U` unlinks, `       I` reports the link, `       E` is an echo test (what you said comes back when you unkey). With **Reply on the radio after UR commands** on, the hotspot answers with a short transmission that shows text on the radio.
**Settings:** hotspot module, suffix of the replies, TX level (0 = the global level), and **Link the saved reflector at start**.
**Good to know:** REF reflectors (DPlus) need a registered gateway and are not supported; most of them can also be reached through an XLX or DCS reflector. The reflector list comes from Pi-Star's host files and is refreshed when it is a week old. The slow data text of a call (20 characters) is shown in the status and on the display.
(From Fernando's Community Edition, all credit to him.)

#### P25 and NXDN Pages
**Purpose:** make P25 or NXDN the active mode and link a talkgroup. On P25 and NXDN reflectors the number of the reflector is the talkgroup.
**Step-by-Step Usage:**
1. Pick a talkgroup from the list (search, favourites only), type its number, or type a host and port by hand (P25 port 41000, NXDN port 41400).
2. Click **Link**. The status shows the talkgroup, the link state and the last callers.
3. Set the code of your radio: **NAC** for P25 (3 hex digits, default 293; F7E receives any NAC), **RAN** for NXDN (0-63, default 1).
**Settings:** gateway callsign, **Follow the talkgroup of the radio** (a call from the radio to another talkgroup of the list links that talkgroup; TG 9999 unlinks), hang time, TX level, **Link the saved talkgroup at start**.
(Ported from Fernando's Community Edition, all credit to him.)

#### M17 Page
**Purpose:** make M17 the active mode, link an M17 reflector and module, parrot test, M17 settings, link state and last callers.
**Step-by-Step Usage:**
1. Pick a reflector from the list (or search), or type a name, host and port by hand (for a reflector that is not in the list), and choose the module.
2. Click **Link**. The status shows the reflector, the link state and the packets in and out.
3. **Parrot test**: a 3 second test call to the parrot and back, to check that your link works both ways.
**Settings:** hotspot suffix, TX level (0 = global), **Link the saved reflector at start**.
(Ported from Fernando's Community Edition, all credit to him.)

**Listening in the browser:** for D-Star, P25, M17, YSF and NXDN the web player (🔊 button, see **Web player** above) plays the current call through your computer.

#### Cross Modes (menu Cross Modes)
**Purpose:** a radio in one mode talks on a network of another mode, both ways. No vocoder is needed because YSF normal mode (DN), DMR and NXDN carry the same AMBE+2 voice, and YSF wide mode (VW) and P25 the same IMBE voice; only the error correction around it is re-packed. Each cross mode is a mode of its own: make it active with the bar at the top of its page, as any other mode.

**C4FM > DMR** (`/mode-ysf2dmr`, from Fernando's Community Edition, all credit to him)
1. Set the Yaesu to the hotspot frequency, digital mode **DN** (not VW), DG-ID 00.
2. Pick the DMR talkgroup: type the number, or press **Use** in the BrandMeister talkgroup list. Make **C4FM > DMR** active.
3. Talk: the call goes to the talkgroup on TS2 with your DMR ID. Calls on the talkgroup come back to the Yaesu with the DMR station's callsign.
- It uses your DMR network login (not DMR from the UniversalMesh). While the mode is off the page says **Standby** for the DMR network.
- TX level, hang time and low deviation are the YSF page's. A radio in VW / FR or V/D mode 1 is not sent on: the page and the log say "set the radio to DN".

**NXDN > DMR** (`/mode-nxdn2dmr`, built on Fernando's C4FM > DMR and NXDN code)
1. Set the NXDN radio to the hotspot frequency, NXDN 4800 (narrow), with the RAN of the NXDN page.
2. Pick the DMR talkgroup: type the number, or press **Use** in the BrandMeister talkgroup list. Make **NXDN > DMR** active.
3. Talk on any NXDN group: the call goes to the DMR talkgroup on TS2 with your DMR ID.
4. DMR calls on the talkgroup come back to the radio on the NXDN group you called last (the page shows which; until your first call the DMR talkgroup number, or 1 when it is above 65519).
- NXDN IDs have 16 bits: a DMR caller with an ID up to 65519 shows with that ID, others as 65519. The hotspot's screen, the dashboard and the player show the real DMR caller.
- It uses your DMR network login (not DMR from the UniversalMesh). RAN, TX level and hang time are the NXDN page's.

**DMR > NXDN** (`/mode-dmr2nxdn`, built on Fernando's AMBE+2 and NXDN code)
1. Pick an NXDN reflector on the page (the same list as the NXDN page: search, favourites, or a talkgroup and host by hand). Make **DMR > NXDN** active.
2. Set **your NXDN ID** on the page (from radioid.net). NXDN IDs have 16 bits (1-65519): without one the hotspot uses your DMR ID when it fits, else 65519.
3. Call any talkgroup on **TS2** with your DMR radio: the call goes to the reflector with your NXDN ID.
4. The reflector comes back on the talkgroup you called last (**TG 9** until then, or set it on the page): put that talkgroup in your radio's RX group list.
- An NXDN caller shows on your radio with their DMR ID when radioid.net knows their callsign, else with the hotspot's ID; the hotspot's screen and the dashboard show the callsign.
- No DMR network login while it runs; a switch back to DMR logs in again.

**C4FM > NXDN** (`/mode-ysf2nxdn`, built on Fernando's C4FM > DMR and NXDN code)
1. Pick an NXDN reflector on the page (the same list as the NXDN page). Make **C4FM > NXDN** active.
2. Set **your NXDN ID** on the page (the same setting as DMR > NXDN; without one: your DMR ID when it fits, else 65519).
3. Set the Yaesu to **DN** and talk: the call goes to the reflector with your NXDN ID. Calls on the reflector come back to the Yaesu with the caller's callsign (radioid.net, else the NXDN ID).
- TX level, hang time and low deviation are the YSF page's; the RAN for the reflector is the NXDN page's. A radio in VW / FR or V/D mode 1 is not sent on: the page and the log say "set the radio to DN".

**NXDN > YSF** (`/mode-nxdn2ysf`, built on Fernando's C4FM > DMR and NXDN code)
1. Pick a YSF reflector on the page (the same list as the YSF page; FCS rooms on the YSF page). Make **NXDN > YSF** active.
2. Set the NXDN radio to the hotspot frequency, NXDN 4800, with the RAN of the NXDN page, and talk on any group: the call goes to the reflector with your callsign (looked up from the radio's NXDN ID on radioid.net; the hotspot's callsign until then).
3. The reflector comes back on the NXDN group you called last (**TG 1** until then).
- A YSF caller shows on the radio as ID 65519 (or their DMR ID when it fits in 16 bits); the hotspot's screen, the dashboard and the player show the callsign.
- Only callers in **DN** can be heard. Callers in VW / FR need a vocoder: they are counted and the page names the last one.

**C4FM > P25** (`/mode-ysf2p25`, built on Fernando's C4FM and P25 code)
1. Pick a P25 reflector on the page (the same list as the P25 page: search, favourites, or a talkgroup and host by hand). Make **C4FM > P25** active.
2. Set the Yaesu to **VW** (voice wide / full rate, not DN) and talk: the call goes to the reflector with your DMR ID (P25 uses DMR IDs) and the P25 page's NAC.
3. Calls on the reflector come back to the Yaesu in VW with the caller's callsign (DMR ID lookup, else the ID). Encrypted P25 calls are not sent to the radio.
- TX level, hang time and low deviation are the YSF page's. A radio in DN or V/D mode 1 is not sent on: the page and the log say "set the radio to VW".

**P25 > YSF** (`/mode-p252ysf`, built on Fernando's C4FM and P25 code)
1. Pick a YSF reflector on the page (the same list as the YSF page; FCS rooms on the YSF page). Make **P25 > YSF** active.
2. Set the P25 radio to the hotspot frequency with the NAC of the P25 page, and call any talkgroup: the call goes to the reflector in VW with your callsign (looked up from the radio's ID; the hotspot's callsign until then). Encrypted calls are not sent.
3. The reflector comes back on the P25 talkgroup you called last (**TG 1** until then).
- A YSF caller shows on the radio with their DMR ID (looked up from the callsign, else yours); the hotspot's screen, the dashboard and the player show the callsign.
- Only callers in **VW** can be heard. Callers in DN need a vocoder: they are counted and the page names the last one.

**DMR > YSF** (`/mode-dmr2ysf`)
1. Pick a YSF reflector on the page (the same list as the YSF page: search, country, favourites, a host by hand; FCS rooms on the YSF page). Make **DMR > YSF** active.
2. Call any talkgroup on **TS2** with your DMR radio: the call goes to the reflector with your callsign.
3. The reflector comes back on the talkgroup you called last (**TG 9** until then, or set it on the page): put that talkgroup in your radio's RX group list.
- A YSF caller shows on your radio with their DMR ID when radioid.net knows the callsign (from their second call on), else with the hotspot's ID; the Talker Alias shows the callsign and name.
- Only callers in **DN** can be heard. Callers in VW / FR need a vocoder: they are counted and the page names the last one.
- No DMR network login while it runs; a switch back to DMR logs in again.

**Listening in the browser:** the web player plays the cross modes, both ways.

---

## 12. Service Pages (WiFi, Firmware, Admin, MQTT, WireGuard, SD Card) (Detailed)

### Service Pages Overview
Service Pages are your control center for all major system services. Use them to:
- Configure WiFi and network settings
- Update firmware and manage OTA
- Perform admin actions (reset, reboot, clear logs)
- Configure MQTT and WireGuard VPN
- Manage SD card status and files

#### How to Use the Service Pages
1. **Use WiFi Status Card** to scan for networks, select slots, and configure AP settings.
2. **Use Firmware Status Card** to check ESP32 and modem firmware versions, OTA partition, and update progress.
3. **Use Admin Actions Card** for factory reset, reboot, restart services, and clear logs.
4. **Use MQTT Status Card** to configure broker, publish/subscribe, and token settings.
5. **Use WireGuard Status Card** to set up VPN tunnel, endpoint, allowed IPs, and DNS.
6. **Use SD Card Status and File Browser Cards** to manage SD card files and status.

#### Troubleshooting the Service Pages
- If WiFi does not connect, check credentials and signal strength.
- If firmware update fails, check partition space and file integrity.
- If admin actions do not work, check browser and firmware version.
- If MQTT or WireGuard is not working, verify configuration and network access.
- If SD card is not detected, check hardware and format.

#### Advanced Tips
- Use multiple WiFi slots for quick network switching.
- Use OTA updates for remote firmware management.
- Use MQTT and WireGuard for advanced automation and secure remote access.
- Regularly backup SD card files and configuration.

---

#### WiFi Status Card
**Header:** `<h3>WiFi Status</h3>`
**Purpose:** List available networks, show current slot, and configure AP settings.
**Fields:**
- **Network List:** Table of available WiFi networks with SSID, signal strength, and security type.
- **Current Slot:** Indicates which WiFi slot is active (for multi-slot configuration).
- **SSID Field:** Input for network name.
- **Password Field:** Input for WiFi password.
- **AP Mode Toggle:** Switch to enable/disable access point mode.
- **Scan Button:** Scans for available networks.
- **Save This Network:** Saves the slot; used at the next reconnect or reboot.
- **Connect now:** Tries the network at once, without a reboot, and shows the result on the page ("Connected to ..., IP ..., saved in slot N", or "Could not connect, nothing was saved"). It is saved in the slot only when it connects; otherwise the old settings stay. A browser on the network the hotspot leaves loses the page: the hotspot is then at http://<hostname>.local on the new network. Opened over the setup Wi-Fi, that stays on a few minutes so the phone sees the result.
- **Save and leave setup** (only while the setup Wi-Fi is on): saves the slot, closes the setup Wi-Fi and lets the hotspot try its saved networks again, the new one included, without a reboot. For your phone's own hotspot, which is usually off while the phone is on the setup Wi-Fi: press it, switch the phone's hotspot back on, and the hotspot finds it within a minute or two. If no network works, the setup Wi-Fi comes back by itself.
- **Reset Button:** Restores default WiFi settings.
**Step-by-Step Usage:**
1. Click Scan to list available networks.
2. Select a network and enter password if required.
3. Click **Connect now** to join it straight away (saved when it works), or **Save This Network** to keep it for later.
4. On the road over the setup Wi-Fi with your phone's own hotspot: fill it in and click **Save and leave setup**.
6. Use Reset to revert to factory defaults if needed.
**Troubleshooting:**
- If connection fails, check credentials and signal strength.
- If AP mode does not work, verify device supports hotspot mode.
**Advanced Tips:**
- Use multiple slots for quick switching between networks.
- Enable AP mode for direct access in the field.
**Example Scenario:**
You travel to a new site; scan for networks, select one, and connect.

#### Firmware Status Card
**Header:** `<h3>Firmware Status</h3>`
**Purpose:** Display ESP32 and modem firmware versions, OTA partition, and update progress.
**Fields:**
- **ESP32 Firmware Version:** Current running firmware version.
- **Modem Firmware Version:** Current modem firmware version.
- **OTA Partition:** Indicates which partition is active for updates.
- **Update Progress Bar:** Shows status of firmware update.
- **Update Button:** Initiates firmware update process.
- **Rollback Button:** Reverts to previous firmware version.
- **Save Button:** Saves firmware configuration.
**Step-by-Step Usage:**
1. Review current firmware versions for ESP32 and modem.
2. Click Update to start firmware update; monitor progress bar.
3. Use Rollback if update fails or issues arise.
4. Click Save to store configuration.
**Troubleshooting:**
- If update fails, check OTA partition space and file integrity.
- If rollback does not work, verify previous firmware is available.
**Advanced Tips:**
- Use OTA updates for remote management.
- Rollback after failed updates to restore stability.
**Example Scenario:**
You receive a new firmware release; update via this card and monitor progress.

#### Admin Actions Card
**Header:** `<h3>Admin Actions</h3>`
**Purpose:** Factory reset, reboot, restart services, and clear logs.
**Fields:**
- **Factory Reset Button:** Restores all settings to factory defaults.
- **Reboot Button:** Restarts the device.
- **Restart Services Button:** Restarts all system services without rebooting.
- **Clear Logs Button:** Deletes all system and modem logs.
**Step-by-Step Usage:**
1. Use Factory Reset to restore device to original state.
2. Click Reboot to restart device after major changes.
3. Use Restart Services to refresh system without full reboot.
4. Click Clear Logs to remove old log entries.
**Troubleshooting:**
- If reset does not work, check firmware version and device health.
- If logs do not clear, check file permissions.
**Advanced Tips:**
- Use restart services for quick recovery after configuration changes.
- Clear logs before troubleshooting new issues.
**Example Scenario:**
You change network settings; reboot device to apply changes.

#### MQTT Status Card
**Header:** `<h3>MQTT Status</h3>`
**Purpose:** Show broker connection, publish/subscribe status, and token.
**Fields:**
- **Broker Address Field:** Input for MQTT broker URL or IP.
- **Port Field:** Input for broker port.
- **Token Field:** Input for authentication token.
- **Publish Status Indicator:** Shows if device is publishing events.
- **Subscribe Status Indicator:** Shows if device is receiving events.
- **Connect Button:** Initiates connection to broker.
- **Disconnect Button:** Ends broker connection.
- **Save Button:** Saves MQTT configuration. It works at once: MQTT connects again with the new settings, no reboot. On TFT boards MQTT can also be switched on or off with the knob (Menu > Network > Services).
- **Reset Button:** Restores default MQTT settings.
**Step-by-Step Usage:**
1. Enter broker address, port, and token as required.
2. Click Connect to establish MQTT session.
3. Monitor publish/subscribe indicators for activity.
4. Click Save to store configuration.
5. Use Reset to revert to defaults.
**Troubleshooting:**
- If connection fails, check broker address and network access.
- If publish/subscribe does not work, verify token and topic settings.
**Advanced Tips:**
- Use MQTT for automation and remote monitoring.
- Secure broker with authentication token.
**Example Scenario:**
You set up home automation; connect device to MQTT broker and monitor events.

#### MQTT and Telegram: UniversalMesh 112
- **MQTT page, UniversalMesh 112 card:** **Publish 112** (on by default). Received and sent 112 emergency messages are published on topic `mmdvm/mesh/112` as JSON: `dir` (`in` / `out`), `from`, `wijk`, `text`, `time`, `by` (the hotspot).
- **Telegram page, UniversalMesh 112 > Telegram card:** **Forward 112** (on by default). A received 112 is sent to your Telegram chat with the text, the sender, its Wijk, the time and the hotspot that received it. Needs Telegram to be on.
- Both switches apply at once, no reboot.

#### Quiet Hours
Settings > **Hotspot Config**, card **Quiet Hours**. Every day between the two times, for example from 23:00 to 07:00:
- **The screen is off** and calls do not wake it. Turn or push the knob (OLED boards: press the button) to switch it on; a minute after your last input it goes off again. When the quiet hours are over it comes back on.
- **With the knob** (TFT boards): Settings > **Quiet hours**, on / off and the times.
- **A clock** in the top bar shows that quiet hours are switched on: grey, or yellow while it is quiet. On TFT boards and on the web page (on a phone in the menu); a click on the web page opens this card. With a long title or badge the TFT leaves the clock out.
- **No pop-ups:** UniversalMesh Channel 1 and Home messages do not show on the screen. They are in the inbox in the morning.
- **No Telegram messages,** also no forwarded pages. They are not sent later. The test message does work.
- **The watch list tells nothing:** no Telegram, no page, no notice. Its page does show who was heard.
- **No net reminders.** When the quiet hours end before the net starts, the reminder comes then.

**What goes on as always:** a 112 emergency message (screen and Telegram), the radio and every call, pages from DAPNET, and everything on the web page.

It applies at once, without a reboot. The hotspot needs the right time for it (Network Config: time server and time zone): without a clock it is never quiet. The hours are in your backup and snapshots.

#### Watch List Page
Messaging > **Watch List**. You get a message when somebody you want to hear comes on the air, for example "N0CALL is on TG 91". It works in every mode.

**Adding:** click the star next to a call on the main page, use Alerts > **Watch list** in the menu of a TFT board, or type here:
- **A callsign:** `N0CALL` is also N0CALL-7 and N0CALL/P. Type `N0CALL-7` to watch only that one.
- **A talkgroup:** the number, for example `91`. You get a message when anybody starts talking on it.
- **A reflector:** the name as the main page shows it. `REF001` is every module, `REF001 C` only that one.

**In the list:** when each one was last heard, by whom and where (since the hotspot started), four ticks, and a button to remove it. Without ticks there is no message, but the page still shows when it was heard.
- **Screen:** TFT boards show a yellow star on the call screen, in the caller's corner for a callsign, in front of the talkgroup or reflector for one of those. OLED boards show a notice for 10 seconds when the call has ended. A screen that you switched off stays off.
- **Telegram:** a message at once.
- **Pager** (off until you tick it): a page to your own number, for example "N0CALL TG 91 14:32". It goes out when the call is over and the radio is quiet. POCSAG must be on. It is sent as your other pages are, so it also goes into the mesh when you forward POCSAG there, and to Telegram when you forward pages to your own number.
- **DMR text** (off until you tick it): a text message on your own DMR radio, for example "N0CALL is on TG 91 14:32". The hotspot must be in DMR mode. It goes out when the radio is quiet, so on a busy talkgroup it can come late; after 10 minutes of waiting it is dropped. See [Send Text to My Radio](#dmr-page-send-text-to-my-radio-card).

**Good to know:**
- At most 20 entries, and at most one message per entry in 30 minutes. The star on the TFT shows during every call.
- Your own calls never give a message, and in the [quiet hours](#quiet-hours) nothing does.
- The hotspot only sees calls that it receives: whoever is on the main page.
- For Telegram messages, Telegram must be on and set up (Messaging > **Telegram Config**).
- The list is in your backup and snapshots.

#### Band Conditions
Information > **Band Conditions**. How good the HF bands are, by day and by night: **Good**, **Fair** or **Poor** for 80-40, 30-20, 17-15 and 12-10 metres. Off until you switch it on, here or with the knob (Settings > **Conditions**).
- **Now:** the column Day or Night is highlighted, whichever it is at the location in Hotspot Config. The hotspot works that out itself; your location is not sent to anyone.
- **Warning:** a line in orange when there is a magnetic storm (G1 to G5) or a radio blackout (R1 to R5) now, or a storm expected today or tomorrow.
- **Solar flux (SFI):** higher is better for the high bands, 17 to 10 metres.
- **A and K index:** how disturbed the magnetic field of the earth is. Low is good; from K 5 there is a storm.
- Also the sunspots, the X-rays, the magnetic field in words and the expected noise.
- **On TFT boards** there is a main screen with the same table: turn the knob. It is not there while Band Conditions are off.

The hotspot gets the data every 3 hours, when the radio is quiet, and keeps it after a restart. It needs the internet and the right time. When a download fails, the page shows the last data with its time; when that is old too, only the numbers of NOAA. The conditions are a calculation for the whole world, not a measurement at your place.

The data comes from [HAMQSL.com](https://www.hamqsl.com/solar.html), by Paul Herrman, N0NBH. The warnings come from the [NOAA Space Weather Prediction Center](https://www.swpc.noaa.gov/).

#### Net Reminder Page
Messaging > **Net Reminder**. You get a reminder a few minutes before a net starts, on the screen, in Telegram, on your pager or as a text on your DMR radio, for example "Sunday net at 20:00 on TG 204, in 10 minutes".

**Adding:**
- **Day and time:** one day of the week or every day, in the local time of the hotspot. The page shows what time it is there.
- **Talkgroup or reflector:** a number such as `204`, or a name such as `REF001 C`. With a name for the net you can leave it empty.
- **Name:** what you want to call it. With a talkgroup or reflector you can leave it empty.
- **Reminder:** at the start, or 5 to 60 minutes before.

**In the list:** the net that comes first is at the top, with how long it takes until it starts. Without ticks there is no reminder, for example in the holidays, but the net stays on the list.
- **Screen:** a notice with the name, the time, the talkgroup and the minutes left, for 10 seconds, also during a call (you keep hearing it). While you are in the menu of a TFT board it waits. The TFT screen switches on for it when it timed out. A screen that you switched off stays off.
- **Telegram:** a message at once.
- **Pager** (off until you tick it): a page to your own number, for example "Sunday net 20:00 TG 204". It goes out when the radio is quiet, so on a busy talkgroup it can come late. POCSAG must be on.
- **DMR text** (off until you tick it): the reminder as a text message on your own DMR radio. The hotspot must be in DMR mode. It goes out when the radio is quiet, so on a busy talkgroup it can come late; after 10 minutes of waiting it is dropped. See [Send Text to My Radio](#dmr-page-send-text-to-my-radio-card).

**Good to know:**
- At most 10 nets, and one reminder for each time a net is on. After a restart in the last minutes before a net it can come a second time.
- There are no reminders in the [quiet hours](#quiet-hours).
- The hotspot needs the right time (Network Config: time server and time zone), and for Telegram messages Telegram must be on (Messaging > **Telegram Config**).
- The hotspot does not link the talkgroup or reflector for you.
- **With the knob** (TFT boards): Alerts > **Net reminder** shows your nets, and there you can add, change and remove them and switch the four ways on / off.
- The list is in your backup and snapshots.

#### UniversalMesh Page: Coordinator
In the **Mesh Status** card. The first dot is the coordinator: green = found, orange = searching or no answer, grey = UniversalMesh off.

**Use coordinator:** which coordinator the hotspot uses. The list shows the ones it hears, with name, address and signal.
- **Automatic** (the default): the first one that answers. When it is silent for about 3 minutes, the hotspot takes another one that answers.
- **One you choose:** the hotspot uses only that one. When it does not answer, the dot turns orange with **no answer from coordinator**, and the hotspot waits until it is back.

A choice applies at once, without a reboot, and is kept across a reboot. **Only coordinators on the Wi-Fi channel of your hotspot are in the list:** one on another channel cannot be heard. On TFT boards the same choice is in the knob menu: UniversalMesh > **Coordinator**.

#### UniversalMesh Page: Home channel
An encrypted channel of your own, inside your Wijk. Only devices with the same name, salt and key can read it.

1. Fill in the **name** (at most 23 characters), the **salt** (at most 31, may be empty) and the **key** (16 to 32 characters), exactly as on your coordinator, also the capitals and spaces. Click **Save**.
2. Look at the dot:
	- **Green:** something was heard on the channel, a message or a reading of a sensor, so the three are right.
	- **Orange:** nothing heard yet. Nobody sent anything, or one of the three is different.
	- **Grey:** no Home channel set, or UniversalMesh is off.

- **Remove:** switches the channel off and forgets the name, salt and key.
- The page never shows a saved key. Leave the field empty to keep it.
- The messages are in **Mesh Messages** (below), marked **Home**. Readings of sensors are not shown there.
- The log shows who sent a Home message and how long it was, not the text.

#### UniversalMesh Page: Pop-ups on the screen
Show a new message on the hotspot's screen for a few seconds, when no call is on. Both switches are on by default and apply at once, without a reboot.

- **Ch 1 messages:** the Channel 1 chat.
- **Home messages:** only shown when a Home channel is set.

Off: the message still comes into **Mesh Messages**. A 112 always shows. On TFT boards the same two switches are in the UniversalMesh menu.

#### UniversalMesh Page: Mesh Messages Card
**Header:** `<h3>Mesh Messages</h3>` (below the settings cards of the UniversalMesh page)
**Purpose:** The Channel 1 chat, Home channel and 112 emergency messages of the mesh: read them, send them, delete them.
**Fields:**
- **Inbox:** the last 20 messages, newest first, with channel, sender and its Wijk (by name when known), time and text. 112 is red, messages sent by this hotspot are blue, unread ones say **new**. Refreshes every 5 seconds. The header shows how many are new.
- **× on a message:** deletes that message.
- **Clear messages:** deletes all of them (after a confirmation).
- **Send box:** type a text, choose **own Wijk** or **all Wijks**, and click **Send Ch 1**. **Send Home** (only with a Home channel) is encrypted and always goes to your own Wijk. **Send 112** always goes to every Wijk, after a confirmation.
**Step-by-Step Usage:**
1. Open the UniversalMesh page; the inbox loads by itself. What you see counts as read.
2. To chat, type a message, pick own Wijk or all Wijks, and click Send Ch 1. The result shows under the box, and the message is added to the inbox as sent.
3. For an emergency, type the message and click Send 112, then confirm. Every hotspot and display in the mesh gets a red alarm.
4. Click × to delete a message you no longer need, or Clear messages to empty the inbox.
**Good to know:**
- The inbox is kept across a reboot. Messages from before the reboot that came in without a clock time say "before the last reboot".
- The same 112 cannot be sent twice within a minute: the mesh blocks it, and the page says so.
- When you delete a message on the device and then click × on the page before it reloads, the page says "that message is no longer in the inbox" and nothing else is deleted.
- Received 112s can also go to Telegram and MQTT (above).

#### WireGuard Status Card
**Header:** `<h3>WireGuard Status</h3>`
**Purpose:** Show tunnel state, endpoint, allowed IPs, and DNS.
**Fields:**
- **Tunnel State Indicator:** Shows if VPN tunnel is active.
- **Endpoint Field:** Input for remote VPN server address.
- **Port Field:** Input for WireGuard UDP port.
- **Allowed IPs Field:** Input for IPs routed through VPN.
- **DNS Field:** Input for VPN DNS server.
- **Enable WireGuard:** Switches the tunnel on or off.
- **Save Buttons:** Save the settings and use them at once, without a reboot.
- **Reset Button:** Restores default VPN settings.
**Step-by-Step Usage:**
1. Enter endpoint, port, allowed IPs, and DNS as required.
2. Switch on **Enable WireGuard** and click **Save All**.
3. The status says **Connected** when your server has answered. Until then the hotspot uses the normal internet.
4. Use Reset to revert to defaults.
**Troubleshooting:**
- If the status stays on "Waiting for an answer", check the keys, the endpoint and the port.
- If routing is incorrect, update allowed IPs and DNS.
**Advanced Tips:**
- Use VPN for secure remote access and telemetry.
- Route only necessary IPs for security.
**Example Scenario:**
You need secure remote access; configure WireGuard and connect.

#### SD Card Status Card
**Header:** `<h3>SD Card Status</h3>`
**Purpose:** Show mounted state, space, and filesystem info.
**Fields:**
- **Mounted State Indicator:** Shows if SD card is mounted and accessible.
- **Total Space:** Displays total SD card capacity.
- **Free Space:** Shows available space for files.
- **Filesystem Type:** Indicates format (e.g., FAT32).
- **Refresh Button:** Reloads SD card status.
**Step-by-Step Usage:**
1. Confirm SD card is mounted and accessible.
2. Review total and free space before uploading files.
3. Click Refresh to update status after file operations.
**Troubleshooting:**
- If SD card is not mounted, check hardware and format.
- If space is low, delete old files or expand capacity.
**Advanced Tips:**
- Use high-capacity cards for large databases and logs.
- Format card to recommended filesystem for best compatibility.
**Example Scenario:**
You add a new SD card; check status and free space before uploading data.

#### File Browser Card
**Header:** `<h3>File Browser</h3>`
**Purpose:** Browse, upload, download, and delete files on the SD card.
**Fields:**
- **File List:** Table of all files on SD card, showing name, size, and date modified.
- **Upload Button:** Opens file picker to upload new files.
- **Download Button:** Downloads selected file to your computer.
- **Delete Button:** Removes selected file from SD card.
- **Refresh Button:** Reloads file list to show latest changes.
**Step-by-Step Usage:**
1. Use File List to browse SD card contents.
2. Click Upload to add new files (e.g., logs, databases).
3. Select a file and click Download to save a backup.
4. Select a file and click Delete to remove it.
5. Click Refresh after file operations to update the list.
**Troubleshooting:**
- If upload/download fails, check file size and browser compatibility.
- If delete fails, verify file permissions and free space.
**Advanced Tips:**
- Use SD card for large databases and log files to save internal flash space.
- Regularly backup SD card files to your computer.
**Example Scenario:**
You want to archive log files; download them from SD card and delete old entries.

---

## 13. TFT Boards: Screen and Knob

This section is for the boards with a colour screen: the commercial 1.9" TFT pocket hotspot and the LilyGO T-Display-S3 with an MMDVM_HS modem. The ETH-Elite uses an OLED and has none of this.

### Controls
| Control | On the pages | In the menu |
|---|---|---|
| **Turn the knob** / **button 2** | next / previous page | move up / down |
| **Push** (knob or button 1) | brightness: full → mid → dim → off | open the item / change it |
| **Hold** (long push) | open the menu | back (or straight to the main screen from a sub-screen) |

The web home page has the same left / right / push buttons and a live view of the screen; the small ⛶ button shows it full-screen (close with ×, a click outside it, or Escape). OLED boards have the same live view and full-screen button for their OLED.

During the boot screen, **press 3 times** for recovery: a confirmation screen follows, press 3 times again to clear all settings and restart.

<table>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/boot-default.png" width="250" alt="Start-up, no logo chosen"><br><sub>Start-up, no logo chosen</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/boot-logo.png" width="250" alt="Start-up with a colour logo"><br><sub>Start-up with a colour logo</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/boot-recovery.png" width="250" alt="After 3 pushes: recovery"><br><sub>After 3 pushes: recovery</sub></td>
</tr>
</table>

*The pictures in this section are drawn by the firmware itself with made-up data: the callsigns, people, Wi-Fi networks and reflectors in them do not exist.*

### Pages
Turning the knob cycles through these pages:
1. **Main:** the live call (callsign, name, flag, world map, talkgroup and slot) or, when it is quiet, the last station heard. When the caller is close to you (within about 4,400 km, so most of Europe from the Netherlands), the map **zooms in** to show you and the caller's whole country with borders, the same way as the web Live View; a caller from your own country zooms to that country. Farther callers show the whole world. Needs your location (Hotspot Config latitude / longitude). Long names and places show in smaller letters; the region is left out when it is the same as the city or the country.
   With **Call screen: big text** (menu) this page shows the caller without the map, in large, smooth type that reads from a distance: the callsign, the flag (large and sharp) top right, the name, then "city, state" and the country, the talkgroup bottom left (during a call with its name next to it on BrandMeister, once the hotspot has the talkgroup list: open the DMR page once) and the call's duration bottom right ("LAST HEARD" and the time when it is quiet). The slot (TS1 / TS2) only shows on a duplex hotspot; a simplex hotspot is always TS2. A "city, state" too long for the large text shows in smaller text; words like "Region" or "Province" at the end of a region name are left out, and so is a state with the same name as the city or the country, or one that says nothing ("All Regions"). Names and places with accented letters (Kraków, São Paulo) show their accents.
2. **Recent Calls:** the last 5 calls in big rows: callsign, flag, first name, talkgroup and how long ago.
3. **Conditions** (only while [Band Conditions](#band-conditions) are switched on): Good, Fair or Poor for the HF bands, by day and by night, the solar flux (SFI), the A and K index and the sunspots, and the time of the data. In orange, "old", when it is more than 12 hours old.
4. **Today:** calls today, the time on air and the longest call, with your own radio below them. Then the calls per hour (this hour in orange) and the three busiest talkgroups. Resets at local midnight and after a reboot.
5. **Status:** the network of the active mode (connected or not, and the talkgroup or reflector you linked), the Wi-Fi network with its signal, the IP address for the web page, the services that are on (green = works, orange = no connection), your location and how long the hotspot has been on.

<table>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/page-listening.png" width="250" alt="Main: waiting for the first call"><br><sub>Main: waiting for the first call</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/page-call-zoom.png" width="250" alt="Main: a call from nearby, zoomed in"><br><sub>Main: a call from nearby, zoomed in</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/page-call-world.png" width="250" alt="Main: a call from far away"><br><sub>Main: a call from far away</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/page-call-own.png" width="250" alt="Main: your own radio (RX)"><br><sub>Main: your own radio (RX)</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/page-call-big.png" width="250" alt="Main with Call screen: big text"><br><sub>Main with Call screen: big text</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/page-last-heard.png" width="250" alt="Main: quiet, the last station heard"><br><sub>Main: quiet, the last station heard</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/page-recent.png" width="250" alt="Recent Calls"><br><sub>Recent Calls</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/page-conditions.png" width="250" alt="Conditions, when switched on"><br><sub>Conditions, when switched on</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/page-today.png" width="250" alt="Today"><br><sub>Today</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/page-status.png" width="250" alt="Status"><br><sub>Status</sub></td>
</tr>
</table>

After 15 seconds without input the screen goes back to the main page by itself. Incoming calls and pages, updates and other system messages always take over the screen.

<details>
<summary><b>Pictures: screens that come up by themselves</b></summary>

<table>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/notice-pocsag.png" width="250" alt="A POCSAG page is sent"><br><sub>A POCSAG page is sent</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/notice-linking.png" width="250" alt="A talkgroup is being linked"><br><sub>A talkgroup is being linked</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/notice-net.png" width="250" alt="Net reminder: a net starts soon"><br><sub>Net reminder: a net starts soon</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/notice-112.png" width="250" alt="UniversalMesh 112 message"><br><sub>UniversalMesh 112 message</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/notice-mesh-chat.png" width="250" alt="UniversalMesh Channel 1 message"><br><sub>UniversalMesh Channel 1 message</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/notice-update.png" width="250" alt="Firmware update"><br><sub>Firmware update</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/notice-firmware-ready.png" width="250" alt="Update downloaded"><br><sub>Update downloaded</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/notice-rebooting.png" width="250" alt="Restart"><br><sub>Restart</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/notice-battery-empty.png" width="250" alt="Battery empty"><br><sub>Battery empty</sub></td>
</tr>
</table>

</details>

Every screen has the same **top bar**: your callsign on the main page, a short page name elsewhere (for example **TG 204** = the linked talkgroup, **TGS** = talkgroups, **FAVS** = favourites, **REFS** = reflectors, **RF SETUP** = Radio setup, **FREQ** = Frequency, **COLOR** = Color code, **PHONE** = Set up with phone, **MESH** = UniversalMesh; a name that does not fit next to the badge gets narrower letters), the state badge, battery and status icons (Wi-Fi, network, modem). The badge shows **IDLE** (connected, nobody talking), **TX** / **RX** (a call from the network / from your radio), **OFFLINE** (not logged in to the network, or no reflector linked), **STARTING** (orange: the modem is still starting, normal for the first seconds after switching on) or **NO MODEM** (red: the modem did not answer at all, not even after the retries: not connected, or wrong pins in Modem Settings). With UniversalMesh on, an **envelope** next to the status icons shows unread mesh messages: orange, blue when an unread Home message is among them, red when an unread 112 is. The **dots** just above the bottom hint show which of the four pages you are on. Screens that need it show a hint at the bottom (e.g. "Push=link  Hold=back").

### Menu
Hold to open the menu. The first page has the groups; push one to open its own page. **Turn** chooses, **push** opens or does it, **hold** goes one page back (on the first page it closes the menu). The menu only offers what applies now: items for other modes are hidden. Many names show the current value (the linked reflector, the brightness, the battery charge).

| First page | What is in it |
|---|---|
| **Talkgroups** | In DMR: link the talkgroup you just heard, favourites and the list, static talkgroups, disconnect. In the other modes the reflector or talkgroup picker of that mode is here directly. |
| **Mode: …** | The active voice mode, and POCSAG on / off |
| **Radio** | Radio setup, Frequency, Color code (DMR), RF power, Calibrate (DMR), TX level, Send CW ID |
| **Network** | Wi-Fi networks, Set up with phone, Web page (QR code), Services |
| **Settings** | Brightness, Screen off, Screen timeout, Quiet hours, Call screen, Conditions, Menu style, Rotate 180, Boot logo, Time zone, Power, Battery, Battery saver |
| **System** | System info, Firmware update, Snapshots, Restart hotspot, Switch off (with a battery), About |
| **Alerts** | **Watch list**: the last callers, a push puts one on your [watch list](#watch-list-page) or takes it off, and the list itself. **Net reminder**: your [nets](#net-reminder-page), add and change them |
| **Pager** | Only while POCSAG is on: send a page, the pages received and sent |
| **UniversalMesh** | Only while UniversalMesh is on. With new messages it is the first item. |

<table>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/menu-talkgroups.png" width="250" alt="Talkgroups"><br><sub>Talkgroups</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/menu-mode.png" width="250" alt="Mode"><br><sub>Mode</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/menu-radio.png" width="250" alt="Radio"><br><sub>Radio</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/menu-network.png" width="250" alt="Network"><br><sub>Network</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/menu-settings.png" width="250" alt="Settings"><br><sub>Settings</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/menu-system.png" width="250" alt="System"><br><sub>System</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/menu-alerts.png" width="250" alt="Alerts"><br><sub>Alerts</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/menu-pager.png" width="250" alt="Pager"><br><sub>Pager</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/menu-universalmesh.png" width="250" alt="UniversalMesh"><br><sub>UniversalMesh</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/menu-new-messages.png" width="250" alt="UniversalMesh with 2 new messages"><br><sub>UniversalMesh with 2 new messages</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/menu-back.png" width="250" alt="Back"><br><sub>Back</sub></td>
</tr>
</table>

**Menu style** (in Settings) chooses how the menu looks. Both have the same groups:
- **Simple**: a list, 5 items at a time, with a scrollbar.
- **Wheel** (the default): large icons that turn with the knob. The one in the middle is selected; below it are its name, a line that says what it does, and a dot for each item. New UniversalMesh messages show as a red number on the icon. All short pages are wheels too: on the **Mode** page each mode has its name in the tile (green is the active one, blue the other modes, purple the cross modes), and the **UniversalMesh** page and the first page of the reflector and talkgroup pickers (Favourites, All, Unlink) work the same; a grey tile cannot be used now, the line below says why. Long lists (reflectors, talkgroups, Wi-Fi networks) stay lists.

<table>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/menu-simple.png" width="250" alt="Simple: the first page"><br><sub>Simple: the first page</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/menu-simple-settings.png" width="250" alt="Simple: the Settings page"><br><sub>Simple: the Settings page</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/mode-simple.png" width="250" alt="Simple: the Mode page"><br><sub>Simple: the Mode page</sub></td>
</tr>
</table>

The idea of a menu that only offers what applies comes from Fernando's (PU2TQF) Community Edition.

**Talkgroups and mode:**

| Item | Shown | What it does |
|---|---|---|
| **Link TG … (callsign)** | DMR | Links the talkgroup of the call on now, or of the last call heard, with one push (a short key-up, as with your radio). Not shown when that talkgroup is linked already. While a call is on: hold, push, push. |
| **DMR talkgroups** | DMR | Your favourites, or (on BrandMeister) the BrandMeister talkgroup list (below): pick one and link it; add or remove the linked one as a favourite. **Search** finds one by number or name. On other networks (TGIF, FreeDMR, ...) there are the favourites, and **Search** for typing a number: their talkgroup numbers differ. Not shown on the UniversalMesh relay or XLX. |
| **YSF reflectors** | YSF, DMR > YSF, NXDN > YSF, P25 > YSF | Pick a YSF reflector: **Favourites**, **By country**, **All (by name)**, **Search**, add / remove the linked one as a favourite, or **Unlink**. |
| **D-Star: …** | D-Star | **Favourites** (push links), **XLX / DCS**, **XRF**, **Search** (both lists), add / remove the linked one as a favourite, **Unlink**. |
| **M17: …** | M17 | **Reflector list**, **Search**, **Parrot test** (a few seconds to #PARROT, to hear the round trip), **Unlink**. |
| **P25 TG: …** / **NXDN TG: …** | P25, NXDN, C4FM > P25, C4FM > NXDN, DMR > NXDN | **Favourites**, **All talkgroups**, **Search**, add / remove the linked one as a favourite, **Unlink**. |
| **C4FM > DMR: TG …** / **NXDN > DMR: TG …** | those cross modes | The DMR talkgroup the cross mode calls, from the BrandMeister list (below). |
| **Static talkgroups** | DMR | On BrandMeister or TGIF, once the API key is saved on the DMR web page. The static talkgroups of your hotspot: add one from the talkgroup list or by its number, make the linked talkgroup static, or remove one (below). From Fernando's Community Edition. |
| **Disconnect TG …** | DMR | Sends the 4000 call (see "Talkgroups Card" in section 11). Shows the talkgroup it drops when known, and "sent (4000)" for a few seconds after a push. |
| **Watch list** | always | In **Alerts**. The last 10 callers from the network, newest first: a push puts one on your [watch list](#watch-list-page) (yellow star) or takes it off. When others are heard meanwhile, the callsign you chose stays chosen. **My list:** everything you watch, with how long ago it was heard; push one for **Screen**, **Telegram**, **Pager** and **DMR text** on / off, and **Remove**. **Type one:** a callsign, talkgroup or reflector. A new one gets Screen and Telegram. |
| **Net reminder** | always | In **Alerts**. Your [nets](#net-reminder-page), the one that starts first on top, with how long it takes until it starts; the bottom line has the day, time and talkgroup of the chosen one. Push one for **Change**, **Screen**, **Telegram**, **Pager** and **DMR text** on / off, and **Remove**. **Add a net** is under the list. Adding and changing work like setting an alarm: push a line, turn to change it, push again (hold = undo), and push **Save** at the end. A new net starts with today, the time now and the talkgroup or reflector you are linked to. **On:** push to choose a talkgroup from your favourites or the BrandMeister list, search for one, or type a reflector; the name of the talkgroup is filled in for you, unless you typed a name yourself. On networks without a list you type the number. |
| **Mode: …** | always | The active voice mode: **DMR**, **YSF**, **D-Star**, **P25**, **NXDN**, **M17**, a cross mode, or **Off**. Push one to switch at once, no reboot (the old mode leaves its network, the new one connects). **POCSAG: on / off** is the item before Off: paging runs next to the voice mode, a push switches it at once. |

<details>
<summary><b>Pictures: the Talkgroups page (DMR)</b></summary>

<table>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/tg-link-heard.png" width="250" alt="Link the talkgroup you just heard"><br><sub>Link the talkgroup you just heard</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/tg-dmr.png" width="250" alt="DMR talkgroups"><br><sub>DMR talkgroups</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/tg-static.png" width="250" alt="Static talkgroups"><br><sub>Static talkgroups</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/tg-disconnect.png" width="250" alt="Disconnect"><br><sub>Disconnect</sub></td>
</tr>
</table>

</details>

<details>
<summary><b>Pictures: the Alerts page</b></summary>

<table>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/alerts-watch.png" width="250" alt="Watch list"><br><sub>Watch list</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/alerts-nets.png" width="250" alt="Net reminder"><br><sub>Net reminder</sub></td>
</tr>
</table>

</details>

<details>
<summary><b>Pictures: the Watch list</b></summary>

<table>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/watch-callers.png" width="250" alt="The last callers: push to watch one"><br><sub>The last callers: push to watch one</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/watch-list.png" width="250" alt="My list"><br><sub>My list</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/watch-entry.png" width="250" alt="Where the message goes"><br><sub>Where the message goes</sub></td>
</tr>
</table>

</details>

<details>
<summary><b>Pictures: the Net reminder</b></summary>

<table>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/nets-list.png" width="250" alt="Your nets, the next one on top"><br><sub>Your nets, the next one on top</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/nets-net.png" width="250" alt="One net: where the reminder goes"><br><sub>One net: where the reminder goes</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/nets-form.png" width="250" alt="Add a net: today, now, your talkgroup"><br><sub>Add a net: today, now, your talkgroup</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/nets-form-time.png" width="250" alt="Push a row, turn to change it, push again"><br><sub>Push a row, turn to change it, push again</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/nets-form-save.png" width="250" alt="Save"><br><sub>Save</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/notice-net.png" width="250" alt="The reminder"><br><sub>The reminder</sub></td>
</tr>
</table>

</details>

<details>
<summary><b>Pictures: the Mode page</b></summary>

<table>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/mode-dmr.png" width="250" alt="DMR (green: active now)"><br><sub>DMR (green: active now)</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/mode-ysf.png" width="250" alt="YSF"><br><sub>YSF</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/mode-dstar.png" width="250" alt="D-Star"><br><sub>D-Star</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/mode-p25.png" width="250" alt="P25"><br><sub>P25</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/mode-nxdn.png" width="250" alt="NXDN"><br><sub>NXDN</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/mode-m17.png" width="250" alt="M17"><br><sub>M17</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/mode-ysf2dmr.png" width="250" alt="C4FM > DMR"><br><sub>C4FM > DMR</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/mode-dmr2ysf.png" width="250" alt="DMR > YSF"><br><sub>DMR > YSF</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/mode-nxdn2dmr.png" width="250" alt="NXDN > DMR"><br><sub>NXDN > DMR</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/mode-dmr2nxdn.png" width="250" alt="DMR > NXDN"><br><sub>DMR > NXDN</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/mode-ysf2nxdn.png" width="250" alt="C4FM > NXDN"><br><sub>C4FM > NXDN</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/mode-nxdn2ysf.png" width="250" alt="NXDN > YSF"><br><sub>NXDN > YSF</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/mode-ysf2p25.png" width="250" alt="C4FM > P25"><br><sub>C4FM > P25</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/mode-p252ysf.png" width="250" alt="P25 > YSF"><br><sub>P25 > YSF</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/mode-pocsag.png" width="250" alt="POCSAG: on, next to the voice mode"><br><sub>POCSAG: on, next to the voice mode</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/mode-off.png" width="250" alt="Off"><br><sub>Off</sub></td>
</tr>
</table>

</details>

**Radio:**

| Item | What it does |
|---|---|
| **Radio setup** | What to program in your radio: frequency (or RX/TX for duplex), colour code, time slot, your ID and callsign. |
| **Frequency: …** | Move the hotspot to another frequency, without a reboot (below). |
| **Color code: …** | Only when the radio side is DMR. 1 to 15, must be the same in your radio (below). |
| **RF power: …** | How strong the hotspot transmits (below). |
| **Calibrate** | Only in DMR. Finds the modem's frequency offset by the bit error rate of your own transmissions (below). From Fernando's Community Edition. |
| **TX level: …** | How strongly the modem modulates. Change it with the knob, without a reboot (below). |
| **Send CW ID** | Transmits your callsign in Morse now. |

<details>
<summary><b>Pictures: the Radio page</b></summary>

<table>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/radio-setup.png" width="250" alt="Radio setup"><br><sub>Radio setup</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/radio-frequency.png" width="250" alt="Frequency"><br><sub>Frequency</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/radio-color-code.png" width="250" alt="Color code"><br><sub>Color code</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/radio-rf-power.png" width="250" alt="RF power"><br><sub>RF power</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/radio-calibrate.png" width="250" alt="Calibrate"><br><sub>Calibrate</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/radio-txlevel.png" width="250" alt="TX level"><br><sub>TX level</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/radio-cwid.png" width="250" alt="Send CW ID"><br><sub>Send CW ID</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/radio-setup-simplex.png" width="250" alt="Radio setup opened, simplex hotspot"><br><sub>Radio setup opened, simplex hotspot</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/radio-setup-duplex.png" width="250" alt="Radio setup opened, duplex hotspot"><br><sub>Radio setup opened, duplex hotspot</sub></td>
</tr>
</table>

</details>

**Network:**

| Item | What it does |
|---|---|
| **Wi-Fi networks** | Switch between saved networks, or search for a new one and join it (below). |
| **Set up with phone** | Starts the setup Wi-Fi (MMDVM-Setup) right away, also while the hotspot is connected, and shows a QR code: the phone camera joins it, then the web page opens by itself: the setup wizard on a new hotspot, otherwise the Wi-Fi page after the login (to add your phone's hotspot on the road). Turn for the next code (open the page) and for "stop now". It runs 10 minutes, longer while a phone is still on it; then the hotspot goes back to its saved networks. Without it, the setup Wi-Fi only starts after every saved network has failed a few times. |
| **Web page (QR code)** | A QR code with the address of the web page: point your phone camera at the screen. |
| **Services** | DAPNET, Telegram, MQTT, WireGuard and UniversalMesh: on / off, and do they work? (below) |

<details>
<summary><b>Pictures: the Network page</b></summary>

<table>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/net-wifi.png" width="250" alt="Wi-Fi networks"><br><sub>Wi-Fi networks</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/net-phone.png" width="250" alt="Set up with phone"><br><sub>Set up with phone</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/net-qr.png" width="250" alt="Web page (QR code)"><br><sub>Web page (QR code)</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/net-services.png" width="250" alt="Services"><br><sub>Services</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/phone-join.png" width="250" alt="Set up with phone: join its Wi-Fi"><br><sub>Set up with phone: join its Wi-Fi</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/phone-page.png" width="250" alt="Turn: open the page"><br><sub>Turn: open the page</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/phone-stop.png" width="250" alt="Turn again: stop"><br><sub>Turn again: stop</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/web-qr.png" width="250" alt="Web page (QR code) opened"><br><sub>Web page (QR code) opened</sub></td>
</tr>
</table>

</details>

**Settings:**

| Item | What it does |
|---|---|
| **Brightness: …** | Push to cycle Full / Mid / Dim. Remembered after a reboot (also when you change it with the button or on the web page; "off" is never remembered). |
| **Screen off** | Switches the screen off now. It stays off, also during calls, until you turn or push the knob (that first input only switches it on). |
| **Screen timeout: …** | Push to change: never, 1, 5, 10 or 30 minutes. The screen goes dark after that time without a call or input. Same setting as on the web page. |
| **Quiet hours: …** | The [quiet hours](#quiet-hours): **on / off**, **From** and **To**. Push a time, turn to change it (5 minutes a click, spin fast for 30), push to save; hold = leave it as it was. It applies at once. |
| **Conditions: …** | Push to switch the screen with the [band conditions](#band-conditions) on or off. Same setting as on the web page. |
| **Call screen: …** | Push to switch the main page between the **map** (the default) and **big text**: the caller in large type without the map (see Pages, above). Saved. |
| **Menu style: …** | Push to switch between **simple** (list) and **wheel** (icons). Saved. |
| **Rotate 180: …** | Push to turn the picture upside down (for a board mounted the other way). Saved, same setting as on the web page. |
| **Boot logo** | Choose the colour logo shown at start-up, with a full-screen preview; downloads the logo pack first when there is none on the hotspot (below). |
| **Time zone** | The right clock in another country (below). |
| **Power: …** | Push to cycle the power profile: performance / balanced / saver (CPU speed and Wi-Fi power save when idle). Saved. |
| **Battery: …** | Only on boards with a battery. Charge, voltage and battery calibration; **Battery is full** / **Reset to default** (below). The label shows the charge, or "USB". |
| **Battery saver: …** | Only on boards with a battery. **On** (the default): on battery (USB unplugged) the **Full** brightness shows as **Mid**, to make the battery last longer; Mid and Dim stay as they are, on USB nothing changes. Push to switch it on / off. Saved. From Fernando's Community Edition. |

<details>
<summary><b>Pictures: the Settings page</b></summary>

<table>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/set-brightness.png" width="250" alt="Brightness"><br><sub>Brightness</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/set-screen-off.png" width="250" alt="Screen off"><br><sub>Screen off</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/set-timeout.png" width="250" alt="Screen timeout"><br><sub>Screen timeout</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/set-quiet-hours.png" width="250" alt="Quiet hours"><br><sub>Quiet hours</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/set-call-screen.png" width="250" alt="Call screen"><br><sub>Call screen</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/set-conditions.png" width="250" alt="Conditions"><br><sub>Conditions</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/set-menu-style.png" width="250" alt="Menu style"><br><sub>Menu style</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/set-rotate.png" width="250" alt="Rotate 180"><br><sub>Rotate 180</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/set-boot-logo.png" width="250" alt="Boot logo"><br><sub>Boot logo</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/set-timezone.png" width="250" alt="Time zone"><br><sub>Time zone</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/set-power.png" width="250" alt="Power"><br><sub>Power</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/set-battery.png" width="250" alt="Battery"><br><sub>Battery</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/set-battery-saver.png" width="250" alt="Battery saver"><br><sub>Battery saver</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/quiet-hours.png" width="250" alt="Quiet hours opened"><br><sub>Quiet hours opened</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/quiet-hours-time.png" width="250" alt="Quiet hours: turn to change the time"><br><sub>Quiet hours: turn to change the time</sub></td>
</tr>
</table>

</details>

**System:**

| Item | What it does |
|---|---|
| **System info** | Board, uptime, free memory (heap and PSRAM), CPU temperature, MAC address, battery. |
| **Firmware update** | Online update without a computer (below). |
| **Snapshots** | Save this setup under a name, or load or delete one you saved before, for example a different network or frequency for another place (below). |
| **Restart hotspot** | Push once: the label says "Push again to restart"; push again within 5 seconds to restart. Turning away or waiting cancels it. |
| **Switch off** | Only on boards with a battery. Push twice, like Restart. The modem and the screen go off and the hotspot sleeps; a push on the knob (or a button) starts it again. It still uses a very little power, so unplug the battery when you store it for a long time. |
| **About** | Version, board, authors and license. |

<details>
<summary><b>Pictures: the System page</b></summary>

<table>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/sys-info.png" width="250" alt="System info"><br><sub>System info</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/sys-firmware.png" width="250" alt="Firmware update"><br><sub>Firmware update</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/sys-snapshots.png" width="250" alt="Snapshots"><br><sub>Snapshots</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/sys-restart.png" width="250" alt="Restart hotspot"><br><sub>Restart hotspot</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/sys-restart-confirm.png" width="250" alt="Restart: the second push"><br><sub>Restart: the second push</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/sys-off.png" width="250" alt="Switch off"><br><sub>Switch off</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/sys-about.png" width="250" alt="About"><br><sub>About</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/system-info.png" width="250" alt="System info opened"><br><sub>System info opened</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/about.png" width="250" alt="About opened"><br><sub>About opened</sub></td>
</tr>
</table>

</details>

**On the first page:**

| Item | What it does |
|---|---|
| **Pager** | Only while POCSAG is on. Send a page, and read the pages received and sent (below). |
| **UniversalMesh** | Only while UniversalMesh is on. The chat / 112 inbox, send a Ch 1 or 112 message, mesh info, choose the coordinator (below). With unread messages it says **UniversalMesh (N new)** and is the **first item of the menu**. |
| **Back** | One page back; on the first page it closes the menu (the same as holding). It is the last choice of every menu page. The long lists (talkgroups, reflectors, countries) and the keyboard have no Back: hold to go back there. |

### Picking a reflector or talkgroup
All pickers work the same way: **turn** to move, **push** to choose, **hold** to go back one step. The linked reflector or talkgroup is shown in green.

- **Lists:** the reflector and talkgroup lists are the same ones the web pages use. They are downloaded once and kept on the hotspot (refreshed after a week); the first time a list opens it can say "Loading the list..." for a few seconds. "List download failed, push to retry" means there was no internet: push to try again. Turn slowly to go one row at a time; in a long list (more than 200) spin the knob fast to go ten rows at a time.
- **Search:** on the first page of every picker. It opens a keyboard: type a part of the name, the number or (D-Star, M17, P25, NXDN) the server; in YSF also the place. For example `nl` or `7700`; capitals do not matter, and with more words (`nl utrecht`) all of them must match. The line above the keys counts what is found. **OK** shows the list: push on one to link it (D-Star and M17: then the module), hold to change the text. The hotspot remembers the last text until it restarts.
- **Search in DMR** (and C4FM / NXDN > DMR): looks in the talkgroups of all countries at once. With a number, that talkgroup comes first, then the ones that begin with it. A number that is not in the list can be linked too: the first row then says "Link TG 12345". So it also works on networks without a list on the hotspot (TGIF, FreeDMR, ...): type the number there.
- **D-Star and M17:** after choosing a reflector you pick the **module**: turn for A to Z, push to link. A D-Star favourite already has its module and links at once.
- **DMR talkgroups** (and C4FM / NXDN > DMR): **Favourites** (of the current network), **All talkgroups**, **Search** or **Add / Remove fav TG …** (the linked talkgroup). All talkgroups: first the region (**Worldwide**, the countries, **Other**), then the talkgroup. In DMR a push links it with a short key-up: a dynamic link that drops after the usual time without traffic, not a static talkgroup.
- After a link the screen says "linking..." for a moment and goes back to the main screen; the menu label then shows the new reflector or talkgroup.

<table>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/dmrtg-favourites.png" width="250" alt="DMR talkgroups"><br><sub>DMR talkgroups</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/dmrtg-regions.png" width="250" alt="All talkgroups: first the region"><br><sub>All talkgroups: first the region</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/dmrtg-list.png" width="250" alt="then the talkgroup"><br><sub>then the talkgroup</sub></td>
</tr>
</table>

<details>
<summary><b>More pictures: DMR talkgroups</b></summary>

<table>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/dmrtg-search.png" width="250" alt="Search"><br><sub>Search</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/dmrtg-search-keys.png" width="250" alt="Type a part of the name, or the number"><br><sub>Type a part of the name, or the number</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/dmrtg-search-found.png" width="250" alt="What was found"><br><sub>What was found</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/dmrtg-number-found.png" width="250" alt="A number that is not in the list"><br><sub>A number that is not in the list</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/dmrtg-all.png" width="250" alt="All talkgroups"><br><sub>All talkgroups</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/dmrtg-fav-change.png" width="250" alt="Add or remove a favourite"><br><sub>Add or remove a favourite</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/dmrtg-favourites-list.png" width="250" alt="Favourites opened"><br><sub>Favourites opened</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/c4fmdmr-favourites.png" width="250" alt="The same page in C4FM > DMR"><br><sub>The same page in C4FM > DMR</sub></td>
</tr>
</table>

</details>

<details>
<summary><b>Pictures: YSF reflectors</b></summary>

<table>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/menu-ysf.png" width="250" alt="In the menu, in YSF mode"><br><sub>In the menu, in YSF mode</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/ysf-favourites.png" width="250" alt="Favourites"><br><sub>Favourites</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/ysf-country.png" width="250" alt="By country"><br><sub>By country</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/ysf-all.png" width="250" alt="All (by name)"><br><sub>All (by name)</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/ysf-search.png" width="250" alt="Search"><br><sub>Search</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/ysf-fav-change.png" width="250" alt="Add or remove a favourite"><br><sub>Add or remove a favourite</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/ysf-unlink.png" width="250" alt="Unlink"><br><sub>Unlink</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/ysf-countries.png" width="250" alt="By country opened"><br><sub>By country opened</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/ysf-list.png" width="250" alt="All (by name) opened"><br><sub>All (by name) opened</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/ysf-search-keys.png" width="250" alt="Search: type a part of the name"><br><sub>Search: type a part of the name</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/ysf-search-found.png" width="250" alt="What was found"><br><sub>What was found</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/page-status-ysf.png" width="250" alt="The Status page in YSF mode"><br><sub>The Status page in YSF mode</sub></td>
</tr>
</table>

</details>

<details>
<summary><b>Pictures: D-Star reflectors</b></summary>

<table>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/dstar-favourites.png" width="250" alt="Favourites"><br><sub>Favourites</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/dstar-xlx.png" width="250" alt="XLX / DCS"><br><sub>XLX / DCS</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/dstar-xrf.png" width="250" alt="XRF"><br><sub>XRF</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/dstar-fav-change.png" width="250" alt="Add or remove a favourite"><br><sub>Add or remove a favourite</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/dstar-unlink.png" width="250" alt="Unlink"><br><sub>Unlink</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/dstar-favourites-list.png" width="250" alt="Favourites opened"><br><sub>Favourites opened</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/dstar-search.png" width="250" alt="Search"><br><sub>Search</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/dstar-list.png" width="250" alt="XLX / DCS opened"><br><sub>XLX / DCS opened</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/dstar-module.png" width="250" alt="Choose the module"><br><sub>Choose the module</sub></td>
</tr>
</table>

</details>

<details>
<summary><b>Pictures: M17 reflectors</b></summary>

<table>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/m17-list-choice.png" width="250" alt="Reflector list"><br><sub>Reflector list</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/m17-parrot.png" width="250" alt="Parrot test"><br><sub>Parrot test</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/m17-unlink.png" width="250" alt="Unlink"><br><sub>Unlink</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/m17-search.png" width="250" alt="Search"><br><sub>Search</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/m17-list.png" width="250" alt="Reflector list opened"><br><sub>Reflector list opened</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/m17-module.png" width="250" alt="Choose the module"><br><sub>Choose the module</sub></td>
</tr>
</table>

</details>

<details>
<summary><b>Pictures: P25 and NXDN talkgroups</b></summary>

<table>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/p25-favourites.png" width="250" alt="P25: Favourites"><br><sub>P25: Favourites</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/p25-all.png" width="250" alt="P25: All talkgroups"><br><sub>P25: All talkgroups</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/p25-fav-change.png" width="250" alt="P25: Add or remove a favourite"><br><sub>P25: Add or remove a favourite</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/p25-unlink.png" width="250" alt="P25: Unlink"><br><sub>P25: Unlink</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/p25-list.png" width="250" alt="P25: All talkgroups opened"><br><sub>P25: All talkgroups opened</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/nxdn-favourites.png" width="250" alt="NXDN: Favourites"><br><sub>NXDN: Favourites</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/nxdn-list.png" width="250" alt="NXDN: All talkgroups opened"><br><sub>NXDN: All talkgroups opened</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/p25-search.png" width="250" alt="P25: Search"><br><sub>P25: Search</sub></td>
</tr>
</table>

</details>

The pickers for D-Star, M17, P25 / NXDN and the DMR talkgroups follow the pages of Fernando's Community Edition, all credit to him.

### Static talkgroups (BrandMeister / TGIF)
Needs the API key saved on the DMR web page (**BrandMeister Manager** card); then the menu shows **Static talkgroups** in DMR mode.

1. Menu > **Talkgroups** > **Static talkgroups**. The hotspot asks the network for its list ("Asking the network...").
2. **+ Add from list** (BrandMeister): choose the region, then the talkgroup, or **Search** (the first row) to find it by number or name. **+ Add by number** (TGIF): type the talkgroup, then OK. A push adds it as a **static** talkgroup and you are back at the list ("Done" after a moment). (The DMR talkgroup picker itself links talkgroups **dynamically**, with a short key-up.)
3. **+ Make TG … static** (shown while a talkgroup is linked that is not static yet): push makes it static.
4. Push on a static talkgroup: "Remove from static?", push again removes it, hold cancels.
5. Hold goes back to the menu.

<table>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/static-list.png" width="250" alt="The static talkgroups"><br><sub>The static talkgroups</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/static-remove.png" width="250" alt="Push on one: remove it?"><br><sub>Push on one: remove it?</sub></td>
</tr>
</table>

- The linked talkgroup is shown in green.
- On a **simplex** hotspot the talkgroup is added on **TS0**, the slot BrandMeister uses for simplex hotspots; a static on TS1 / TS2 says "(not used)". Duplex hotspots and TGIF use TS2.
- Typing a talkgroup number, and dropping the dynamic ones, is on the web page.

The static talkgroups screen comes from Fernando's (PU2TQF) Community Edition, all credit to him.

### Calibrate (DMR)
A modem that is slightly off frequency gives bit errors on your own calls (a high BER in the call history) or does not hear your radio at all. **Calibrate** finds the RX offset with your radio, like Pi-Star's MMDVMCal:

1. Menu > **Radio** > **Calibrate** (only shown in DMR mode).
2. Key up your radio for a few seconds and let go. The screen shows the **BER** live while you transmit, and after the call it is added to the list below (the offset it was measured with, and its BER).
3. Turn the knob to change the **RX offset**: 25 Hz per click, a quick spin moves 100 Hz. The new offset goes to the modem when the knob rests and no call is on (orange: "applying after this call...").
4. Key up again, and repeat until the BER is lowest. Green is good (below 1 %), orange is fair (below 3 %), red is bad.
5. **Push** to save the offset, or **hold** to cancel: the old offsets come back.

<table>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/calibrate.png" width="250" alt="Calibrate, after four transmissions"><br><sub>Calibrate, after four transmissions</sub></td>
</tr>
</table>

- The **TX offset** moves by the same amount (RX and TX use the same crystal on MMDVM_HS boards); a difference between them that you set on purpose stays.
- While the screen is open, your calls are measured but **not sent to the network**.
- Walking away (3 minutes without input) cancels, nothing changes.
- The offsets are the same ones as **RX/TX correction** on the web Modem page.

The Calibrate screen comes from Fernando's (PU2TQF) Community Edition, all credit to him.

### Frequency, colour code and RF power
For another place: move the hotspot to a free frequency, without the web page and without a reboot.

1. Menu > **Radio** > **Frequency**. You see the frequency in use.
2. **Turn** to the digit you want to change and **push**: it turns orange. **Turn** changes it, **push** again when it is right.
3. Turn to **Apply** and **push twice**. Nothing changes before that; **hold** goes back and drops it.
4. The hotspot sends it to the modem, during a call after the end of the call. **Applied** means the modem has accepted it, and it is saved.
5. Set your radio to the same frequency.

<table>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/freq.png" width="250" alt="The frequency in use"><br><sub>The frequency in use</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/freq-digit.png" width="250" alt="Push a digit, turn it"><br><sub>Push a digit, turn it</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/freq-confirm.png" width="250" alt="Push Apply twice"><br><sub>Push Apply twice</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/freq-applied.png" width="250" alt="In use, set your radio too"><br><sub>In use, set your radio too</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/freq-satellite.png" width="250" alt="A satellite frequency is refused"><br><sub>A satellite frequency is refused</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/freq-duplex.png" width="250" alt="Duplex: both frequencies"><br><sub>Duplex: both frequencies</sub></td>
</tr>
</table>

**Good to know:**
- **You are responsible for the frequency.** The hotspot does not know which country you are in. Use the part of the band that is meant for hotspots there.
- The knob only takes the amateur band the hotspot is on now: 144-148, 220-225, 420-450 or 902-928 MHz. Another band needs other hardware; that is only on the web page.
- **435-438 MHz and 145.8-146 MHz are for amateur satellites.** The knob refuses them, and so does the MMDVM_HS firmware in most hotspot modems.
- When the modem refuses a frequency, the screen says so and the old one stays.
- On a duplex hotspot there are two lines, as in Radio setup: **Radio RX** is what your radio receives, **Radio TX** what it sends on.
- After a new frequency or colour code the hotspot logs in to the DMR network again, so the network has the right values. That takes a few seconds.

**Color code** (DMR) and **RF power** work like TX level: **turn**, then **push** to use it. The colour code is 1 to 15 and must be the same in your radio. RF power is 5 to 255 in steps of 5, 100 is the default; lower means less range and less power use.

<table>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/color-code-change.png" width="250" alt="Colour code: turned, push to use it"><br><sub>Colour code: turned, push to use it</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/rf-power.png" width="250" alt="RF power"><br><sub>RF power</sub></td>
</tr>
</table>

### TX level
How strongly the modem modulates (the deviation, not the power). **128 is normal.** Change it when your radio decodes the hotspot badly.

1. Menu > **Radio** > **TX level**. The large number is the level in use; the line on the bar marks 128.
2. **Turn** changes it in steps of 5. It turns orange: not in use yet.
3. **Push** saves it and sends it to the modem, without a reboot. During a call it waits for the end of the call. The screen says **Applied** when the modem has confirmed it.
4. Listen on your radio, and try the next step if needed. **Hold** goes back; a level you did not push is dropped, also when you walk away (3 minutes).

<table>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/tx-level.png" width="250" alt="The level in use"><br><sub>The level in use</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/tx-level-change.png" width="250" alt="Turned, not in use yet"><br><sub>Turned, not in use yet</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/tx-level-applied.png" width="250" alt="Pushed: in use"><br><sub>Pushed: in use</sub></td>
</tr>
</table>

It is the same setting as **TX level** on the web page (Modem Settings). A mode with its own TX level uses that one; the screen says so.

### Time zone
For the right clock in another country, also without the web page.

1. Menu > **Settings** > **Time zone**. The list opens on the time zone in use (green).
2. **Turn** to the place with the right time, **push** to use it. The clock changes at once, without a restart, and **Time here** shows the new time.
3. **Hold**, or **Back** at the end of the list, goes back.

Summer time goes by itself. It is the same list as on the web page (Network page).

<table>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/timezone.png" width="250" alt="The time zone in use"><br><sub>The time zone in use</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/timezone-uk.png" width="250" alt="Pushed: another one"><br><sub>Pushed: another one</sub></td>
</tr>
</table>

### Boot logo
1. Menu > **Settings** > **Boot logo**. The first row is **Default logo** (no colour logo at start-up).
2. No logos on the hotspot yet: turn to **Download the logo pack** and push. The hotspot downloads the pack from GitHub (about 1.6 MB on flash, needs Wi-Fi) and shows the progress. When the flash does not have enough room, it says so and writes nothing.
3. Turn: each logo is shown full screen, with its name at the bottom; the one in use says "(in use)".
4. **Push**, then **push again** within 5 seconds: that logo (or Default) is set. You see it at the next start.
5. **Hold** goes back.

<table>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/logo-default.png" width="250" alt="The first row: Default logo"><br><sub>The first row: Default logo</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/logo-preview.png" width="250" alt="Turn: a logo full screen"><br><sub>Turn: a logo full screen</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/logo-download.png" width="250" alt="No logos yet: download the pack"><br><sub>No logos yet: download the pack</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/logo-downloading.png" width="250" alt="The download"><br><sub>The download</sub></td>
</tr>
</table>

The logo pack is the same one as on the web page (**System Extras > Bootlogos**); it is kept in `/bootlogos_tft` on flash. Logos you made with the **Boot Screen Maker** (section 9) are in the same list, under the name you gave them. A logo set from the file browser that is not in the pack shows no "(in use)".

### Services
Switch the services of the hotspot on or off with the knob, see if they work, and set the things that need no typing. Menu > **Network** > **Services**. The colour of the tile: **green** = on and it works, **orange** = on, but no connection (yet), **grey** = off. The UniversalMesh tile keeps its own colours.

Push on a service to open its page:

| Service | On / off | More on its page |
|---|---|---|
| **DAPNET** | at once | Details: server, login, the last page. It needs POCSAG; while POCSAG is off the hotspot is logged out, and it logs in again by itself when POCSAG goes on. |
| **Telegram** | at once | **Send a test message** (shows if it arrived, or why not), **Forward pages** (POCSAG pages to the numbers from the web page), **Forward 112**, Details |
| **MQTT** | at once | **Publish 112**, Details: broker, status topic |
| **WireGuard** | at once, or after the call (at most a minute). DMR, DAPNET and MQTT log in again. | Details: state, own address, server |
| **UniversalMesh** | push twice, the hotspot restarts | **Share DMR** and **Share pages** with hotspots nearby (at once) |

- Servers, passwords, keys and tokens are typed on the web page. A service that is not set up yet says so and cannot be switched on here.
- UniversalMesh cannot be switched off while DMR or DAPNET takes its traffic from it.

<details>
<summary><b>Pictures: Services</b></summary>

<table>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/net-services.png" width="250" alt="Services, on the Network page"><br><sub>Services, on the Network page</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/services-dapnet.png" width="250" alt="DAPNET: on and logged in"><br><sub>DAPNET: on and logged in</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/services-telegram.png" width="250" alt="Telegram"><br><sub>Telegram</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/services-mqtt.png" width="250" alt="MQTT: connected"><br><sub>MQTT: connected</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/services-wireguard.png" width="250" alt="WireGuard: off"><br><sub>WireGuard: off</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/services-mesh.png" width="250" alt="UniversalMesh"><br><sub>UniversalMesh</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/services-dapnet-switch.png" width="250" alt="The page of DAPNET: push = off"><br><sub>The page of DAPNET: push = off</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/services-dapnet-details.png" width="250" alt="DAPNET: Details"><br><sub>DAPNET: Details</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/services-telegram-test.png" width="250" alt="Telegram: test message"><br><sub>Telegram: test message</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/services-telegram-pages.png" width="250" alt="Telegram: forward pages"><br><sub>Telegram: forward pages</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/services-mqtt-112.png" width="250" alt="MQTT: publish 112"><br><sub>MQTT: publish 112</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/services-mesh-dmr.png" width="250" alt="UniversalMesh: share DMR"><br><sub>UniversalMesh: share DMR</sub></td>
</tr>
</table>

</details>

### Pager (POCSAG)
Send a page with the knob, and read what came in and what went out. Menu > **Pager**; it is in the menu while POCSAG is on (Menu > **Mode** > **POCSAG: on / off**, or the POCSAG web page). POCSAG runs next to the voice mode, so DMR or another mode stays on.

- **Send page:** first the number: your own (the DAPNET RIC, or else your DMR ID when a pager can have that number), the last 5 you used, or **Type a number...** (1 to 2097151). Then a ready-made text with your callsign (Test, QRV, Call me, 73) or **Type a message...** with the on-screen keyboard, up to 80 characters. A screen shows the page: push sends it.
- **After the push** the screen says what happens: **Queued: call on the air**, **Queued: your radio**, **Queued: other pages first**, **Sending...** and **Sent**. It goes out after 3 seconds of silence on the network, or 10 seconds after your own radio; on a busy talkgroup that can take a while. A page never goes out in the middle of a call. You can leave the screen, it goes out by itself. Your own pages go before the ones from DAPNET, also when the queue is full.
- **Not sent:** the line below says why, for example the black or white list on the POCSAG web page.
- **Received:** the last 15 pages from DAPNET (or from UniversalMesh, when that is the source), newest first. Pages to your own number are green. The hotspot can only send POCSAG over the air, it does not hear other transmitters.
- **Sent:** the last 15 pages that went out, with the ones that still wait on top (orange), the next one first.
- In both lists: push to read a page, turn to go to an older or newer one.

Switching POCSAG off also drops the pages that still wait. Both lists are empty after a restart.

<details>
<summary><b>Pictures: Pager</b></summary>

<table>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/menu-pager.png" width="250" alt="Pager in the menu"><br><sub>Pager in the menu</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/pager-send.png" width="250" alt="Send page"><br><sub>Send page</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/pager-number.png" width="250" alt="Choose the number"><br><sub>Choose the number</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/pager-text.png" width="250" alt="Choose a text"><br><sub>Choose a text</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/pager-type.png" width="250" alt="or type one"><br><sub>or type one</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/pager-confirm.png" width="250" alt="Check and push"><br><sub>Check and push</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/pager-waiting.png" width="250" alt="It waits for the call to end"><br><sub>It waits for the call to end</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/pager-done.png" width="250" alt="Sent"><br><sub>Sent</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/pager-received-choice.png" width="250" alt="Received"><br><sub>Received</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/pager-received.png" width="250" alt="Received opened (green: to your number)"><br><sub>Received opened (green: to your number)</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/pager-message.png" width="250" alt="A page"><br><sub>A page</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/pager-sent-choice.png" width="250" alt="Sent"><br><sub>Sent</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/pager-sent.png" width="250" alt="Sent opened, one still waits"><br><sub>Sent opened, one still waits</sub></td>
</tr>
</table>

</details>

### UniversalMesh messages
Shown while UniversalMesh is on (UniversalMesh page). Menu > **UniversalMesh**:

- **Inbox:** the last 20 Channel 1, Home and 112 messages, newest first (112 red, Ch 1 and Home green, sent ones blue; an orange dot for the ones that were new). Opening it marks them as read. Push to read a message; turn to go to an older or newer one.
- **Push on an open message:** a small menu with **Back** (the cursor starts here), **Delete** (removes this message) and **Delete all** (the row turns red: push again within 5 seconds to delete them all; turning cancels). Hold goes straight back to the inbox.
- **Send Ch 1:** **To:** own Wijk or all Wijks, then a ready-made text with your callsign (CQ, QRV, Test, 73) or **Type a message...** with the on-screen keyboard. A confirm screen shows the text: push sends it and shows the result.
- **Send Home** (only with a Home channel, see the UniversalMesh page): the same, with the texts OK, On my way, Call me and Test. It is encrypted and always goes to your own Wijk.
- **Send 112:** the same, with emergency texts. It always goes to every Wijk. The confirm screen is red: push twice within 5 seconds to send.
- **Mesh info:** the coordinator, your Wijk and the name you are registered under, packet counters, and the Wijks heard, with route, signal, distance, clients and age. Turn to scroll.
- **Coordinator:** which coordinator the hotspot uses, the same choice as on the web page (UniversalMesh page, *Use coordinator*). **Automatic** or one from the list; push applies it at once. The dot marks your choice: green = it works, orange = no answer. The name in green is the one in use now.
- **Ch 1 on screen: on / off:** show Channel 1 messages on the screen or not (also on the web page). A 112 always shows.
- **Home on screen: on / off** (only with a Home channel): the same for Home messages.

<details>
<summary><b>Pictures: UniversalMesh</b></summary>

<table>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/mesh-inbox-choice.png" width="250" alt="Inbox"><br><sub>Inbox</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/mesh-send.png" width="250" alt="Send Ch 1"><br><sub>Send Ch 1</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/mesh-send112.png" width="250" alt="Send 112"><br><sub>Send 112</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/mesh-info-choice.png" width="250" alt="Mesh info"><br><sub>Mesh info</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/mesh-ch1.png" width="250" alt="Ch 1 on screen"><br><sub>Ch 1 on screen</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/mesh-inbox.png" width="250" alt="Inbox opened"><br><sub>Inbox opened</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/mesh-message.png" width="250" alt="A message"><br><sub>A message</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/mesh-msg-delete.png" width="250" alt="Push on a message: delete it"><br><sub>Push on a message: delete it</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/mesh-msg-deleteall.png" width="250" alt="or delete all"><br><sub>or delete all</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/mesh-send-text.png" width="250" alt="Send Ch 1: choose a text"><br><sub>Send Ch 1: choose a text</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/mesh-type.png" width="250" alt="or type one"><br><sub>or type one</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/mesh-confirm.png" width="250" alt="Check and push"><br><sub>Check and push</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/mesh-sent.png" width="250" alt="Sent"><br><sub>Sent</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/mesh-send112-text.png" width="250" alt="Send 112: choose a text"><br><sub>Send 112: choose a text</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/mesh-confirm112.png" width="250" alt="112: push twice"><br><sub>112: push twice</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/mesh-info.png" width="250" alt="Mesh info opened"><br><sub>Mesh info opened</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/mesh-send-home.png" width="250" alt="Send Home"><br><sub>Send Home</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/mesh-send-home-text.png" width="250" alt="Send Home: choose a text"><br><sub>Send Home: choose a text</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/mesh-home.png" width="250" alt="Home on screen"><br><sub>Home on screen</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/mesh-coordinator.png" width="250" alt="Coordinator: push to use another one"><br><sub>Coordinator: push to use another one</sub></td>
</tr>
</table>

</details>

When a message comes in:
- **112:** a red full screen with a blinking border, the message, the sender, its Wijk and the time. It stays over everything (except updates and a reboot) until you push, for 2 minutes at most. The screen wakes at full brightness and goes back to its own brightness afterwards.
- **Ch 1 and Home:** a short notice (8 seconds) once no call is on, unless you switched it off.

The inbox is kept across a reboot. On OLED boards a 112 shows inverted until the button is pressed, and a Ch 1 or Home message after the call.

### Snapshots: another setup from the knob
For a hotspot that moves between places (home, car, holiday address), save a snapshot of each setup and switch between them with the knob:

1. Set the hotspot up for that place (network, talkgroups, frequency, mode...).
2. Save it with the knob: Menu > **System** > **Snapshots** > **Save this setup**. A name is filled in (Setup 1); push **OK** to use it, or change it with the keys: turn to a key, push types it, **del** takes the last one away. Use letters, digits, space, - and _. A name that exists is replaced after a second **OK**; **hold** goes back without saving. On the web page: **Menu > System Backup**, type a name under **Flash Configurations** (for example `home` or `car-tgif`) and push **Save to Flash**.
3. On the hotspot: Menu > **System** > **Snapshots**, turn to the one you want and **push**. A small page opens with **Load**, **Delete** and **Back**; Load is selected, so **push again** to load it. The hotspot applies it and restarts.
4. To remove one: push on it, turn to **Delete**, push, and **push again** within 5 seconds ("Push again to delete"). Turning cancels it. It is gone from the web page too; the settings in use do not change.

- From the knob, only the radio, network and mode settings of the snapshot are loaded: callsign and IDs, DMR network, servers and password, talkgroups, frequencies, colour code, power, offsets, POCSAG, CW ID, the active mode and the settings of the YSF, D-Star, M17, P25, NXDN and cross modes (such as the reflector).
- Your **favourites** (talkgroups and reflectors) also stay as they are.
- A snapshot from before the release with the mode settings in it leaves the modes as they are. Save it again to add them.
- These stay as they are: **Wi-Fi networks**, Ethernet, WireGuard, web login, OTA, MQTT, mDNS, DNS, time (NTP), the board's pins, the screen and the power profile. So a Wi-Fi network you added after saving the snapshot is kept.
- Loading a snapshot on the web page (**Load**) still applies everything in it.
- Only snapshots on flash are listed, not the ones on an SD card.
- Hold goes back without loading or deleting.
- A snapshot holds passwords (DMR network, Wi-Fi). Keep that in mind when you download one and give it to somebody.

<table>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/snapshots.png" width="250" alt="Choose a snapshot"><br><sub>Choose a snapshot</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/snapshots-choice.png" width="250" alt="Load, Delete or Back"><br><sub>Load, Delete or Back</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/snapshots-delete.png" width="250" alt="Push again to delete it"><br><sub>Push again to delete it</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/snapshots-name.png" width="250" alt="Save this setup: the name"><br><sub>Save this setup: the name</sub></td>
</tr>
</table>

### Joining a new Wi-Fi network with the knob
1. Menu > **Network** > **Wi-Fi networks**. You see your saved networks with their signal; push one to connect to it.
2. Choose **Search for networks...** at the bottom. All networks in range appear, strongest first, with a lock (password) or "open", and "saved" or "in use".
3. Push a network:
   - **saved:** connects to it;
   - **open:** joins it straight away;
   - **with a password:** a keyboard opens. Turn to walk the keys, push to type. **ABC** / **#+=** switch to capitals and symbols, **del** removes the last character, **show/hide** hides the password, **OK** joins (a Wi-Fi password has at least 8 characters).
4. Wrong password: the keyboard comes back with "Did not connect: check the password", with what you typed kept.
5. Connected: choose the **slot** to save it in (the slot that already has this network, or the first free one, is pre-selected; "replaces …" warns when the slot holds another network), then its **name** on the same keyboard, pre-filled with the slot's current name (Home, Mobile, …). Push **OK** to save.
6. Hold on the slot list to not save it: it stays connected until the next reboot. Walking away saves it in the suggested slot, so it is not lost.

<table>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/wifi-saved.png" width="250" alt="The saved networks"><br><sub>The saved networks</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/wifi-search.png" width="250" alt="Search for networks"><br><sub>Search for networks</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/wifi-password.png" width="250" alt="The password"><br><sub>The password</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/wifi-connecting.png" width="250" alt="Connecting"><br><sub>Connecting</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/wifi-slot.png" width="250" alt="Choose the slot"><br><sub>Choose the slot</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/wifi-name.png" width="250" alt="and its name"><br><sub>and its name</sub></td>
</tr>
</table>

Joining new networks from the screen is Fernando's (PU2TQF, Community Edition) code; choosing the slot and name after connecting was added here.

### Firmware update from the menu
1. Menu > **System** > **Firmware update**. The screen shows the installed version, the latest version on GitHub (beta if you run a beta), both firmware sizes and the board.
2. The status line says **Up to date** when the installed firmware has the same size as the update file on GitHub, otherwise **Update available**. Several builds can share one date, so the size is what counts, just like on the web Firmware page.
3. Push, then push again to confirm. The download shows a progress bar. Keep the power on.
4. **Firmware ready: Push = reboot now, Hold = later.** "Later" still installs it at the next restart. This also works after an update started from the web page.

<table>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/firmware.png" width="250" alt="There is an update"><br><sub>There is an update</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/firmware-confirm.png" width="250" alt="Push again to install"><br><sub>Push again to install</sub></td>
</tr>
</table>

### Battery calibration (full battery not showing 100 %)
Every unit reads its battery a little differently (the chip's ADC and the voltage divider have tolerances), so a full battery could show e.g. 85 %. The hotspot corrects this with a calibration factor, stored per unit and kept by a factory reset.

- **By itself:** when you unplug USB after 3 hours or more of charging, the hotspot waits 2 minutes, measures for 1 minute and adjusts its calibration (averaged with the previous one, so it follows the battery as it ages). The log shows *[Battery] Full charge learned*.
- **Now, by hand:** charge the battery full, unplug USB, keep the hotspot running and choose **Battery is full**: on the device (Menu > **Settings** > **Battery** > **Battery is full**) or on the web (**Information → System Info**, next to the battery). It takes about 3 minutes; keep USB unplugged. After that it keeps learning by itself as above.
- **With a multimeter (DIY boards only, web):** System Info → *Advanced: I measured the cell with a multimeter*. USB unplugged, measure the battery voltage at the cell or its connector and enter it. The most exact calibration; the automatic learning leaves it alone afterwards. Not for a closed commercial unit.
- **Reset to default** removes the calibration. The calibration line shows the factor and where it came from: *by hand*, *learned* or *measured*.

<table>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/battery.png" width="250" alt="The Battery page"><br><sub>The Battery page</sub></td>
</tr>
</table>

---

## 14. Advanced Usage Scenarios & Best Practices

This section provides practical, real-world scenarios, advanced tips, and best practices for every major page, card, and button in the ESP32 MMDVM Hotspot web interface. Use these examples to maximize reliability, performance, and ease of use in the field.

### Main Page
- **Scenario:** After a firmware update, verify all modes and services are enabled and healthy. Use the Welcome Card for a feature summary, and the Services Card to check MQTT and VPN status.
- **Best Practice:** Always complete the First-time Setup Card after resets or updates. Use the Last 15 Calls Card to audit recent activity and spot anomalies.

### System Info Page
- **Scenario:** Device is unstable after enabling new services. Use Memory and Task Stack Usage Cards to monitor resource usage. Expand All Tasks for deep debugging.
- **Best Practice:** Regularly check Storage Card before OTA updates. Use Software Card to track uptime and reset reasons for long-term stability.

### System Hardware Page
- **Scenario:** Upgrading to a new OLED or SD card. Use OLED Settings and SD Card Settings Cards to match hardware specs. Save All & Reboot after multiple changes.
- **Best Practice:** Document all GPIO assignments for future troubleshooting. Use Reset buttons before swapping hardware.

### System Status Page
- **Scenario:** Moving device to a new location. Use WiFi Status Card to scan and connect to new networks. Check Ethernet Status for wired deployments.
- **Best Practice:** Use Station Information Card to confirm callsign and DMR ID before transmitting. Monitor WireGuard Status for secure remote access.

### System Files Page
- **Scenario:** Archiving logs and updating databases. Use SD Card Browser and LittleFS File Browser Cards to backup and manage files. Use Bootlogos Installer for branding.
- **Best Practice:** Regularly backup configuration and log files. Delete old files to maintain free space.

### Serial Monitor Page
- **Scenario:** Diagnosing modem errors. Use Log Viewer Card to copy logs for support. Use Status Bar Card to check UART health and reconnect if needed.
- **Best Practice:** Save logs before firmware updates. Use Clear to reset viewer for new troubleshooting sessions.

### Mode Pages
- **Scenario:** Testing new digital voice mode. Use Mode Status Card to enable/disable modes. Use Settings Cards to configure IDs, frequencies, and network servers.
- **Best Practice:** Save configuration before firmware updates. Use Reset to revert to defaults if issues arise.

### Service Pages
- **Scenario:** Setting up automation and secure access. Use MQTT Status Card to connect to broker and monitor events. Use WireGuard Status Card for VPN setup.
- **Best Practice:** Use Admin Actions Card for factory reset and service restarts after major changes. Regularly backup SD card files.

### Card & Button Best Practices
- **Save:** Always click Save after changing any configuration. Confirm changes are applied before rebooting.
- **Reset:** Use Reset before troubleshooting persistent issues or after hardware swaps.
- **Connect/Disconnect:** Use Connect after entering credentials; Disconnect before changing sensitive settings.
- **Upload/Download/Delete:** Backup files before deleting. Use Download for regular archiving.
- **Scan/Refresh:** Scan for networks before connecting; Refresh cards after file or configuration changes.
- **Reboot/Restart:** Use after major updates or troubleshooting. Prefer Restart Services for quick recovery.
- **Copy/Clear:** Copy logs for support; Clear before new diagnostics.
- **Install/Rollback:** Use Install for new bootlogos/firmware; Rollback after failed updates.

### Field Tips
- **Document all configuration changes and hardware assignments.**
- **Regularly backup files and configuration before updates or resets.**
- **Monitor color-coded indicators for early warning of issues.**
- **Use advanced settings for custom routing, automation, and remote access.**
- **Consult source file mapping in the Appendix for troubleshooting and customization.**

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
