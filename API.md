
# API Reference

All endpoints are served from the ESP32 webserver. Most return JSON unless otherwise noted.

## Bootlogos

### POST `/api/bootlogos/install?target=littlefs|sdcard`
- **Description:** Downloads and extracts the official bootlogos ZIP to `/bootlogos` on the selected storage.
- **Request:** No body. Query param `target` must be `littlefs` or `sdcard`.
- **Response:** `{ "status": "started" }` or error/status JSON.
- **Example:**
	```
	POST /api/bootlogos/install?target=littlefs
	```
- **Returns:** Starts install in background. Progress/status via `/api/bootlogos/status`.

### GET `/api/bootlogos/status`
- **Description:** Returns current install status.
- **Response:**
	```json
	{
		"active": true,
		"progress": 42,
		"files": 12,
		"status": "Extracting..."
	}
	```

## Boot Screen Maker

### POST `/api/bootlogo-maker?name=<name>`
- **Description:** Upload a boot logo made in the browser (System Extras > Boot Screen Maker). TFT boards: a
  `TL01` colour logo (header `TL01`, width and height little-endian, then runs of `[count 1..255][lo][hi]` RGB565),
  at most 120,000 bytes, saved as `/bootlogo_tft.bin` and shown for 3 s at once. OLED boards: a 128x64 1-bit logo
  (1024 bytes), saved as `/bootlogo.bin`, shown at the next boot.
- **Request:** Multipart file upload. Optional query param `name` (lower case letters, digits, `-` and `_`): the
  logo is also kept as `/bootlogos_tft/bootlogo_tft_<name>.bin` (OLED: `/bootlogos/bootlogo_<name>.bin`); the same
  name replaces that copy. Skipped when the flash is nearly full (the logo itself is still saved).
- **Response:** Plain text: `OK: saved, shown now for 3 seconds and at every boot` (TFT) or
  `OK: saved, shown at the next boot` (OLED), plus where the copy was kept or why it was skipped.
  `ERROR: <reason>` (400) when the file is not a valid logo or too large; it is checked while it arrives, and the
  old logo stays until a complete, valid file is in.

### POST `/api/bootlogo-maker/reset`
- **Description:** Back to the default boot screen (removes the custom logo).
- **Response:** Plain text: `OK: default boot screen restored`

## UniversalMesh Messages

Channel 1 chat and 112 emergency messages. The inbox keeps the last 20 messages and is kept across a reboot.

### GET `/api/mesh/coordinators`
- **Description:** The coordinators this hotspot hears, and which one it uses. The hotspot also asks who is there, at
  most every 20 seconds, so a second call has the newest list.
- **Response:**
	```json
	{
		"on": true, "choice": "20:6E:F1:00:00:01", "name": "Wijk-Demo",
		"list": [ { "mac": "20:6E:F1:00:00:01", "name": "Wijk-Demo", "rssi": -52, "age": 14, "used": true } ]
	}
	```
	`choice`: the chosen one, `""` = automatic, `name`: its name. `rssi`: 0 when unknown. `age`: seconds since it was
	heard. `used`: the hotspot uses this one now.

### POST `/api/mesh/coordinator`
- **Description:** Which coordinator to use. Applies at once and is kept across a reboot.
- **Request:** Form param: `mac`, the MAC address of a coordinator, or `auto`.
- **Response:** Plain text; HTTP 400 with `ERROR: not a valid address` for anything else.

### GET `/api/mesh/home`
- **Description:** The Home channel (encrypted). The key is never given.
- **Response:** `{ "on": true, "name": "Demo home", "salt": "", "heard": 5, "ago": 9 }`. `on`: set and in use. `heard`:
  messages and sensor readings received on it since it was set or since the start, `ago`: seconds since the last one.

### POST `/api/mesh/home`
- **Description:** Set or remove the Home channel. Applies at once and is kept across a reboot.
- **Request:** Form params: `name` (at most 23 bytes, empty = remove the channel), `salt` (at most 31), `key` (16 to 32, empty =
  keep the saved one). The same as on the coordinator.
