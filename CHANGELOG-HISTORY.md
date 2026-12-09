# History: before the break (2025-11-24 to 2026-04-02)

This covers the project's first life - from the very first commit to the last one before an
8-month dormant stretch (2026-04-03 to 2026-12-02, zero commits). `CHANGELOG.md` picks up again
at 2026-12-03, when the project was restructured, had its non-commercial terms made explicit
project-wide, and the GPL-derived DMR Talker Alias/POCSAG code was rewritten from the ETSI/ITU
standards themselves.

This file is a coarser reconstruction than `CHANGELOG.md`: this era's commit messages are short
and informal ("fixes", "wip", "save") rather than the detailed ones since 2026-12-03, so what
follows is grouped by month and limited to the real milestones, not a day-by-day account. Several
things present in this era were **not yet there at all** and are purely 2026-12-03-onward
additions: multi-mode voice (YSF/D-Star/P25/NXDN), XLX reflectors, the TFT boards and their knob
menu, the web flasher, Improv Wi-Fi provisioning, and the board-profile architecture. This era's
own hardware scope was simpler: one ESP32 board family (LilyGO T-ETH-Elite-style) with an OLED,
talking to an MMDVM modem over serial, DMR + POCSAG only.

## 2025-11 (first commit 2025-11-24)

The very first version: a web-configured ESP32 DMR/POCSAG hotspot, found and fixed as it was being
built -
- Basic web UI (status/config/admin pages), Wi-Fi setup with up to 5 saved network presets,
  dark/light mode, a settable web username/password.
- OTA update plumbing (and several rounds of "fixed ota again"), a factory-install app, beta vs.
  stable update channels with version checks.
- `config.h` introduced as the central settings header; the ETH-Elite-style board
  (`LILYGO_T_ETH_ELITE_ESP32S3`) added as a build target.

## 2025-12

The month the hotspot actually became a hotspot -
- **First real MMDVM modem RX/TX** ("we got rx/tx :) 1st steps", 2025-12-12), after bringing up
  modem activation, firmware version reads and frequency/colour-code commands; TX buffer-overflow
  and logging fixes followed quickly once real traffic was flowing.
- **OLED display added**: boot logo, DMR info/status screens, screen-off timer, a physical button
  to toggle the display.
- **SD card support** (LilyGO ETH-Elite), with an early database-on-SD-card experiment.
- DMR user lookups added (radioid.net), **BrandMeister** (`api.brandmeister.network`) set as the
  default server.
- Swagger-documented, JSON-based API endpoints (previously plain HTML), an early Node-RED
  dashboard example, and first **MQTT** support.

## 2026-01

Turned into a real appliance: flashable, backed by a proper database, with an admin area that
could actually be navigated -
- **Web-based firmware flasher** for both the ESP32 and the MMDVM modem itself (flash either from
  the browser).
- **DMR user database on SD card** (CSV then SQLite, from the companion `dmr-database` project),
  with a local lookup before falling back to a radioid.net query.
- Admin pages reorganized into submenus (backup, files, firmware), a settings
  export/import/backup system (download/upload all configs as a ZIP), an app-switcher UI for the
  OTA A/B partitions, and NVS-stored version info.
- Board definition + partition CSV for an 8 MB app partition.
- A brief SharkRF "IP connector" server experiment - shelved ("removed sharkrf maybe later add it
  back").

## 2026-02 (quiet month, ~40 commits - but an architectural turning point)

- A short hardening pass: fixed `String` memory fragmentation, a missing watchdog timer, and a
  buffer-overflow vulnerability in MMDVM serial processing.
- **"full redo to rtos"**: the firmware was rewritten onto FreeRTOS tasks - the architecture the
  project still uses (MMDVM/POCSAG on one core, SD/web/services on the other).
- `config.h.example` + `.gitignore` added, separating real credentials from the repo.

## 2026-03 (the busiest month, ~440 commits)

- **DAPNET/HamPager paging** added, and POCSAG messages could be forwarded to Telegram with a RIC
  filter; Services menu reorganized (POCSAG/DAPNET/HamPager split out).
- **Bootlogo system**: a custom boot image stored on SPIFFS (`bootlogo.bin`), installable as a ZIP
  package from the admin page.
- Backup/admin pages split further (backup, files, LittleFS, "extra"), a file browser with
  directory delete support, full settings backup/restore as a ZIP.
- OLED: dimmable brightness, a button to cycle brightness, long-press to queue a CW ID.
- **ESP-NOW relay introduced**: a sender/receiver/relay architecture for forwarding BrandMeister
  DMR frames and the POCSAG queue over ESP-NOW, plus a discovery mechanism and a standalone
  sniffer test sketch - the root of the ESP-NOW relay feature still in the project today.
- **A large side-quest**: ESP-NOW pager-receiver firmware for companion wearables - M5Stack
  devices, a LilyGO T-Watch, and the Ulanzi TC001 LED-matrix clock. Watchfaces, screensavers,
  GIF/JPEG icon rendering, battery/RTC, Wi-Fi, OTA, and MQTT + Home Assistant discovery were all
  built out for these before the Ulanzi firmware was **moved to its own repository** (2026-03-20)
  - the ancestor of today's `test-sketches/ulanzi-espnow/`.
- A memory-hygiene pass: `html.reserve(N)` added to all 28 web page files.

## Late 2026-03 to 2026-04-02 (last commit before the break)

- **UniversalMesh** (Apache-2.0 mesh-networking library) integrated as a node, with heartbeat and
  announce handling tuned over several commits - still credited in `THIRD_PARTY_NOTICES.md` today.
- Final commit: "heartbest to 120sec" (2026-04-02) - then nothing until 2026-12-03.

---

*See `CHANGELOG.md` for 2026-12-03 onward. Full commit-by-commit detail for this era is in
`git log` between `2025-11-24` and `2026-04-02`.*
