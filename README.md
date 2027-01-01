# ESP32 MMDVM Hotspot

> **A note on commercial use:** this software has shown up on commercially sold devices without
> anyone contacting us first. We still help owners of those devices get them running properly - see
> [MANUFACTURER-NOTE.md](MANUFACTURER-NOTE.md) for the full story, our licensing position, and the
> commercially sold devices we know of.

---

<p align="center">
  <img src="images/esp32-mmdvm-logo-trans.png" alt="ESP32 MMDVM Hotspot Logo" width="200"/>
</p>

A FreeRTOS-based ESP32 firmware for a multi-mode digital voice modem hotspot. Designed for amateur radio operators, it currently supports DMR (BrandMeister, TGIF, FreeDMR and more, XLX reflectors), D-Star, YSF (System Fusion), M17, NXDN, P25, POCSAG and DAPNET, with a responsive web interface, MQTT integration, WireGuard VPN, UniversalMesh (share DMR and pages with other hotspots nearby over ESP-NOW), SD card database support, and over-the-air firmware updates. It runs on the ETH-Elite (OLED) board, on the commercially sold 1.9" TFT pocket hotspot (AliExpress / eBay, with knob and battery), on the LilyGO T-Display-S3 with an MMDVM_HS modem, and on a generic ESP32-S3 devkit with an OLED.