- **Response:** Plain text; HTTP 400 with `ERROR: <reason>` when something is not right.

### GET `/api/mesh/inbox?read=1`
- **Description:** The inbox, newest first. With `read=1` the listed messages count as read (the web page does
  this while it is open).
- **Response:**
	```json
	{
		"on": true,
		"unread": 1,
		"msgs": [
			{ "id": 7, "k": 2771034618, "ago": 42, "t": 1766591405, "from": "BC:E8:4C", "wijk": "Wijk-3",
			  "ch": "112", "e": true, "out": false, "old": false, "all": false, "new": true, "text": "test alert" }
		]
	}
	```
	`id`: number in the inbox (renumbered after a delete). `k`: key of the message (from its text and time), sent
	back with a delete. `ago`: seconds since it came in (0 for a message from before the reboot). `t`: Unix time,
	0 when the clock was not set. `from` / `wijk`: the sender's short MAC and its Wijk (name when known). `ch`:
	`"1"`, `"Home"`, `"112"` or a channel slot. `e`: 112. `out`: sent by this hotspot (`all`: to all Wijks). `old`: from
	before the last reboot. `new`: not read yet. `on` is `false` while UniversalMesh is off.

### POST `/api/mesh/send`
- **Description:** Send a message into the mesh. Waits for the result (normally ~10 ms, at most 1.5 s).
- **Request:** Form params: `ch` (`1`, `home` or `112`), `to` (`own` or `all`, Ch 1 only; a 112 always goes to every
  Wijk, a Home message to the own one), `text`.
- **Response:** Plain text: `OK: sent`, `OK: sent on the Home channel, to your own Wijk`, `OK: 112 sent to all Wijks`, `OK: queued (the mesh is busy)`, or
  `ERROR: <reason>` (400 / 500), for example when the same 112 was sent less than a minute ago.

### POST `/api/mesh/inbox/delete`
- **Description:** Delete one message.
- **Request:** Form params: `id` and `k` of the message, as `/api/mesh/inbox` gave them. Deleted only when both
  still match, so a page that has not reloaded since a delete elsewhere cannot delete a different message.
- **Response:** Plain text: `OK`, or `ERROR: that message is no longer in the inbox` (409).

### POST `/api/mesh/inbox/clear`
- **Description:** Delete all messages.
- **Response:** Plain text: `OK`

### POST `/api/mesh/ch1-notice`
- **Description:** Show Channel 1 or Home messages on the hotspot's screen or not (a 112 always shows). Applies at once.
- **Request:** Form params: `on` (`1` or `0`), `ch` (`home` for Home messages, else Channel 1).
- **Response:** Plain text with the new state.

### POST `/api/save-telegram-112`
- **Description:** Forward received 112 messages to Telegram (when Telegram is on). Applies at once.
- **Request:** Form param: `on` (`1` or `0`).
- **Response:** Plain text with the new state.

### GET `/api/quiet-hours`
- **Description:** The quiet hours.
- **Response:** JSON: `on`, `from` and `to` (`hh:mm`, local time), `now` (is it quiet at this moment) and `clock` (is the
  clock set; without it, it is never quiet).

### POST `/api/quiet-hours`
- **Description:** Change the quiet hours. Applies at once.
- **Request:** Form params: `on` (`1` or `0`), `from` and `to` (`hh:mm`, not the same).
- **Response:** Plain text; 400 with the reason when a time is wrong.

### GET `/api/watchlist`
- **Description:** The watch list: callsigns, talkgroups and reflectors to get a message about.
- **Response:** JSON: `max` (20), `telegram` (is Telegram on), `pager` (`0` ready, `1` POCSAG is off, `2` no pager number), `dmr` (texts to the own radio: `0` ready, `1` not in DMR mode, `2` no callsign or DMR ID) and `items`: `t` (the entry), `w` (where the message goes, bits:
  `1` screen, `2` Telegram, `4` pager, `8` DMR text), `ago` (seconds since it was last heard, `-1` = not since
  the start), `who` and `where` (that call).

