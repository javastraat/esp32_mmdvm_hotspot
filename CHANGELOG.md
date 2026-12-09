# Changelog

Notable changes to the ESP32 MMDVM Hotspot firmware. Versions are dated `YYYYMMDD_ESP32` (stable)
or `YYYYMMDD_ESP32_BETA` (beta) - see [`version.txt`](version.txt) / [`version_beta.txt`](version_beta.txt)
for what's actually running, and the Firmware page for an update check.

## 2026-12-09

- **New "Live View" web page** (nav link next to Home): the TFT caller screen - world map,
  dashed great-circle arc to the caller's country, caller info panel - redrawn in the browser
  from the same data `/api/dmr-activity` already carries, instead of mirroring the TFT/OLED
  framebuffer. Sharper than a bitmap mirror at any screen size, and it brings the map to
  OLED-only boards for the first time (they have no map on-device today).
  - World map is now a generated SVG outline (`tools/make_worldmap.py` + Natural Earth data),
    not the TFT's small fixed-resolution 1-bit bitmap - crisp at any zoom level. Country borders
    added too, web-only (the TFT's screen is too small for the extra detail to read).
  - Auto-zoom: when the hotspot and caller are close together (<14 degrees apart, roughly
    1500 km), the view zooms to fit both instead of showing two dots side by side on a
    whole-world map; farther-apart calls still show the full arc.
  - Approximate great-circle distance shown next to the talkgroup/mode line (country-centroid
    based, not the caller's actual city - no city database or geocoding lookup involved).
  - Recent Callers sidebar (last 6), a full-width current/last-heard caller strip, and a
    fullscreen button (hides the nav bar, keeps the footer, fits without scrolling).
  - `getDmrActivityJson()` extended with `slot`/`state`/caller `lat`/`lon` and top-level
    `ownLat`/`ownLon` - additive fields, the existing Recent Activity widget is unaffected.
  - The country name -> lat/lon lookup used by the TFT's call screen moved out of its
    `BOARD_HAS_TFT`-gated code into `src/system/system_worldmap.cpp`, so it's usable from the
    (always-compiled) web handler too.

## 2026-12-08

- **DMR Net->RF audio drops ("no voice every few seconds") - diagnosed and fixed**: several things found
  while chasing a live report of recurring audio gaps on ETH-Elite, in order found:
  - `dmrModemTxSpace()` (the GET_STATUS poll added by PR #5's flow control): its reply buffer was only 32
    bytes, smaller than a full DMR data frame (37 bytes), so a real RF frame landing inside the 30 ms poll
    window got truncated and silently discarded instead of being handed to `handleRfFrame()`. Fixed: buffer
    grown to 40 bytes, DMR_DATA frames seen during the poll are now dispatched properly instead of dropped.
  - The POCSAG-active reset of `modemRxPtr` had no RF-activity guard (could wipe a frame mid-reception);
    gated on `!dmrRfRxActive && !rfCallBusy()`.
  - `DMR_TX_FLOW_CONTROL` temporarily set to `0` (legacy fixed-55ms TX pacing) while narrowing down the
    cause - **still 0**, see todo.md "DMR Net->RF audio pacing" for the plan to re-enable it now that the
    real causes below are fixed.
  - The actual Net->RF TX ring buffer (`enqueueTxFrame`/the `enqueue` lambda in `processDMRDPacket()`) had
    **zero logging on a full-buffer drop** - `addLogMessage()` now reports `"[DMR] Net->RF TX buffer full -
    dropped N frame(s)"` (throttled to 1/sec) instead of silently discarding.
  - Added real-loss visibility: the Homebrew/DMRD packet's sequence number (`packet[4]`) was parsed but
    never checked. Now tracked per ongoing transmission and logged as `"[DMR] Net RX sequence gap: expected
    X, got Y"` when the network actually drops/reorders a packet - capped to gaps <= 20 so a legitimate
    stream restart (seq resets near 0, e.g. a quick re-key) isn't misreported as 100+ lost packets.
  - **Root cause, confirmed on air**: almost all of the loss was (a) WiFi power-save (`WIFI_PS_MIN_MODEM`,
    the "balanced" power profile default) delaying/dropping inbound UDP frames, and (b) NVS settings memory
    completely full so the Power Profile change itself silently failed to save (`[Settings] ERROR: could
    not save pwr_mode (NVS full?)`, see the NVS entry below). Neither the TX buffer nor the status-poll bugs
    above were the dominant cause on this device, but both were real bugs worth fixing regardless.
  - Power Profile default changed from "balanced" to **"performance"** (no Wi-Fi power-save) for new/erased
    devices - this is now the one that should be used on a hotspot that's actually relaying live audio.
- **NVS (settings memory) grown 20 KB -> 84 KB** on all four board partition tables (`ethelite_16MB`,
  `tft_16MB`, `s3_oled_16MB`, `s3_oled_8MB`), taking the extra space from spiffs (16 MB boards: spiffs
  shrinks by 64 KB; 8 MB board: same). This is the same 20 KB NVS flagged as a risk back on 2026-12-04/05
  (todo.md "0e. Settings memory (NVS) full") - it has now actually been seen full in the field on a
  production ETH-Elite unit (settings writes failing silently, incl. the Power Profile change above).
  Needs a full erase + reflash per device (same as the app/spiffs partition change earlier today) -
  settings are wiped, reconfigure WiFi/DMR ID/callsign etc. afterwards.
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