**Install it from your browser:** [web flasher](https://javastraat.github.io/esp32_mmdvm_hotspot/) (Chrome or Edge, no tools needed).

**New here?** Start with the [Quick Guide](quickguide.md): fresh flash, first start, knob and buttons, the menu and common problems, with pictures ([PDF, two pages to print](quickguide.pdf)). More detail is in the [user manual](usermanual.md) and the [full manual](usermanual-full.md).


## Current Firmware Version

The latest versions are in [version.txt](version.txt) (stable) and [version_beta.txt](version_beta.txt) (beta). The **Firmware** page of the web interface shows the installed and the latest version.


## Implemented Modes

| Mode | Status | Notes |
|------|--------|-------|
| **DMR** | ✅ Implemented | BrandMeister, TGIF, FreeDMR, ADN, SystemX, DMR+ (server list downloaded from pistar.uk) or an XLX reflector (number + module), network→RF and RF→network, jitter buffer, call history with BER and packet loss, BrandMeister talkgroup names, SMS/GPS data, self only, Talker Alias, auto-reconnect. "WRONG PASSWORD" on screen when the master refuses the login, network changes apply without a restart, the modem is reset by itself if it stops transmitting. RF late entry is still in testing. Relay to other hotspots through UniversalMesh (see Network Connectivity). |
| **POCSAG** | ✅ Implemented | RF paging transmitter, queue management, whitelist/blacklist. Switched on and off without a reboot; a page waits until no mode is busy (3 s after network traffic, 10 s after RF, as MMDVMHost). Optional Chinese pager encoding (YD/T 1053), from fernandofatech's Community Edition fork |
| **DAPNET** | ✅ Implemented | TCP paging network (or pages from UniversalMesh), message history, RIC filtering, no reboot when the settings change |
| **YSF (System Fusion)** | ✅ Implemented | YSF reflectors (YSFP/YSFD/YSFU) with relink and FCS rooms, public lists with search/favourites, late-entry callsigns. From fernandofatech (PR #12) |
| **M17** | ✅ Implemented | M17 reflectors, from fernandofatech's Community Edition fork |
| **NXDN** | ✅ Implemented | NXDN reflectors (reflector = talkgroup), from fernandofatech's Community Edition fork. |
| **P25** | ✅ Implemented | P25 reflectors (reflector = talkgroup), from fernandofatech's Community Edition fork. |
| **C4FM > DMR** (cross mode) | ✅ Implemented | A Yaesu in DN on a DMR talkgroup, both ways, through your DMR network login. No vocoder: the AMBE+2 voice is re-packed. From fernandofatech's Community Edition fork. |
| **DMR > YSF** (cross mode) | ✅ Implemented | A DMR radio on a YSF reflector or FCS room, both ways; only DN callers can be heard (VW needs a vocoder). Built on fernandofatech's C4FM/DMR conversion. |
| **DMR > NXDN** (cross mode) | ✅ Implemented | A DMR radio on an NXDN reflector, both ways, with your NXDN ID. No vocoder: the AMBE+2 voice is re-packed. Built on fernandofatech's AMBE+2 and NXDN code. |
| **C4FM > NXDN** (cross mode) | ✅ Implemented | A Yaesu in DN on an NXDN reflector, both ways, with your NXDN ID. No vocoder: the AMBE+2 voice is re-packed. Built on fernandofatech's C4FM/DMR and NXDN code. |
| **NXDN > YSF** (cross mode) | ✅ Implemented | An NXDN radio on a YSF reflector or FCS room, both ways; only DN callers can be heard (VW needs a vocoder). Built on fernandofatech's C4FM/DMR and NXDN code. |
| **C4FM > P25** (cross mode) | ✅ Implemented | A Yaesu in VW (voice wide) on a P25 reflector, both ways, with your DMR ID. No vocoder: the IMBE voice is re-packed. Built on fernandofatech's C4FM and P25 code. |
| **P25 > YSF** (cross mode) | ✅ Implemented | A P25 radio on a YSF reflector or FCS room, both ways; only VW callers can be heard (DN needs a vocoder). Built on fernandofatech's C4FM and P25 code. |
| **NXDN > DMR** (cross mode) | ✅ Implemented | An NXDN radio on a DMR talkgroup, both ways, through your DMR network login. No vocoder: the AMBE+2 voice is re-packed. Built on fernandofatech's C4FM > DMR and NXDN code. |
| **D-Star** | ✅ Implemented | DCS, XRF (DExtra) and XLX reflectors, reflector list with search, your own reflector by host, UR commands and echo test, from fernandofatech's Community Edition fork. |

One voice mode is active at a time (DMR, D-Star, YSF, M17, NXDN, P25, or a cross mode: C4FM > DMR, C4FM > NXDN, C4FM > P25, NXDN > DMR, NXDN > YSF, P25 > YSF, DMR > YSF or DMR > NXDN), switched without a reboot from the web or the TFT menu (see `src/mmdvm/MODES.md`). The multi-mode core and YSF (PR #12), the XLX idea, D-Star, M17, FCS, NXDN, P25, the C4FM > DMR cross mode and its AMBE+2 conversion, DMR SMS/GPS, the BrandMeister talkgroup list, the BrandMeister / TGIF Manager (static talkgroups), the Chinese pager encoding, the modem start-up fixes for battery boards, the design of the knob menu (reflector and talkgroup pickers, Link TG), its Calibrate screen and the Boot Screen Maker (TFT) come from [fernandofatech](https://github.com/fernandofatech) and his Community Edition fork, all credit to him.

### Cross modes

A radio in one mode on the network of another, both ways, without a vocoder (the same voice codec on both sides, only the
error correction is re-packed). Menu **Cross Modes**; each is a mode of its own.

| Cross mode | Your radio | Network | Voice the other way | Host tested |
|---|---|---|---|---|
| **C4FM > DMR** | Yaesu C4FM in DN | DMR talkgroup (your DMR login) | DMR calls on the talkgroup | ✅ 120 checks (fernandofatech's tests) |
| **DMR > YSF** | DMR, TS2 | YSF reflector / FCS room | DN callers only (VW / FR needs a vocoder) | ✅ 65 overs, bit exact |
| **NXDN > DMR** | NXDN 4800 | DMR talkgroup (your DMR login) | DMR calls on the talkgroup | ✅ 65 overs, bit exact |
| **DMR > NXDN** | DMR, TS2 | NXDN reflector (= NXDN talkgroup) | NXDN calls on the reflector | ✅ 65 overs, bit exact (the same streams) |
| **C4FM > NXDN** | Yaesu C4FM in DN | NXDN reflector (= NXDN talkgroup) | NXDN calls on the reflector | ✅ 65 overs, bit exact |
| **NXDN > YSF** | NXDN 4800 | YSF reflector / FCS room | DN callers only (VW / FR needs a vocoder) | ✅ 65 overs, bit exact (the same streams) |
| **C4FM > P25** | Yaesu C4FM in VW (Voice FR) | P25 reflector (= P25 talkgroup) | P25 calls on the reflector | ✅ 65 overs, bit exact |
| **P25 > YSF** | P25 phase 1 | YSF reflector / FCS room | VW callers only (DN needs a vocoder) | ✅ 65 overs, bit exact (the same streams) |

Codecs: AMBE+2 for DMR, C4FM DN and NXDN; IMBE for P25 and C4FM VW.
D-Star (AMBE) and M17 (Codec 2) have no partner with the same codec.

C4FM > DMR and NXDN > DMR need a direct DMR network login (BrandMeister or another master), not DMR from the
UniversalMesh: their pages say so in mesh mode.


## Features

### Radio & Protocols

- One voice mode at a time, DMR, D-Star, YSF, M17, NXDN or P25, switched without a reboot (the mode bar on each mode page, the home page or the TFT menu)
- Cross modes (menu **Cross Modes**), without a vocoder: **C4FM > DMR** (a Yaesu in DN on a DMR talkgroup), **DMR > YSF** (a DMR radio on a YSF reflector) **NXDN > DMR** (an NXDN radio on a DMR talkgroup), **DMR > NXDN** (a DMR radio on an NXDN reflector), **C4FM > NXDN** (a Yaesu in DN on an NXDN reflector), **NXDN > YSF** (an NXDN radio on a YSF reflector), **C4FM > P25** (a Yaesu in VW on a P25 reflector) and **P25 > YSF** (a P25 radio on a YSF reflector), both ways
- DMR on BrandMeister, TGIF, FreeDMR, ADN Systems, SystemX, DMR+ or an XLX reflector (pick it by number and module, with a searchable reflector list): network→RF and RF→network, group/private call flag, CW ID, DMR test transmission
- DMR server list downloaded from pistar.uk (cached in LittleFS, refreshed weekly) with a built-in list as fallback; picking a server fills in its port and public password
- DMR call history with BER (AMBE bit errors, as MMDVMHost) and packet loss for network calls; the BER of your own radio also goes to the network
- BrandMeister talkgroup names in the call list, and a searchable talkgroup list by region on the DMR page
- DMR SMS and GPS (data calls) both ways, optional Talker Alias to the radio (off by default), "only my DMR ID" (self only), TX time limit
- TX level (how strongly the modem modulates) adjustable while the hotspot runs, no reboot (Modem Settings, or the knob on TFT boards: Radio > TX level)
- Frequency, colour code and RF power with the knob on TFT boards, no reboot (Radio menu): only the amateur band in use, without the satellite parts, and the old frequency stays when the modem refuses the new one
- **Services** with the knob on TFT boards: DAPNET, Telegram, MQTT, WireGuard and UniversalMesh on / off, with their state (Network > Services)
- **Pager** with the knob on TFT boards: POCSAG on / off next to the voice mode, send a page (ready-made or typed text), read the pages received from DAPNET and sent
- Network audio with a jitter buffer as MMDVMHost (360 ms, lost packets filled in), so a late packet no longer drops the carrier
- Disconnect talkgroups (the hotspot sends the 4000 call itself, from the DMR page or the TFT menu) and an optional "one talkgroup at a time" mode
- Network audio paced by the modem's own queue, so long calls stay clean (`DMR_TX_FLOW_CONTROL` in `include/config.h`, 0 = the old fixed timer)
- The modem is reset by its RESET pin at every start, so it never stays silent after an OTA restart
- YSF (System Fusion) reflectors: public list with search, by country and favourites (web and TFT menu), relink after a network problem
- FCS rooms in YSF mode (the other Fusion network): room list with search and favourites on the web page
- M17, NXDN and P25 reflectors, each with a public list, search and favourites on its web page
- D-Star: DCS, XRF (DExtra) and XLX reflectors with a reflector list or your own host, UR commands (link / unlink from the radio) and an echo test
- **Web player**: listen to the current DMR, M17, P25, D-Star, YSF (DN and VW) or NXDN call in the browser (🔊 button in the top bar); the hotspot hands over the coded voice, the browser decodes it (Codec 2, RadioFoundry's IMBE and D-Star decoders, and for DMR, YSF DN and NXDN the AMBE+2 decoder from [VA3BPF's dmr-vocoder](https://github.com/va3bpf/dmr-vocoder), made for [OpenDMR](https://github.com/va3bpf/OpenDMR) and used with his kind permission, see [the permission](https://github.com/va3bpf/OpenDMR/issues/572); YSF DN and NXDN voice is re-packed for it with fernandofatech's C4FM/DMR converter and NXDN code). Encrypted DMR, P25 and NXDN calls stay silent. In M17 you can also talk from the player (**Hold to talk**: the browser encodes your microphone as Codec 2, the hotspot sends it to the reflector; needs an https page, from fernandofatech's CE).
  - *The AMBE+2 decoder is free for radio amateurs. Selling hardware with this firmware on it needs VA3BPF's own written permission for his part, on top of ours; it grants no patent rights (AMBE+2 is DVSI's). See `THIRD_PARTY_NOTICES.md`.*
- Test reflector and test audio (`tools/test-reflector`, `test-audio`): play a recorded QSO to a hotspot over M17, P25, D-Star, YSF (DN or VW), DMR or NXDN, to hear the web player or your radio without anyone on the air
- POCSAG transmitter with queue and whitelist/blacklist, DAPNET client; POCSAG and DAPNET switch on and off without a reboot, and a page waits until the other modes are quiet; pages you send yourself go before the ones from DAPNET
- Chinese pager encoding (YD/T 1053: GB2312 with SI/SO shift codes) for Chinese pagers, off by default (switch on the POCSAG page). From fernandofatech's Community Edition fork (PR #61, asked for by BD4TWO)
- HamPager: send paging messages to a callsign from the web page
- Country, name and flag lookup from the callsign (DMR database on the SD card of the ETH-Elite, online RadioID lookup, callsign prefix table)
- MMDVM modem firmware (MMDVM_HS_Hat) can be flashed over the air from the web interface

### Network Connectivity

- WiFi with 6 stored networks and a setup access point, Ethernet (W5500, ETH-Elite board), mDNS
- WireGuard VPN, MQTT, Telegram notifications (and POCSAG pages forwarded to Telegram)
- **Watch list:** a Telegram message, a page and a star or notice on the screen when a callsign, talkgroup or reflector you choose is heard, in every mode
- **Net reminder:** a notice on the screen, a Telegram message or a page a few minutes before a net starts, on the day and time you choose
- **Band conditions:** how good the HF bands are by day and by night, with solar data from [HAMQSL.com](https://www.hamqsl.com/solar.html) by N0NBH and storm warnings from NOAA, on a web page and on a TFT screen
- **Quiet hours:** at night no screen, pop-ups, Telegram or watch list messages; a 112 always comes through
- **UniversalMesh** ([johestephan/UniversalMesh](https://github.com/johestephan/UniversalMesh) by PD8JO, v2): share DMR and POCSAG with other hotspots in your neighbourhood (Wijk) over ESP-NOW, without internet on the receiving side. One hotspot forwards its BrandMeister traffic into the mesh, the others choose UniversalMesh as their DMR / DAPNET source and send RF calls back the same way. The hotspot is a mesh node: it finds the Wijk's coordinator or LoRa WTW gateway by itself and registers there under its callsign, with its location. With more than one coordinator nearby you can choose the one to use. The **Home channel** is an encrypted channel of your own: the same name, salt and key as on your coordinator. Its web page shows the coordinator, the Wijk, where the DMR comes from and the packet counters. Calls and pages also reach small satellite displays (for example a T-Watch). **Chat and 112 emergency messages**: Channel 1 chat and 112 messages are received into an inbox (the last 20, kept across a reboot) and can be sent from the web page and the knob menu; a 112 takes over the screen in red until a push, and can be forwarded to Telegram and MQTT. Messages can be deleted one by one or all at once, on the web page and on the device

### Time & Synchronisation

- NTP time sync with time zone setting

### Web Interface

- Dashboard with live "On Air" status, last 15 calls, modes and services at a glance. The Modes card shows what is running (the active mode with its state, and POCSAG) and below that the other modes, grouped by the radio they are for (DMR, Yaesu C4FM, NXDN, P25, D-Star / M17): one click switches. The Active mode list has the same groups
- Live view of the display on the home page: the OLED (ETH-Elite) and the TFT screen (TFT boards), with power and brightness controls and full-screen. TFT boards also have screen timeout and rotation
- **Live View** page (every board): world map with your location and the caller's country lit up, arc with a travelling dot, distance, recent callers, full-screen for a TV or tablet; map and script cached by the browser
- Battery calibration on TFT boards (System Info, or the knob menu): learns a full battery by itself after a long charge, or "Battery is full", or a multimeter value
- Setup wizard (`/setup`) and first-time setup card on the home page. The wizard asks for your radio and where you want to talk, and that picks the active mode, cross modes included (pairs that would need a vocoder are greyed out, with a hint such as "set your Yaesu to VW"). BrandMeister is only asked for DMR talkgroups; the colour code, RAN or NAC follows the radio. For a reflector mode the browser opens that mode's page after the reboot, to pick a reflector
- Mode bar on every mode page: shows which mode is active, "Make X active" and "Turn off" without a reboot
- Callsigns in the call list link to their QRZ.com page
- Confirmations and messages appear inside the page, not as browser popups
- Can be added to a phone's home screen as an app (PWA icons)
- Login with basic authentication (on/off, own port and password), file browsers for flash and SD card, SD card format (FAT32), serial monitor, system information

### MQTT Integration

- Status, call events and hardware information as MQTT messages, and remote commands protected by a token

### Firmware Updates

- Over-the-air updates for the ESP32 (stable and beta) and for the modem, from the **Firmware** page; on TFT boards also from the knob menu (**System > Firmware update**, push to reboot into it)
- The device checks for a new version after boot and every few hours when the radio is quiet, and shows a banner on every page when one is available
- The device only accepts the firmware file made for its own board
- **Optional usage report**, off by default: a switch on the **Firmware** page sends an anonymous report every 6 hours (version, board, mode), so everybody can see what is in use. What is sent and stored, and how to show the numbers on a web page: [docs/telemetry.md](docs/telemetry.md)
- Install or repair over USB with the [web flasher](https://javastraat.github.io/esp32_mmdvm_hotspot/)

### Storage

- Internal flash (LittleFS) on all boards
- microSD card on the ETH-Elite only (DMR user database, snapshots). The 1.9" TFT boards have no SD card: they use the larger flash storage and online lookups instead

### Display & Indicators

- 128×64 OLED (ETH-Elite and devkit; SSD1306 / SSD1308 or SH1106, chosen on the Hardware page with the Pi-Star / MMDVMHost OLED type numbers 3, 4 and 6) or 1.9" colour TFT (call screen with world map and flags, zooming in on callers near you with the Live View's country outlines, status, system, paging)
- TFT pages: main (live call / last heard), Recent Calls, Conditions (HF bands, when switched on), Today (calls, calls per hour, airtime, busiest talkgroups), Status (network, Wi-Fi, IP address, services). A state badge in the top bar: IDLE, TX / RX, OFFLINE, STARTING (the modem is starting) or NO MODEM
- Knob menu in groups (Talkgroups, Mode, Radio, Network, Settings, System), as a **wheel** of large icons with a line that says what each one does, or as a simple list (Settings > Menu style). It only offers what applies to the active mode (design from fernandofatech's Community Edition fork): **Link TG** (the talkgroup just heard, DMR), reflector and talkgroup pickers for every mode (all with **Search**; **YSF**, **D-Star** and **M17** reflectors with a module picker, **P25 / NXDN** talkgroups, **DMR** favourites and talkgroups from the BrandMeister list by country, also for C4FM / NXDN > DMR), mode, disconnect talkgroups, system, battery (status and calibration: learns its own 100 % after a long charge, or "Battery is full"), power profile, brightness (remembered), battery saver (on battery "full" shows as "mid", on by default), screen off, **screen timeout**, **time zone**, rotate, **Call screen** (the world map, or **big text**: callsign, flag, name, place and country in large type, readable from a distance), **Boot logo** (full-screen preview, push twice to set, Default; downloads the logo pack first when there is none), radio setup, **Pager** (while POCSAG is on: send a page, pages received and sent), **Services** (DAPNET, Telegram, MQTT, WireGuard, UniversalMesh on / off), **UniversalMesh** (while it is on: the chat / 112 inbox, send Ch 1, Home or 112, delete messages, mesh info; the first item of the menu while there are unread messages, and an envelope in the top bar: orange, blue for an unread Home message, red for an unread 112), **Static talkgroups** (BrandMeister / TGIF with an API key: add from the talkgroup list, make the linked talkgroup static, remove statics, from fernandofatech's Community Edition fork), **Calibrate** (DMR: find the modem's RX offset by the bit error rate of your own key-ups, like Pi-Star's MMDVMCal, from fernandofatech's Community Edition fork), **Frequency**, **Color code** and **RF power** (no reboot), **Snapshots** (save this setup under a name, delete one, or load one for another place or network: only its radio / network / mode settings, Wi-Fi and login stay, then a restart), Wi-Fi (search and type a new password with the knob), **Set up with phone** (the setup Wi-Fi at once, with a QR code to join it, for a first setup or on the road), web page QR code, firmware update, CW ID, restart, **switch off** (with a battery), about. See usermanual-full.md section 13
- Status LED, buttons (long press = CW ID; on OLED boards a 5 s hold = **Set up with phone**: the setup Wi-Fi at once, with a QR code on the OLED), rotary encoder and battery gauge on supported boards

<table>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/page-call-zoom.png" width="250" alt="A call, with the map zoomed in"><br><sub>A call, with the map zoomed in</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/page-call-big.png" width="250" alt="The same call in big text"><br><sub>The same call in big text</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/page-today.png" width="250" alt="Today"><br><sub>Today</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="260"><img src="images/manual/menu-talkgroups.png" width="250" alt="The menu: a wheel of icons"><br><sub>The menu: a wheel of icons</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/mode-dmr.png" width="250" alt="Choose the mode"><br><sub>Choose the mode</sub></td>
<td align="center" valign="top" width="260"><img src="images/manual/mesh-inbox.png" width="250" alt="UniversalMesh messages"><br><sub>UniversalMesh messages</sub></td>
</tr>
</table>

The TFT screens, with made-up callsigns. All of them are in [usermanual-full.md, section 13](usermanual-full.md#13-tft-boards-screen-and-knob).

### Monitoring & Logging

- Log viewer, serial monitor, memory and task statistics on the System Info page

### Configuration Management

- Settings in NVS, export/import as text, named snapshots on flash or SD card (flash snapshots can also be saved and loaded with the knob on TFT boards), "Clean Start" (erase all settings at the next boot)


## Hardware Requirements

An ESP32-S3 board with 16 MB flash (8 MB for two devkit builds) and PSRAM, plus an MMDVM_HS-compatible modem board (UART). Supported boards:

| Board | Display | Status | Web flasher choice | Update file |
|-------|---------|--------|--------------------|-------------|
| ETH-Elite ESP32-S3 + JumboSPOT | OLED, Ethernet, SD card | Reference hardware, developed and tested here | ETH-Elite | `update.bin` |
| LilyGO T-Display-S3 + MMDVM_HS modem (bare board, no encoder) | 1.9" colour TFT | Supported, tested | LilyGO | `update_tft.bin` |
| 1.9" TFT hotspot sold on AliExpress / eBay | 1.9" colour TFT, knob, battery | Supported, its own dedicated build | 1.9" TFT hotspot | `update_tft_commercial.bin` |
| Generic ESP32-S3 devkit + MMDVM board (OLED, no Ethernet/SD) | OLED | Experimental, tested with 16 MB flash, 8 MB flash untested | ESP32-S3 devkit (16/8 MB flash, Quad PSRAM) | `update_s3_oled_16mb.bin` / `update_s3_oled_8mb.bin` |
| Generic ESP32-S3 devkit + MMDVM board (OLED, no Ethernet/SD), Octal PSRAM | OLED | Experimental, tested on a board with 16 MB flash and 8 MB Octal PSRAM, 8 MB flash untested | ESP32-S3 devkit (16/8 MB flash, Octal PSRAM) | `update_s3_oled_16mb_opi.bin` / `update_s3_oled_8mb_opi.bin` |

Choose the devkit build by **flash size and PSRAM type**. Boards sold as N16R8 can have Quad or Octal PSRAM: the name alone does not tell, we have seen both. If yours does not start, or reports `wrong PSRAM line mode`, install the other build for the same flash size. A Quad (QSPI) build on an Octal (OPI) board can leave PSRAM unavailable and the web interface unreachable. If you built the 16 MB OPI firmware before it had its own board marker, install the Octal image over USB once to switch to the [OPI update channel](HARDWARE.md#4-generic-esp32-s3-devkit--mmdvm-board).

Modem firmware: MMDVM_HS_Hat v1.6.1 or v1.6.6 (v1.5.2 also works). All pins are listed in [HARDWARE.md](HARDWARE.md).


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
4. The **Setup Wizard** (`/setup`) opens by itself. Over the access point it starts with **Your Wi-Fi** (search, pick the network, type its password; joined after the reboot). Enter your callsign and DMR ID, pick **your radio** and **where you want to talk** (this picks the active mode, for example a Yaesu on DMR talkgroups = C4FM > DMR), the BrandMeister password when you talk on DMR talkgroups, the frequency and your board, then **Save & Reboot**. For a reflector mode (YSF, NXDN, P25, D-Star, M17 and the cross modes to them) the browser then opens that mode's page: pick a reflector there. Everything can be changed later (the callsign under **Settings → Hotspot Config**, where you can also set the SSID 0-99 and your location)
5. On a LilyGO T-Display-S3 (no built-in modem): **Settings → Modem Settings → Board preset**, choose *LilyGO T-Display-S3 + JumboSPOT* and Save. The ETH-Elite and the commercial 1.9" TFT hotspot need no preset - their builds already default to the right pins
6. When you talk on DMR talkgroups: go to **Modes → DMR Mode**. The mode bar at the top shows whether DMR is active (if not: **Make DMR active**). Check the BrandMeister server and your hotspot password (the one from BrandMeister Selfcare, default `passw0rd`) and save. The RX/TX frequency and the colour code are under **Settings → Modem Settings**
7. **Last:** go to **Network → WiFi Config**, add your home WiFi and click **Save All & Reboot**. The hotspot leaves its setup network, joins your WiFi and connects to BrandMeister. Reconnect your phone or computer to your home WiFi and open `http://esp32-mmdvm.local` (or the IP address shown on the device screen or in your router)

If the hotspot cannot join your WiFi (wrong password), the `MMDVM-Setup` network comes back after a few attempts, so you can correct it.

### Firmware files

| File in `firmware/` | Use |
|---------------------|-----|
| `update.bin`, `update_beta.bin` | OTA update for the ETH-Elite (stable / beta) |
| `update_tft.bin`, `update_tft_beta.bin` | OTA update for the LilyGO T-Display-S3 (bare board, stable / beta) |
| `update_tft_commercial.bin`, `update_tft_commercial_beta.bin` | OTA update for the commercial 1.9" TFT hotspot (stable / beta) |
| `update_s3_oled_16mb.bin`, `update_s3_oled_8mb.bin` (and `_beta`) | OTA update for ESP32-S3 devkits with Quad PSRAM (stable / beta) |
| `update_s3_oled_16mb_opi.bin`, `update_s3_oled_8mb_opi.bin` (and `_beta`) | OTA update for ESP32-S3 devkits with Octal PSRAM (stable / beta) |
| `factory_eth_elite.bin`, `factory_tft.bin`, `factory_tft_commercial.bin`, `factory_s3_oled_16mb.bin`, `factory_s3_oled_16mb_opi.bin`, `factory_s3_oled_8mb.bin`, `factory_s3_oled_8mb_opi.bin` (and `_beta`) | Complete USB image (bootloader, partition table and firmware), flashed at address `0x0`. Used by the web flasher |
| `mmdvm/` | MMDVM modem firmware |

### Building from source

- **PlatformIO** (pinned core and libraries, see [platformio.ini](platformio.ini)): `pio run -e eth-elite`, `pio run -e tdisplay-s3`, `pio run -e tft-commercial`, or `pio run -e s3-oled-16mb` / `s3-oled-8mb` (Quad PSRAM) or `pio run -e s3-oled-16mb-opi` / `s3-oled-8mb-opi` (Octal PSRAM); add `-t upload` to flash over USB.
- **Arduino IDE / arduino-cli:** the ETH-Elite build; board definitions are in [boards/](boards/). Install [UniversalMesh](https://github.com/johestephan/UniversalMesh) by PD8JO once as a library (the folder `lib/UniversalMesh` of commit `43b5a50`, the same version as in platformio.ini) and add `-DUM_DEBUG_MODE=0 -DUM_NO_USER_CONFIG -DUM_ESPNOW_RX_QUEUE_DEPTH=8` to the compiler flags; PlatformIO and `build-firmware.sh` fetch it themselves.
- **Release builds** (maintainers): `./build-firmware.sh [normal|beta|both] [--no-push] [--no-commit] [--no-tft]` builds the update files and USB images, checks the board markers and updates the version files and the web flasher manifests.


## Web Interface Pages

| Page | URL | Description |
|------|-----|-------------|
| Home | `/` | On Air, last 15 calls, modes (grouped by radio, one click switches) and services, live display, first-time setup |
| Live View | `/live` | World map with the caller, distance and recent callers, full-screen |
| Web player | `/player` | Plays the current DMR, M17, P25, D-Star, YSF (DN and VW) or NXDN call in the browser (🔊 button in the top bar) |
| Setup Wizard | `/setup` | Step-by-step first setup: station, your radio and where to talk (= the active mode), BrandMeister (DMR talkgroups only), frequency and colour code / RAN / NAC, board, location |
| DMR | `/mode-dmr` | Network (BrandMeister and others) and hotspot password, talkgroups, favourite talkgroups, BrandMeister / TGIF Manager (static talkgroups, API key), BrandMeister talkgroup list, XLX reflector, test transmission, mode bar |
| D-Star | `/mode-dstar` | Reflector (DCS / XRF / XLX) and module, reflector list, own host, mode bar |
| YSF / C4FM | `/mode-ysf` | YSF reflectors and FCS rooms, public lists with search and favourites, mode bar |
| M17 | `/mode-m17` | M17 reflector and module, public list with search and favourites, mode bar |
| NXDN | `/mode-nxdn` | NXDN reflector (= talkgroup), public list, mode bar |
| P25 | `/mode-p25` | P25 reflector (= talkgroup), public list, mode bar |
| C4FM > DMR | `/mode-ysf2dmr` | Cross mode: DMR talkgroup (number or the BrandMeister list), state and counters, mode bar |
| NXDN > DMR | `/mode-nxdn2dmr` | Cross mode: DMR talkgroup (number or the BrandMeister list), the NXDN group the radio hears it on, state and counters, mode bar |
| DMR > NXDN | `/mode-dmr2nxdn` | Cross mode: NXDN reflector (the NXDN page's list), the talkgroup the radio hears it on, your NXDN ID, state and counters, mode bar |
| C4FM > NXDN | `/mode-ysf2nxdn` | Cross mode: NXDN reflector (the NXDN page's list), your NXDN ID, state and counters, mode bar |
| NXDN > YSF | `/mode-nxdn2ysf` | Cross mode: YSF reflector (the YSF page's list), the NXDN talkgroup the radio hears it on, state and counters, mode bar |
| C4FM > P25 | `/mode-ysf2p25` | Cross mode: P25 reflector (the P25 page's list), state and counters, mode bar |
| P25 > YSF | `/mode-p252ysf` | Cross mode: YSF reflector (the YSF page's list), the P25 talkgroup the radio hears it on, state and counters, mode bar |
| DMR > YSF | `/mode-dmr2ysf` | Cross mode: YSF reflector (the YSF page's list), the talkgroup the radio hears it on, state and counters, mode bar |
| POCSAG | `/mode-pocsag` | Frequency, queue, RIC, whitelist/blacklist, send a page |
| WiFi Config | `/system-wifi` | 6 stored networks, setup access point, WiFi scan |
| Network Config | `/system-network` | Hostname and network, time zone, web login (on/off, port, password), Ethernet |
| WireGuard VPN | `/service-wireguard` | Keys, endpoint, DNS, allowed IPs |
| UniversalMesh | `/service-espnow` | Forward BrandMeister into the mesh, DMR / POCSAG forwarding, coordinator, Wijk registration, DMR source, packet counters, Home channel (encrypted), pop-ups on the screen (Ch 1 / Home on or off), Mesh Messages (Ch 1 / Home / 112 inbox, send, delete) |
| DAPNET | `/service-dapnet` | DAPNET server and login, source (DAPNET or UniversalMesh), received messages |
| HamPager | `/service-hampager` | Account and sending paging messages |
| Telegram | `/service-telegram` | Bot settings, test message, POCSAG pages forwarded to Telegram, UniversalMesh 112 forwarded to Telegram |
| Watch List | `/service-watchlist` | Callsigns, talkgroups and reflectors to show on the screen or get a Telegram message or page about, and when they were last heard |
| Band Conditions | `/system-bands` | HF band conditions by day and by night, solar flux, A and K index, on / off |
| Net Reminder | `/service-nets` | Nets with day, time and talkgroup or reflector, and a reminder on the screen, Telegram or pager a few minutes before |
| MQTT | `/service-mqtt` | Broker, authentication, topics, hardware interval, command token, UniversalMesh 112 on `mmdvm/mesh/112` |
| Hotspot Config | `/system-hotspot` | Callsign, DMR ID, SSID, hotspot location, quiet hours |
| Modem Settings | `/system-modem` | RX/TX frequency, colour code, RF power, frequency correction, TX level (applied without a reboot), TX time limit, board preset, modem pins and baud rate, CW ID |
| Hardware Settings | `/system-hardware` | Display (OLED screen type, TFT), buttons and battery, LED, SD card |
| SD Card | `/system-sdcard` | Status, file browser, format (FAT32) |
| DMR Database | `/system-database` | SQLite / CSV database download to the SD card, DMR ID search (ETH-Elite: the board with an SD card) |
| LittleFS | `/system-littlefs` | Flash storage status, owner information, file browser |
| Server Lists | `/system-lists` | Downloaded server and reflector lists (DMR, YSF, FCS, M17, NXDN, P25, D-Star) with refresh |
| Firmware | `/system-firmware` | OTA update for the ESP32 and the modem, partitions, ArduinoOTA |
| Backup/Restore | `/system-backup` | Export / import settings, snapshots on flash and SD card |
| Extras | `/system-extra` | Boot logo packs, Boot Screen Maker (your own boot logo from your callsign or a picture) |
| Administration | `/system-admin` | Reboot, service restart, factory reset / Clean Start, NVS usage, power profile |
| System Status | `/system-status` | Station, WiFi, Ethernet, modem, WireGuard, MQTT, SD card |
| System Info | `/system-info` | Hardware, memory, task stacks, storage, software, modem, network, battery calibration |
| Serial Monitor | `/system-serialmonitor` | Live log |
| License | `/license` | License text |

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
| **Core 1** — modem and RF-driven protocols, never blocked by network/web work | MODEM, DMR, D-Star, YSF, M17, P25, NXDN, POCSAG, TFT display (TFT boards), Serial (Improv Wi-Fi) |
| **Core 0** — networking, storage and services | WiFi, Ethernet, Web Server, OLED display, SD Card, NTP, ArduinoOTA, DAPNET, MQTT, Telegram, WireGuard, UniversalMesh, Sensor, LED |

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
- **mode_*.h, service_*.h**: Additional pages for each digital mode and service (DMR, D-Star, YSF, M17, NXDN, P25, POCSAG, DAPNET, HamPager, MQTT, Telegram, WireGuard, UniversalMesh).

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
- **src/mmdvm/**: Digital voice and paging protocols (DMR, POCSAG, DAPNET, YSF, D-Star, M17, P25, NXDN) and the multi-mode core (`MODES.md`).
- **src/boards/**, **src/display/**: Board profiles (pins, capabilities) and the display drivers (OLED, TFT).
- **src/services/**: Network services: MQTT, Telegram, WireGuard, UniversalMesh (`system_espnow.cpp`; the library itself is fetched at build time, see Building from source).
- **src/web/handlers/**: HTTP API endpoint handlers (web_handlers_*.h/cpp) for admin, config, WiFi, bootlogos, snapshots, and more.
- **src/web/pages/**, **src/web/include/**, **src/web/api/**: Web UI pages, shared styles/navigation, and API pages.
- **src/wireguard/**: Third-party code (see THIRD_PARTY_NOTICES.md). UniversalMesh is not in the repository: PlatformIO and `build-firmware.sh` fetch it at build time.

Every `#include` uses a path from the repository root (for example `"src/system/system_wifi.h"`), so the project builds the same way in the Arduino IDE, arduino-cli and PlatformIO.

### Other folders

- **firmware/**: Firmware update files, USB flash images and MMDVM modem firmware.
- **docs/**: GitHub Pages site: the [web flasher](https://javastraat.github.io/esp32_mmdvm_hotspot/) (ESP Web Tools) and its manifests.
- **images/**: Bootlogos and UI assets.
- **boards/**: Board definitions and partition tables.
- **factory-setup/**: Factory setup sketches and configs.
- **tools/**: Build helpers for PlatformIO (build date, quiet warnings) and image converters.
- **receivers/**: Separate ESP-NOW receiver firmware for satellite displays (LilyGO T-Watch 2020, Ulanzi TC001, M5Dial), one folder per device.
- **test-sketches/**: Standalone test sketches (ESP-NOW transmitter/sniffer, T-Display-S3 screen test, ...).

## Web UI Features

- **Navigation**: Sidebar/menu for all pages.
- **Live Status**: Real-time cards for radio activity, hardware, and network.
- **File Management**: Upload, download, delete, and organize files on both flash and SD card.
- **Bootlogos**: Download and install logo packs directly from the web UI, or make your own with the **Boot Screen Maker** (callsign or picture, TFT colour or OLED black-and-white).
- **Hardware Settings**: Configure pins and peripherals with instant feedback.
- **OTA Updates**: Update firmware for both ESP32 and modem from the browser.
- **Snapshots**: Save/load full configuration snapshots to flash or SD card.

## License

**Amateur Radio Non-Commercial License** — Copyright (c) 2025-2026 PD2EMC and PD8JO.

- **Free for every licensed radio amateur** to use, study, modify and share, non-commercially.
- **Keep the credits:** PD2EMC & PD8JO must stay credited, and modified versions are shared under the same license, with source.
- **No commercial use without our written consent.** This includes selling the software, and selling hotspots or other hardware with it installed, by any manufacturer, seller or distributor, in any country or marketplace.

Full terms: [LICENSE](LICENSE). Third-party components (MMDVM modem firmware, WireGuard, the Codec 2, IMBE and D-Star voice decoders of the web player and others) keep their own licenses: see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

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

### Band Conditions
- **HAMQSL.com** (Paul Herrman, N0NBH): https://www.hamqsl.com/solar.html
- **NOAA Space Weather Prediction Center:** https://www.swpc.noaa.gov/

### Community Edition

<p align="center">
  <img src="https://raw.githubusercontent.com/fernandofatech/esp32-mmdvm-hotspot-ce/main/website/docs/assets/screens/tft-call.png" width="32%" alt="Community Edition: call on the TFT screen">
  <img src="https://raw.githubusercontent.com/fernandofatech/esp32-mmdvm-hotspot-ce/main/website/docs/assets/screens/tft-menu.png" width="32%" alt="Community Edition: knob menu">
  <img src="https://raw.githubusercontent.com/fernandofatech/esp32-mmdvm-hotspot-ce/main/website/docs/assets/screens/tft-today.png" width="32%" alt="Community Edition: Today page">
</p>

**[ESP32 MMDVM Hotspot · Community Edition](https://github.com/fernandofatech/esp32-mmdvm-hotspot-ce)**
by Fernando (PU2TQF) is our community edition: built on this project and following it, maintained by
the community, mainly for the commercial pocket hotspot with the 1.9" TFT. Unofficially, we've crowned
it *the* official Community Edition 🙂

Questions or problems with the Community Edition go to
[its own issues and discussions](https://github.com/fernandofatech/esp32-mmdvm-hotspot-ce/issues).
Fernando also contributes to this project directly; his work here is credited in
[CHANGELOG.md](CHANGELOG.md).

---

**73 and enjoy your ESP32 MMDVM Hotspot!**

*This project is for licensed amateur radio operators only. Not for commercial use.*

**Developed by PD2EMC & PD8JO**