### POST `/api/watchlist-add`
- **Description:** Add an entry. One that is there already does not change.
- **Request:** Form param: `text`: a callsign (`N0CALL`), a talkgroup (`91` or `TG 91`) or a reflector (`REF001 C`).
- **Response:** Plain text; 400 with the reason when it cannot be added.

### POST `/api/watchlist-set`
- **Description:** Change where the message of an entry goes.
- **Request:** Form params: `text` (the entry as `/api/watchlist` gave it), `ways` (the bits of `w`).
- **Response:** Plain text; 400 when it is not on the list.

### POST `/api/watchlist-del`
- **Description:** Remove an entry.
- **Request:** Form param: `text`, as above.
- **Response:** Plain text; 400 when it is not on the list.

### GET `/api/nets`
- **Description:** The net reminder: nets to get a message about before they start.
- **Response:** JSON: `max` (10), `telegram` (is Telegram on), `pager` and `dmr` (as in `/api/watchlist`), `clock` (is the clock set; without it there are no reminders),
  `day` and `time` (now, local time) and `items`: `id`, `day` (`0` every day, `1`-`7` Monday-Sunday), `time` (`hh:mm`),
  `before` (minutes), `w` (where the message goes, bits as in `/api/watchlist`), `in` (minutes until
  it starts, `-1` = no clock), `where` and `name`.

### POST `/api/nets-save`
- **Description:** Add a net, or change one.
- **Request:** Form params: `id` (`0` = a new one), `day`, `time`, `before` (0 to 60), `where` (`204`, `TG 204` or `REF001 C`) and `name`
  (`where` or `name` may be empty, not both).
- **Response:** Plain text; 400 with the reason when it cannot be saved.

### POST `/api/nets-set`
- **Description:** Change where the message of a net goes.
- **Request:** Form params: `id` (from `/api/nets`; new after a restart), `ways` (the bits of `w`).
- **Response:** Plain text; 400 when it is not on the list.

### POST `/api/nets-del`
- **Description:** Remove a net.
- **Request:** Form param: `id`, as above.
- **Response:** Plain text; 400 when it is not on the list.

### GET `/api/bands`
- **Description:** The band conditions (HF) and the solar data. Data: HAMQSL.com by N0NBH, warnings from NOAA.
- **Response:** JSON: `on`, `have` (is there data) and `why` (why there is no new data, empty = nothing to tell). With data also: `when` (time of the
  data, local time), `old` (more than 12 hours old), `noaa` (HAMQSL.com is down: only the numbers, from NOAA), `warn` (storm or radio blackout, empty =
  none), `day` (at the hotspot: `1` day, `0` night, `-1` unknown), `flux`, `a`, `k`, `spots` (`-1` = unknown), `xray`, `field`, `noise` and `bands`:
  for each band its name, by day and by night (`Good`, `Fair`, `Poor` or `-`), for example `["80m-40m","Poor","Good"]`.

### POST `/api/bands`
- **Description:** Switch the band conditions on or off. Applies at once.
- **Request:** Form param: `on` (`1` or `0`).
- **Response:** Plain text with the new state; 500 when it could not be saved.

### POST `/api/save-mqtt-112`
- **Description:** Publish received and sent 112 messages on MQTT topic `mmdvm/mesh/112`. Applies at once.
- **Request:** Form param: `on` (`1` or `0`).
- **Response:** Plain text with the new state.
- **MQTT payload:**
	```json
	{ "dir": "in", "from": "A1:40:21", "wijk": "Roof-East", "text": "...", "time": 1766586145, "by": "PD2EMC-99" }
	```

## Snapshots

