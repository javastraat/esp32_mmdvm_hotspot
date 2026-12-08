# Changelog

Notable changes to the ESP32 MMDVM Hotspot firmware. Versions are dated `YYYYMMDD_ESP32` (stable)
or `YYYYMMDD_ESP32_BETA` (beta) - see [`version.txt`](version.txt) / [`version_beta.txt`](version_beta.txt)
for what's actually running, and the Firmware page for an update check.

## 2026-12-08

- Web menu: **Modes** now lists the working modes first (DMR, YSF, POCSAG), then a separator and
  D-Star / P25 / NXDN grayed out with "(soon)". Their pages stay reachable.

- **New flash layout - one full USB install needed**: the 16 MB boards (ETH-Elite, S3 OLED,
  T-Display-S3, commercial 1.9" TFT) now share one layout:
  app0/app1 6 MB each, LittleFS ~3.9 MB. The 3 MB slots were getting tight (firmware ~2.7 MB);
  the TFT boards no longer mirror the seller's factory layout. Every board (including the 8 MB
  S3 OLED / Ulanzi and the T-Watch) also gets a 64 KB `coredump` partition at the end of flash, so
  crash dumps can be read after a panic; LittleFS shrank by 64 KB on those to make room (8 MB: 1.875 MB,
  T-Watch: 128 KB). OTA cannot resize partitions: everybody needs one full install from the web
  flasher (settings are erased); updates over the air work as usual afterwards. The web flasher now
  says so. `board_upload.maximum_size` of the `s3-oled-16mb` envs raised to 6 MB.
- **Multi-mode core and YSF (System Fusion)** (PR #12, fernandofatech): one voice mode - DMR or
  YSF - active at a time, switched without a reboot. Full YSF reflector protocol (YSFP/YSFD/YSFU)
  with relink, the public reflector list (search, favourites, country grouping), late-entry
  callsigns, a radioid.net name lookup. DMR parks itself (RPTCL, standby) while YSF is active and
  reconnects at once when switched back. D-Star, P25 and NXDN stay as placeholders.
- **Wi-Fi scan fix** (PR #11, fernandofatech): scanning for networks while not connected no longer
  gets aborted by the hotspot's own reconnect attempts.
- **Disconnect talkgroups (4000), one at a time** (PR #10, fernandofatech): a button that sends the
  4000 key-up itself, for radios with no 4000 contact (one-channel/simplex setups). Optional "one
  talkgroup at a time" mode drops the old TG automatically when the radio calls a new one.
- **DMR Net->RF flow control** (PR #5, fernandofatech): paced against the modem's own queue space
  instead of a fixed timer, so a long network call stays clean instead of running the modem's
  buffer dry.
- **Modem reset by its RESET pin at every start** (PR #9, fernandofatech): a more reliable modem
  init than relying on the STM32's own power-up state.
- Web Modes card and the TFT Mode screen: D-Star/P25/NXDN now show a dim "not implemented yet"
  badge instead of reading like any other disabled-but-real mode.
- Web login: replaced the browser's native HTTP Basic Auth popup with our own styled login page and
  a session cookie - also adds a proper "log out", which Basic Auth never had.
- OLED/TFT boards: the Services card now shows "TFT" instead of a meaningless "OLED: disabled" on
  boards that never had an OLED to begin with.
- Commercial 1.9" TFT hotspot: moved to its own dedicated board profile and build
  (`board_tft_commercial.h`, `tft-commercial`) - correct knob, modem and screen pins out of the box,
  no longer sharing a profile with the bare LilyGO T-Display-S3. README/HARDWARE.md updated:
  "fully supported", not an early test.
- The manufacturer note moved out of the main README into its own `MANUFACTURER-NOTE.md`, linked at
  the top - full story stays one click away without greeting every new reader with it first.

## 2026-12-07

- **TFT menu**: grew from a 3-item placeholder (System / Send CW ID / About) into a real menu -
  Radio setup, Wi-Fi networks (search, on-screen keyboard, join, save to a slot), Web page (QR
  code), Power profiles (performance/balanced/saver), Firmware update (check/install/reboot from
  the knob), Brightness and Rotate 180 moved in, Disconnect talkgroups, a Today page (calls,
  airtime, busiest talkgroups) and a Recent Calls screen. Long-press toggles the menu from
  anywhere; a scrollbar appeared once it grew past 5 rows.
- **ESP32-S3 DevKit + MMDVM board** support added (OLED, no Ethernet/SD) - a bare devkit wired to a
  separate MMDVM modem board, for builders without an ETH-Elite. 16 MB and 8 MB flash variants, each
  with their own OTA file (confirmed the two flash sizes are not byte-compatible over OTA).
- **TFT colour boot logo pack**, auto-discovering gallery, ZIP install from the web page. Fixed a
  pre-existing bug where the bootlogo ZIP download silently truncated anything over 512 KB.
- Setup wizard: everything a brand-new hotspot needs on one page. Web flasher: Improv Wi-Fi
  provisioning over USB serial (no more default Wi-Fi credentials baked into the firmware).
- Time settings actually used (time zone dropdown had no effect before). Fixed a connection-lost
  false alarm during long transmissions. TGIF added to the known server list.

## 2026-12-06 and earlier

- DMR Net->RF flow control via the modem's `GET_STATUS` queue space (`DMR_TX_FLOW_CONTROL`).
- TX level fixed to the saved setting (default 128) instead of a hardcoded 0xFF - radios had been
  decoding the hotspot's audio badly.
- TFT knob support (commercial board: encoder A=GPIO2, B=GPIO1), one input event channel shared by
  buttons, the encoder and the web "Control" buttons.
- Web flasher went live: pick ETH-Elite or a TFT board, install straight from the browser (Chrome/
  Edge, ESP Web Tools). USB flashing guide for the commercial 1.9" TFT hotspot.
- Board profile system introduced: ETH-Elite, then LilyGO T-Display-S3, as the first two profiles
  sharing one codebase.

---

*This file starts from 2026-12-06. Earlier history is in `git log`.*
