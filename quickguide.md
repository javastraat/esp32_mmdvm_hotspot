# ESP32 MMDVM Hotspot: Quick Guide

Two pages to print: [quickguide.pdf](quickguide.pdf). More detail: [user manual](usermanual.md). Every card, setting and screen: [full manual](usermanual-full.md).

*The callsigns, networks and people in the pictures are made up.*

## Fresh flash

For a new board, another firmware, or a black screen. This **erases all settings**. Firmware on it already? Go to First start.

1. **Open the web flasher** in Chrome or Edge on a computer: [javastraat.github.io/esp32_mmdvm_hotspot](https://javastraat.github.io/esp32_mmdvm_hotspot/). **Choose your device.**
2. **Unplug the USB cable. Hold BOOT** (on the 1.9" TFT hotspot: push the knob), plug it in, let go. The screen may stay dark.
3. **Click Connect and install**, pick the serial port and keep **Erase device** ticked. Do not unplug it until it is ready.
4. **Choose your Wi-Fi** when the installer asks, then click **Visit Device**. No question? Use First start below.
5. **LilyGO T-Display-S3 or an ESP32-S3 devkit:** choose your board under Menu > Settings > Modem Settings > Board preset, and save.

Later updates need no cable: see "Update the firmware" below. They keep your settings.

## First start

1. **Switch it on.** Is it on your Wi-Fi already? Go to step 3. If not, join the Wi-Fi **MMDVM-Setup** with your phone, password **mmdvm1234**.
2. **Open `http://192.168.4.1`** if the page does not open by itself. If it asks for a login: **admin** / **pi-star**.
3. **Follow the Setup Wizard:** your home Wi-Fi, callsign and DMR ID, your radio, where you want to talk, and the frequency. For BrandMeister also the hotspot password from BrandMeister SelfCare. Then **Save & Reboot**.
4. **Set your radio** to the same frequency and colour code. On a hotspot with one frequency use **time slot 2**.
5. **Talk.** The hotspot shows **RX** while it hears your radio. The web page is now at `http://esp32-mmdvm.local`, or at the IP address on the Status page of the screen.

<table>
<tr>
<td align="center" valign="top" width="25%"><img src="images/manual/boot-default.png" width="200" alt="Start-up"><br><sub>Start-up</sub></td>
<td align="center" valign="top" width="25%"><img src="images/manual/phone-join.png" width="200" alt="Set up with phone: scan to join"><br><sub>Set up with phone: scan to join</sub></td>
<td align="center" valign="top" width="25%"><img src="images/manual/radio-setup-simplex.png" width="200" alt="Radio setup: what to set in your radio"><br><sub>Radio setup: what to set in your radio</sub></td>
<td align="center" valign="top" width="25%"><img src="images/manual/web-qr.png" width="200" alt="Web page: scan to open"><br><sub>Web page: scan to open</sub></td>
</tr>
</table>

## Knob and buttons

| Colour screen (TFT) | On the pages | In the menu |
|---|---|---|
| **Turn** (or button 2) | next page | choose |
| **Push** (or button 1) | brightness: full, mid, dim, off | open or change it |
| **Hold 1 second** | open the menu | one page back |

| OLED boards, one button | What it does |
|---|---|
| **Press** | brightness: full, mid, dim, off |
| **Hold 1 to 4 seconds** | send your callsign in Morse (CW ID) |
| **Hold 5 seconds** | set up with phone: the setup Wi-Fi with a QR code |

**All boards:** 3 presses during the start-up logo, then 3 again to confirm, **clear all settings**.

## The pages (turn the knob)

<table>
<tr>
<td align="center" valign="top" width="25%"><img src="images/manual/page-call-zoom.png" width="200" alt="Main: the call, or the last one heard"><br><sub>Main: the call, or the last one heard</sub></td>
<td align="center" valign="top" width="25%"><img src="images/manual/page-recent.png" width="200" alt="Recent calls"><br><sub>Recent calls</sub></td>
<td align="center" valign="top" width="25%"><img src="images/manual/page-today.png" width="200" alt="Today"><br><sub>Today</sub></td>
<td align="center" valign="top" width="25%"><img src="images/manual/page-status.png" width="200" alt="Status, with the IP address"><br><sub>Status, with the IP address</sub></td>
</tr>
</table>

## The top bar

| Top bar | Meaning |
|---|---|
| <img src="images/manual/bar-idle.png" width="240" alt="IDLE"> | Ready, nobody is talking |
| <img src="images/manual/bar-tx.png" width="240" alt="TX"> | A call from the network, sent to your radio |
| <img src="images/manual/bar-rx.png" width="240" alt="RX"> | The hotspot hears your radio |
| <img src="images/manual/bar-offline.png" width="240" alt="OFFLINE"> | Not logged in to the DMR network, or no YSF reflector linked |
| <img src="images/manual/bar-starting.png" width="240" alt="STARTING"> | The modem is starting, normal just after switching on |
| <img src="images/manual/bar-no-modem.png" width="240" alt="NO MODEM"> | The modem does not answer |

The icons on the right: modem, data to and from the network (green up, red down), Wi-Fi, battery. An envelope means unread UniversalMesh messages: orange, blue for Home, red for a 112.

## The menu (hold the knob)

<table>
<tr>
<td align="center" valign="top" width="25%"><img src="images/manual/menu-talkgroups.png" width="200" alt="Talkgroups, or the reflectors of the mode"><br><sub>Talkgroups, or the reflectors of the mode</sub></td>
<td align="center" valign="top" width="25%"><img src="images/manual/menu-mode.png" width="200" alt="Mode: DMR, YSF, D-Star, M17, P25, NXDN, cross modes"><br><sub>Mode: DMR, YSF, D-Star, M17, P25, NXDN, cross modes</sub></td>
<td align="center" valign="top" width="25%"><img src="images/manual/menu-radio.png" width="200" alt="Radio: frequency, power, Calibrate, TX level"><br><sub>Radio: frequency, power, Calibrate, TX level</sub></td>
<td align="center" valign="top" width="25%"><img src="images/manual/menu-network.png" width="200" alt="Network: Wi-Fi, phone setup, web page"><br><sub>Network: Wi-Fi, phone setup, web page</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="25%"><img src="images/manual/menu-settings.png" width="200" alt="Settings: brightness, screen, boot logo, power, battery"><br><sub>Settings: brightness, screen, boot logo, power, battery</sub></td>
<td align="center" valign="top" width="25%"><img src="images/manual/menu-system.png" width="200" alt="System: info, firmware update, snapshots, restart"><br><sub>System: info, firmware update, snapshots, restart</sub></td>
<td align="center" valign="top" width="25%"><img src="images/manual/menu-universalmesh.png" width="200" alt="UniversalMesh, when it is on: messages"><br><sub>UniversalMesh, when it is on: messages</sub></td>
<td align="center" valign="top" width="25%"><img src="images/manual/menu-simple.png" width="200" alt="Rather a list? Settings > Menu style"><br><sub>Rather a list? Settings > Menu style</sub></td>
</tr>
</table>

The menu only shows what works in the active mode. The last choice is always **Back**.

## How do I...?

| I want to... | On the TFT (hold for the menu) | On the web page |
|---|---|---|
| **Link a DMR talkgroup** | Talkgroups > DMR talkgroups | Menu > Modes > DMR Mode |
| **Link the talkgroup I just heard** | Talkgroups > Link TG | |
| **Choose a reflector** (YSF, D-Star, M17, P25, NXDN) | the first item of the menu | Menu > Modes > the page of the mode |
| **Change the mode** | Mode | Home, Modes card |
| **Add a Wi-Fi network** | Network > Wi-Fi networks > Search for networks | Menu > Network > WiFi Config |
| **Use it on the road** with my phone's hotspot | Network > Set up with phone | |
| **Update the firmware** | System > Firmware update | Menu > System > Firmware |
| **Change the frequency** | Radio > Frequency: push, turn, Apply twice | Menu > Settings > Modem Settings |
| **Save this setup, or load one** | System > Snapshots | Menu > System > Backup/Restore |
| **Switch DAPNET, Telegram, MQTT** on or off | Network > Services | Menu > Messaging |
| **Send a page** (POCSAG) | Mode > POCSAG: on, then Pager > Send page | Menu > Modes > POCSAG Mode |
| **Send a mesh message** | UniversalMesh > Send Ch 1 or Send Home | Menu > Network > UniversalMesh |
| **Choose the mesh coordinator** | UniversalMesh > Coordinator | Menu > Network > UniversalMesh |
| **Switch it off** (battery) | System > Switch off, push twice; a push starts it | |
| **Hear when somebody is on the air** | Watch list: push a caller | the star next to a call, or Menu > Messaging > Watch List |
| **Have it dark and quiet at night** | Settings > Quiet hours | Menu > Settings > Hotspot Config |
| **Read the caller from a distance** | Settings > Call screen: big text | |

<table>
<tr>
<td align="center" valign="top" width="25%"><img src="images/manual/dmrtg-list.png" width="200" alt="Talkgroups: push to link"><br><sub>Talkgroups: push to link</sub></td>
<td align="center" valign="top" width="25%"><img src="images/manual/mode-dmr.png" width="200" alt="Mode: green is the active one"><br><sub>Mode: green is the active one</sub></td>
<td align="center" valign="top" width="25%"><img src="images/manual/wifi-search.png" width="200" alt="Wi-Fi: push to join"><br><sub>Wi-Fi: push to join</sub></td>
<td align="center" valign="top" width="25%"><img src="images/manual/page-call-big.png" width="200" alt="Call screen: big text"><br><sub>Call screen: big text</sub></td>
</tr>
</table>

## Something is wrong?

| Problem | Try this |
|---|---|
| **OFFLINE** | Check the internet and Wi-Fi. In YSF, link a reflector. |
| **WRONG PASSWORD** | Menu > Modes > DMR Mode: type the hotspot password from BrandMeister SelfCare again. |
| **NO MODEM** | Restart it. Still there: check the Board preset under Menu > Settings > Modem Settings. |
| **My radio decodes the hotspot badly** | Radio > TX level: 128 is normal. Change it one step at a time and listen. |
| **The hotspot does not hear my radio** | Compare frequency, colour code and time slot with Radio > Radio setup. Then use Radio > Calibrate (DMR). |
| **My Wi-Fi does not work** | Wait a few minutes: MMDVM-Setup comes back, so you can correct the password. Or use Set up with phone. |
| **Black screen after flashing** | The firmware for another board is on it. Do a Fresh flash and choose the right device. |
| **No serial port in the web flasher** | Try another USB cable (a data cable), and hold BOOT while you plug it in. |
| **I forgot the web password** | Clear all settings (3 presses at start-up) and set it up again. |

*For licensed radio amateurs, not for commercial use. 73 from PD2EMC and PD8JO.*