### GET `/api/snapshots/list?storage=sd|flash`
- **Description:** List all saved configuration snapshots.
- **Response:**
	```json
	{
		"storage": "sd",
		"mounted": true,
		"totalKB": 4096,
		"freeKB": 2048,
		"files": [
			{ "name": "backup1", "size": 1234 }
		]
	}
	```

### POST `/api/snapshots/save?storage=sd|flash&name=<name>`
- **Description:** Save current config as a named snapshot.
- **Response:** Plain text: `Saved '<name>' (N bytes)`

### POST `/api/snapshots/load?storage=sd|flash&name=<name>`
- **Description:** Load and apply a named snapshot.
- **Response:** Plain text: `Loaded '<name>'`

## Admin & System

### GET `/api/status`
- **Description:** Returns full system status (station, WiFi, Ethernet, MMDVM, etc.).
- **Response:** JSON with all status cards' data.

### GET `/api/logs`
- **Description:** Returns recent log messages.
- **Response:** JSON array of log entries.

### POST `/api/logs/clear`
- **Description:** Clears the log buffer.
- **Response:** Plain text: `OK`

### POST `/api/factory-reset`
- **Description:** Erases all settings and reboots.
- **Response:** Plain text: `Factory reset complete. Rebooting...`

### POST `/api/restart-mmdvm`
- **Description:** Restarts all digital mode tasks.
- **Response:** Plain text: `MMDVM restarted: N mode(s) started`

### POST `/api/restart-mqtt`
- **Description:** Restarts MQTT service.
- **Response:** Plain text: `MQTT service restarted`

### POST `/api/restart-services`
- **Description:** Restarts all mode tasks and MQTT.
- **Response:** Plain text: `Services restarted: ...`

### POST `/api/mode-toggle`
- **Description:** Enable/disable a radio mode.
- **Request:** Form params: `mode` (dmr, dstar, ysf, p25, nxdn, pocsag, dapnet), `enable` (true/false)
- **Response:** Plain text: `dmr mode enabled. Reboot required for changes to take effect.`

### GET `/api/power-mode`
- **Description:** Current power profile.
- **Response:** JSON: `{"mode":"balanced","idle":true,"cpu_mhz":80}`

### POST `/api/power-mode?mode=performance|balanced|saver`
- **Description:** Set and save the power profile (CPU clock and Wi-Fi power save when idle).
- **Response:** JSON: `{"mode":"saver"}`; 400 for an unknown mode.

### GET `/api/battery-cal` (TFT boards)
- **Description:** Battery calibration status. The factor corrects the battery reading (ADC + divider tolerance) so a full battery reads 100 %.
- **Response:** JSON: `{"battery":true,"volts":4.150,"percent":100,"usb":false,"factor":1.0312,"lastRaw":4.025,"state":"idle|running|done|refused|usb","secondsLeft":0,"source":"none|by hand|learned|measured","auto":false}`. `auto` = the running measurement is the automatic one (after 3 h or more on USB).

### POST `/api/battery-cal` (TFT boards)
- **Description:** Calibrate the battery reading. Stored per unit in NVS namespace `hwcal`, kept by a factory reset.
- **Request:** Form param `action`:
  - `full` - the battery is full now and USB is unplugged: after 2 min settle + 1 min average, factor = 4.15 V / reading (accepted 0.97..1.06). State `usb` if USB is still in.
  - `measured` + `volts` (3.00..4.30) - a multimeter reading of the cell, on battery (DIY boards): factor = volts / reading (accepted 0.90..1.10). The automatic learning leaves it alone afterwards.
  - `reset` - back to 1.0 (no calibration).
- **Response:** Same JSON as GET; 400 for an unknown action or out-of-range volts.

### POST `/api/firmware-check`
- **Description:** Check GitHub now for the latest version and the size of this board's update file (runs in the background, a few seconds). The Firmware page and the TFT Firmware update screen show the result.
- **Response:** Plain text: `Firmware check started`

### POST `/api/reboot`
- **Description:** Reboots the device.
- **Response:** Plain text: `Rebooting...`

## DMR & Radio

### GET `/api/tx-level`
- **Description:** The global TX level (deviation, 128 = normal) and whether the running modem has it.
- **Response:** JSON, e.g. `{"level":128,"pending":false,"ack":true,"modem":true,"mode":"YSF","mode_level":120,"mode_own":true}`. `pending` = it still has to be sent (it waits for the end of a transmission), `ack` = the modem confirmed the last one sent since boot, `modem` = false when the modem does not answer, `mode_level` = the level the active mode uses, `mode_own` = that comes from the mode's own page, not from the global level.

### POST `/api/tx-level`
- **Description:** Saves the global TX level and sends it to the running modem between transmissions, no reboot.
- **Request:** Form param `level` (1-255).
- **Response:** The JSON above; 400 `ERROR: TX level must be 1-255`.

### GET `/api/modem-led`
- **Description:** What the service LED of the modem does, and whether the modem can be told.
- **Response:** JSON, e.g. `{"led":3,"pending":false,"ack":true,"modem":true,"supported":true}`. `led`: 0 = as the modem firmware was built, 1 = blinking, 2 = short blink every 20 s, 3 = always on, 4 = always off. `supported` = the modem firmware knows the command (1.6.2 and newer); `pending`, `ack` and `modem` as for `/api/tx-level`.

### POST `/api/modem-led`
- **Description:** Saves it and sends it to the running modem between transmissions, no reboot.
- **Request:** Form param `led` (0-4).
- **Response:** The JSON above; 400 for another number, 409 when the modem firmware does not know the command.

### POST `/api/m17-talk`
The web player's talk button (M17 mode, linked to a reflector): `s=<session>&d=<hex>[&e=1]`. `d` holds 1-25 Codec 2
3200 payloads of 16 bytes (32 hex characters, 40 ms each) encoded in the browser; `s` is one id per press of the
button, `e=1` when it is let go. The hotspot sends them to the reflector as the operator's own call (network only).
Answers `{"ok":true}`, or 409 `{"ok":false,"why":"mode|not linked|busy|no callsign"}`, 400 for bad data.
`/api/m17-status` also has `web_talk` (a talk stream is on) and `web_calls` (count).

### GET `/api/dmr-activity`
- **Description:** Returns current DMR call and last 15 calls.
- **Response:** JSON array.

### GET `/api/mode-status`
- **Description:** Returns enabled/connected status for all modes.
- **Response:** JSON array.

### GET `/api/service-status`
- **Description:** Returns enabled/connected status for all system services.
- **Response:** JSON array.

### GET `/api/today`
- **Description:** Today's DMR summary (local day, reset at midnight and on reboot).
- **Response:** JSON, e.g.
  `{"calls":47,"rf_calls":6,"air_sec":1325,"rf_air_sec":140,"longest_sec":96,"longest_callsign":"K1ABC","talkgroups":[{"tg":91,"calls":21},{"tg":3100,"calls":12}]}`
  (`rf_*` = calls from your own radio; talkgroups busiest first, up to 6).

### POST `/api/dmr-unlink`
- **Description:** Disconnect the dynamic talkgroups: the DMR task sends a call to 4000 to the master (private call on BrandMeister/TGIF/XLX, group call on FreeDMR/ADN/SystemX). Refused while the radio is transmitting or when not logged in (see the log).
- **Response:** Plain text: `Disconnect (4000) queued. ...` or `DMR mode is off`.

### GET `/api/dmr-favs`
- **Description:** Favourite talkgroups of the current DMR network. `net` is empty with an XLX reflector or over UniversalMesh; `total` counts all networks; `linked` = the linked talkgroup on TS2 (0 = none).
- **Response:** JSON, e.g. `{"net":"BrandMeister","total":3,"max":16,"linked":91,"items":[{"tg":91,"n":"World-wide"}]}`

### POST `/api/dmr-fav-add`
- **Request:** Form params `tg`, `name` (optional; on BrandMeister the name from the talkgroup list). An existing favourite gets the new name.
- **Response:** Plain text; 400 when refused (not a linkable talkgroup, list full, no network, not saved).

### POST `/api/dmr-fav-del`
- **Request:** Form param `tg`.

### POST `/api/dmr-link`
- **Description:** Link a talkgroup: the DMR task sends a short group call to it on TS2. Any linkable talkgroup, not only favourites.
- **Request:** Form param `tg` (1-16776415, not 9, 4000-4026 or 9990).
- **Response:** Plain text `Linking TG 91...`; 400 with the reason (DMR not active, not connected, radio transmitting).

### GET `/api/ysf2dmr-status`
C4FM > DMR cross mode: talkgroup, DMR network, radio / network active, counters, last note.

### POST `/api/ysf2dmr-tg`
- **Request:** Form param `tg` (1-16776415, not 4000 or 9990). Saved; linked at once when the mode is active.

### GET `/api/nxdn2dmr-status`
NXDN > DMR cross mode: DMR talkgroup, the NXDN group the radio hears it on (`radio_tg`), RAN, DMR network, radio / network active, counters (`bad_ran` = frames with another RAN), last note.

### POST `/api/nxdn2dmr-tg`
- **Request:** Form param `tg` (1-16776415, not 4000 or 9990). Saved; linked at once when the mode is active. Make it active: `POST /api/mode-select` with `mode=nxdn2dmr`.

### GET `/api/dmr2nxdn-status`
DMR > NXDN cross mode: reflector (`tg`, `host`), link state, the talkgroup the radio hears it on, your NXDN ID (`nxdn_id`, `nxdn_id_set`), RAN, radio / reflector active, current caller (`net_id`, `net_call`), counters, last note.

### POST `/api/dmr2nxdn-tg`
- **Request:** Form param `tg`: the DMR talkgroup the radio hears the reflector on (saved). The reflector itself: `/api/nxdn-link` (as the NXDN page).

### POST `/api/dmr2nxdn-id`
- **Request:** Form param `id`: your NXDN ID on the reflector, 1-65519 (empty or 0 = the default: the DMR ID when it fits, else 65519). Saved. Make it active: `POST /api/mode-select` with `mode=dmr2nxdn`.

### GET `/api/ysf2nxdn-status`
C4FM > NXDN cross mode: reflector (`tg`, `host`), link state, your NXDN ID (`nxdn_id`, set with `/api/dmr2nxdn-id`), RAN, radio / reflector active, current caller (`net_id`, `net_call`), counters (`not_dn` = radio frames not in DN), last note. The reflector: `/api/nxdn-link`. Make it active: `POST /api/mode-select` with `mode=ysf2nxdn`.

### GET `/api/nxdn2ysf-status`
NXDN > YSF cross mode: reflector, link state, the NXDN group the radio hears it on (`radio_tg`, `radio_tg_heard`), RAN, radio / reflector active, current caller, counters (`not_dn` = reflector frames not in DN, `bad_ran`), last note. The reflector: `/api/ysf-link`. Make it active: `POST /api/mode-select` with `mode=nxdn2ysf`.

### GET `/api/ysf2p25-status`
C4FM > P25 cross mode: reflector (`tg`, `host`), link state, your DMR ID (`dmr_id`), NAC, radio / reflector active, current caller (`net_id`, `net_call`), counters (`rf_ldus`, `net_ldus`, `not_vw` = radio frames not in VW, `fich_repairs`), last note. The reflector: `/api/p25-link`. Make it active: `POST /api/mode-select` with `mode=ysf2p25`.

### GET `/api/p252ysf-status`
P25 > YSF cross mode: reflector, link state, the P25 talkgroup the radio hears it on (`radio_tg`, `radio_tg_heard`), NAC, radio / reflector active, current caller, counters (`not_vw` = reflector frames not in VW, `bad_nac`, `encrypted`), last note. The reflector: `/api/ysf-link`. Make it active: `POST /api/mode-select` with `mode=p252ysf`.

### GET `/api/dmr2ysf-status`
DMR > YSF cross mode: reflector, link state, the talkgroup the radio hears it on, radio / reflector active, current caller, counters, last note.

### POST `/api/dmr2ysf-tg`
- **Request:** Form param `tg`: the talkgroup the radio hears the reflector on (saved). The reflector itself: `/api/ysf-link` (as the YSF page). Make a cross mode active: `POST /api/mode-select` with `mode=ysf2dmr` or `mode=dmr2ysf`.

### POST `/api/dmr-single?on=0|1`
- **Description:** One talkgroup at a time: when the radio calls a different talkgroup, the old ones are dropped (4000) after that call and the new one is linked again. Saved (NVS `dmr_single`), off by default.
- **Response:** JSON: `{"on":true}`

### POST `/api/dmr-text`
- **Description:** Send a DMR text message to your own radio (your DMR ID). It goes out on the radio only, when that is quiet; at most 4 wait.
- **Request:** Form param: `text`, up to 63 characters, the rest is cut off. Letters with accents become plain ones.
- **Response:** Plain text; 400 with the reason when it cannot be sent, for example when the hotspot is not in DMR mode.

## WiFi

### GET `/api/wifiscan`
- **Description:** Scan for available WiFi networks.
- **Response:** JSON array of networks.

### GET `/api/get-wifi-slot?slot=N`
- **Description:** Get WiFi credentials for slot N (0-5).
- **Response:** JSON with label, ssid, password.

### POST `/api/save-wifi-slot`
- **Description:** Save WiFi credentials for a slot.
- **Request:** Form params: `slot`, `label`, `ssid`, `password`
- **Response:** Plain text: `WiFi slot N saved`

### POST `/api/reset-wifi-slot`
- **Description:** Reset WiFi slot to defaults.
- **Request:** Form param: `slot`
- **Response:** JSON with default values.

### GET `/api/setup/wifiscan`
- **Description:** Same scan as `/api/wifiscan`, for the setup wizard's Wi-Fi step: under `/api/setup`, so a new hotspot (default callsign and web login) answers it without a login.
- **Response:** JSON `{"networks":[{"ssid","rssi","encryption"}]}`.

### POST `/api/wifi-connect-now`
- **Description:** Try a network now, without a reboot. Saved in `slot` only when it connects; otherwise the old settings stay. Asked over the setup AP, that AP stays on for 2 minutes so the client sees the result.
- **Request:** Form params: `slot` (0-5), `label` (max 20), `ssid` (1-32), `password` (empty or 8-63)
- **Response:** JSON `{"ok":true}`; 400 for bad input, 409 while another try runs.

### GET `/api/wifi-connect-status`
- **Description:** Result of the last try (poll after `/api/wifi-connect-now`).
- **Response:** JSON `{"state":"idle|requested|busy|ok|failed","slot":N,"ssid":"...","ip":"...","ap":true|false}` (`slot` = where it was saved, -1 = not saved; `ssid` / `ip` = the current connection).

### POST `/api/wifi-leave-setup`
- **Description:** End the setup access point (2 s later) and try the saved networks again from the start, without a reboot. Save the slot first with `/api/save-wifi-slot`.
- **Response:** Plain text.

## Config Export/Import

### GET `/api/export-config`
- **Description:** Download all settings as a text file.
- **Response:** Text file (key:type=value per line).

### POST `/api/import-config`
- **Description:** Import settings from a text file.
- **Request:** Raw text body.
- **Response:** Plain text: `Configuration imported: N settings applied`

---

**Note:** All endpoints are subject to authentication if enabled. For full details, see the code and UI for each handler.
