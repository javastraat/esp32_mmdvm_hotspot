# Multi-mode core

The hotspot runs **one voice mode at a time**. DMR is the default; YSF (System Fusion) is the first
alternative. Other modes can plug into the same core later. This file explains how a mode fits in.

Files:

| File | What it holds |
|---|---|
| `mmdvm_mode_logic.h` | Pure helpers (no Arduino): mode ids, names, enable bits, SET_CONFIG builder, boot choice, pacing rule |
| `mmdvm_mode.h/.cpp` | The core: registry, mode switch, "Mode Core" task, modem RX dispatch, TX queue and pacing |
| `mmdvm_dmr.cpp` | DMR keeps its own task. It only learned to *park* (see below) |
| `mmdvm_ysf.h/.cpp` | YSF: RF side, YSF reflector protocol, activity, statistics |
| `ysf_codec.h/.cpp` | Pure YSF codec (no Arduino): FICH, Golay, CRC, CSD/VD2 callsigns, network packets, host list |
| `../system/system_ysfdir.*` | YSF reflector list (HTTPS into PSRAM) and the radioid.net name lookup by callsign |
| `fcs_codec.h/.cpp` | FCS rooms (the other Fusion network): PING / info / CLOSE / 130-byte data packets, room numbers (from fernandofatech's Community Edition fork) |
| `../system/system_fcsdir.*` | FCS room names (pistar.uk FCS_Hosts.txt into PSRAM, LittleFS cache) |
| `mmdvm_nxdn.h/.cpp`, `nxdn_codec.h/.cpp` | NXDN: RF side (LICH, SACCH, FACCH1, RAN), NXDN reflector packets (from fernandofatech's Community Edition fork) |
| `mmdvm_p25.h/.cpp`, `p25_codec.h/.cpp` | P25 phase 1: RF side (NID, NAC, LDU1/LDU2, TDU), P25 reflector records (from fernandofatech's Community Edition fork) |
| `tgrefl_link.h/.cpp`, `tgrefl_logic.h` | What P25 and NXDN share: settings, favourites, the link to one reflector (= talkgroup), last callers |
| `../system/system_p25nxdndir.*` | P25 / NXDN reflector lists and the NXDN id -> callsign lookup |
| `mmdvm_m17.h/.cpp` | M17: RF side, mrefd reflector protocol, parrot test, activity, statistics (from the CE fork) |
| `m17_codec.h/.cpp` | Pure M17 codec (no Arduino): CRC, base-40 callsigns, LSF / stream / EOT frames, Viterbi, LICH, mrefd packets |
| `../system/system_m17dir.*` | M17 reflector list (pistar.uk `M17_Hosts.txt` into PSRAM, LittleFS cache) |
| `mmdvm_ysf2dmr.h/.cpp` | Cross mode C4FM > DMR: the modem runs YSF, the network is the DMR task's login (from fernandofatech's Community Edition fork) |
| `mmdvm_dmr2ysf.h/.cpp` | Cross mode DMR > YSF: the modem runs DMR (the DMR task, with this bridge as its network), the network is the YSF mode's reflector link |
| `mmdvm_nxdn2dmr.h/.cpp` | Cross mode NXDN > DMR: the modem runs NXDN, the network is the DMR task's login (built like C4FM > DMR) |
| `mmdvm_dmr2nxdn.h/.cpp` | Cross mode DMR > NXDN: the modem runs DMR (the DMR task, with this bridge as its network), the network is the NXDN mode's reflector link |
| `mmdvm_ysf2nxdn.h/.cpp` | Cross mode C4FM > NXDN: the modem runs YSF, the network is the NXDN mode's reflector link (as DMR > NXDN) |
| `mmdvm_nxdn2ysf.h/.cpp` | Cross mode NXDN > YSF: the modem runs NXDN, the network is the YSF mode's reflector link (as DMR > YSF) |
| `mmdvm_ysf2p25.h/.cpp` | Cross mode C4FM > P25: the modem runs YSF, the network is the P25 mode's reflector link (as C4FM > NXDN) |
| `mmdvm_p252ysf.h/.cpp` | Cross mode P25 > YSF: the modem runs P25, the network is the YSF mode's reflector link (as NXDN > YSF) |
| `ysfp25_codec.h/.cpp` | Pure YSF VW (voice FR) <-> P25 IMBE re-packing: VW frames as a Yaesu sends them, P25 header / LDU1 / LDU2 / terminator, the IMBE FIFO between the two rates |
| `nxdn2dmr_codec.h/.cpp` | Pure NXDN network records <-> DMR bursts, and YSF DN <-> NXDN (`Ysf2NxdnUp`, `Nxdn2YsfDown`), on top of fernandofatech's `ysf2dmr_codec` streams |
| `ysf2dmr_codec.h/.cpp` | Pure AMBE+2 re-packing between YSF V/D mode 2 and DMR bursts, and the two streams of the cross mode (fernandofatech) |

## Mode ids

`MMDVM_MODE_NONE 0, DSTAR 1, DMR 2, YSF 3, P25 4, NXDN 5` are the MMDVM `SET_MODE` values.
`mmdvmModeBit(m)` is the enable bit in `SET_CONFIG` byte 1. `mmdvmModeKey()` gives the lower case key used
in JSON and the web (`off`, `dstar`, `dmr`, `ysf`, `p25`, `nxdn`, `m17`). `MMDVM_MODE_M17 7` is MMDVM_HS
`STATE_M17`: enable bit `0x40` in `SET_CONFIG`, but `0x80` in byte 3 of the `GET_STATUS` reply
(`mmdvmStatusModeBit()`). DMR, YSF, M17, NXDN and P25 are implemented in this firmware; the flags of the other modes are left as the user set them.
`MMDVM_MODE_YSF2DMR 6` (key `ysf2dmr`, name "C4FM > DMR") is a cross mode, never sent to the modem:
`mmdvmModemMode()` maps it to the mode the modem really runs (YSF), and `SET_CONFIG` / `SET_MODE` / the
legacy `modeYsfEnabled` flag use that. Its bit in the masks of implemented modes is `0x100`, above the byte.
`MMDVM_MODE_DMR2YSF 8` (key `dmr2ysf`, name "DMR > YSF") is the mirror: the modem runs DMR
(`modeDmrEnabled`), bit `0x200`. `MMDVM_MODE_NXDN2DMR 9` (key `nxdn2dmr`, name "NXDN > DMR"): the modem runs
NXDN (`modeNxdnEnabled`), the network is the DMR login as for C4FM > DMR, bit `0x400`.
`MMDVM_MODE_DMR2NXDN 10` (key `dmr2nxdn`, name "DMR > NXDN"): the modem runs DMR (`modeDmrEnabled`), the
network is the NXDN mode's reflector link, as for DMR > YSF, bit `0x800`.
`MMDVM_MODE_YSF2NXDN 11` (key `ysf2nxdn`, name "C4FM > NXDN"): the modem runs YSF (`modeYsfEnabled`), the
network is the NXDN mode's reflector link, bit `0x1000`. `MMDVM_MODE_NXDN2YSF 12` (key `nxdn2ysf`, name
"NXDN > YSF"): the modem runs NXDN (`modeNxdnEnabled`), the network is the YSF mode's reflector link, bit `0x2000`.
`MMDVM_MODE_YSF2P25 13` (key `ysf2p25`, name "C4FM > P25"): the modem runs YSF (`modeYsfEnabled`), the network is
the P25 mode's reflector link, bit `0x4000`. `MMDVM_MODE_P252YSF 14` (key `p252ysf`, name "P25 > YSF"): the modem
runs P25 (`modeP25Enabled`), the network is the YSF mode's reflector link, bit `0x8000`. That is the last free bit
of the `uint16_t` masks: a next mode needs them wider (`mmdvmModeBit`, `mmdvmImplementedMask`,
`mmdvmChooseBootMode`).

## Who owns what

* `mmdvmActiveMode` (volatile) says which mode owns the modem serial port and the network. Only the core
  task writes it.
* **DMR** keeps its own task. When `mmdvmActiveMode != DMR` the DMR task *parks*: it ends any call,
  sends `RPTCL` to the master, clears its queue, shows "Standby" and sets `dmrParked = true`. It does not
  touch the serial port while parked. When DMR becomes active again it reconnects from scratch.
  Exception: with C4FM > DMR or NXDN > DMR active it keeps its login and runs network-only (see the
  C4FM > DMR notes).
* **Every other mode** is a table of hooks (`MmdvmModeOps`) run by the "Mode Core" task. All hooks run in
  that one task, so a mode needs no locks for its own state.
* POCSAG and CW ID borrow the serial port with `pocsagTxInProgress`, as before. The core stops reading
  while that flag is set (or while `mmdvmReady` is false, e.g. the modem flasher) and sends `SET_CONFIG`
  and `SET_MODE` again when it clears, because POCSAG leaves the modem in its own configuration.

## Adding a mode

1. Write `mmdvm_<mode>.cpp` with a `const MmdvmModeOps` table and a `<mode>RegisterMode()` that calls
   `mmdvmRegisterMode(&ops)`.
2. Call it from `registerBuiltinModes()` in `mmdvm_mode.cpp`.
3. Fill the hooks:

| Hook | When | What to do |
|---|---|---|
| `implemented()` | anywhere | `true` when the mode works in this build. `false` keeps it out of the knob menu "Mode" page and the dashboard mode selector. This is the capability flag |
| `configure(in)` | before each `SET_CONFIG` | set your TX level / hang / deviation in `MmdvmConfigInput` (optional) |
| `start()` | the mode became active | load settings, open the network (non blocking), reset state |
| `stop()` | before the mode goes | say goodbye to the network (YSF sends `YSFU`), drop sockets, clear activity |
| `loop(now)` | every 5 to 50 ms | network RX/TX, keepalives, timeouts, end of call detection |
| `onModemFrame(cmd, data, len)` | each modem frame | RF frames for your mode (`cmd` is the MMDVM command, `data` the payload after it) |
| `statusJson(out)` | status requests | append `,"key":value` pairs for `/api/mode-core` (optional) |

Table fields:

| Field | Meaning | YSF |
|---|---|---|
| `txCmd` | modem command for frames to transmit | `0x20` |
| `spaceIndex` | byte of the `GET_STATUS` reply with your free TX space (index on the whole frame) | `9` |
| `minSpace` | keep this many frames free in the modem buffer | `2` |
| `prebuffer` | frames to collect before the first one goes out (jitter) | `3` |
| `frameMs` | air time of one frame (fallback pacing without status replies) | `100` |

Status reply indexes (protocol 1, MMDVM_HS): D-Star 6, DMR slot 1 7, DMR slot 2 8, YSF 9, P25 10, NXDN 11,
M17 13. `txCmd` 0 means the first byte of each queued frame is the modem command (M17 sends three).

## Frame routing

**Modem to network (RF).** The core reads the serial port, answers `GET_STATUS` itself (free space,
transmitting flag), ignores ACK/NAK, and passes every other frame to the active mode's `onModemFrame()`.
A mode decides itself which commands are its own (YSF: `0x20` data, `0x21` lost).

**Network to modem (NET).** A mode calls `mmdvmTxEnqueue(payload, len)` with the payload of `txCmd`
(YSF: `[0x00, 120 bytes]`). The queue (40 frames, PSRAM) is drained by the core:

* the first frame waits for `prebuffer` frames or 250 ms;
* then a frame goes out whenever the last status reply shows more than `minSpace` free frames, counting
  the frames sent since that reply (`mmdvmPaceAllowed()`);
* while transmitting the core polls status every 40 ms (1 s when idle);
* without status replies it falls back to one frame per `frameMs`.

`mmdvmTxClear()` drops what is queued (end of call, RF took over). `mmdvmModemTransmitting()` is true while
the queue has frames or the modem reports TX.

## Mode selection

* `mmdvmRequestMode(mode, from)`: from the knob menu ("Mode") and the web (dashboard selector, YSF page,
  `POST /api/mode-select`, `/api/mode-toggle`).
* The switch runs in the core task: `stop()` of the old mode (or DMR parks, up to 3 s), then
  `SET_CONFIG` with **only** the new mode's enable bit (plus POCSAG if on), `SET_MODE`, a status check,
  then the new mode's `start()`. If the modem refuses, the core goes back to DMR and keeps the error in
  `mmdvmCoreStats.lastSwitchError`.
* The choice is saved in NVS (`mmode/active`) and restored at boot (`mmdvmModeBoot()`). The old
  `modeXxxEnabled` flags are set to match, so code that reads them keeps working.
* There is **no automatic mode scanning**. A future option could cycle `SET_CONFIG` through several
  enable bits and lock on the first mode heard, as MMDVMHost does with its mode hang; it would need care
  with the network sessions (only one can be logged in) and is not planned for now.

## Activity (screen, dashboard, status)

A mode reports calls with the same functions DMR uses (`src/system/system_activity.h`):

1. `setModeCallRoute(MMDVM_MODE_YSF, destination, fromNetwork)` at the start: mode tag, destination or
   room, RF/NET.
2. `setDmrTxUserInfo(callsign, id, name, city, state, country)`: who is talking. Call it again when more
   is known (YSF fills the name from radioid.net by callsign, `ysfNameRequest()` / `ysfNameLookup()`).
3. Nothing special at the end: as with DMR, each `setDmrTxUserInfo()` pushes the display timeout forward,
   so refresh it every few frames during the call (YSF: every 5) and the call closes on its own and goes
   into last heard and the history.

The call record keeps `mode` and `dest`. The TFT call screen shows "YSF - reflector" and the destination
instead of TG/slot, recent calls show the mode instead of the talkgroup, the dashboard tags non-DMR calls,
and `/api/dmr-activity` carries `"mode"` and `"dest"`. `/api/mode-core` has the active mode and the core
counters.

The DMR busy flags (`dmrTxActive`, `dmrRfRxActive`, `dmrLastNetRxMs/TxMs`) double as "modem busy" for
CW ID, POCSAG, power saving and the screen arrows; the core and YSF keep them up to date.

## YSF notes

* Network: `YSFP` poll every 5 s (1 s for the first three), 155 byte `YSFD` both ways, `YSFU` on leave,
  relink after 60 s of silence. Only packets from the reflector's address are accepted.
* RF: the FICH is decoded (Golay, Viterbi, CRC) and repaired from the last good one; header and
  terminator carry the callsigns in CSD1; late entry takes the source from VD2 (FN 1) or VD1/FR (FN 0).
  VD1, VD2 and FR payloads pass through unchanged.
* Not supported: Wires-X commands from the radio and "YSF via DMR" cross mode. Choose the reflector on
  the screen or the web page.
* Reflector list: pistar.uk `YSF_Hosts.txt`, parsed while it streams in, sorted by name in PSRAM and cached
  in LittleFS (`/ysf_hosts.bin`, 7 days) when there is room (`system_ysfdir`).

## M17 notes

* Ported from fernandofatech's Community Edition fork (github.com/fernandofatech/esp32-mmdvm-hotspot-ce):
  codec, mode, reflector list and web page are his work. The TX time limit (`rf_tot.h`,
  `rfTotPass()` in the core) came along too. Not taken over: the console command and the TFT M17 chip /
  knob reflector picker (CE features we don't have).
* MMDVMHost dropped M17 in July 2025 (9720c7a); the flow follows its last version with M17. The MMDVM_HS
  modem firmware still has M17.
* Modem: `STATE_M17 7`, frames `0x45` LSF, `0x46` stream, `0x48` lost, `0x49` EOT. The host sends
  `[cmd, 0x00, 48 bytes]` (txCmd `0`): MMDVM_HS skips the first data byte. 40 ms per frame, TX level in
  `SET_CONFIG` byte 21.
* Frames: 2 sync bytes + 46 bytes; K=5 convolutional code with P1 (LSF) / P2 (stream) puncturing, QPP
  interleaver, randomizer; the stream LICH is a sixth of the LSF in four Golay(24,12) words, so a
  receiver that misses the LSF rebuilds it from six frames (late entry).
* Network (mrefd): `CONN` every second until `ACKN`, `PONG` for each `PING`, 30 s silence = lost and
  relink, `NACK` = refused, a 10 byte `DISC` from the reflector = dropped. Stream packets are 54 bytes
  (`M17 `, stream id, LSD 28, FN, payload 16, CRC). The hotspot name is the callsign padded to 8 + the
  suffix (`PU2TQF  H`).
* RF to network: destination `M17-XXX M` (another reflector) links, `UNLINK` unlinks, `ECHO` / `*PARROT*`
  goes to `#PARROT`; anything else is sent with the linked reflector as destination. Network to RF: the
  LSD is played as received (the radio shows the real talker), FN as received, EOT on the last bit or
  after 1.5 s without packets.
* Parrot test: 75 frames of silence (3 s) to `#PARROT`; a network stream within 20 s counts as returned.
* Codec helpers are pure C++ in `m17_codec.cpp`, tested on the host against MMDVMHost vectors
  (`test/test_m17.cpp` in the CE repository; it passes against this tree too).

## C4FM > DMR notes (cross mode)

* Why no vocoder: YSF V/D mode 2 (DN) carries the same AMBE+2 3600x2450 speech frames as DMR, only with
  another FEC and interleaving. Each 49 bit frame is decoded on one side and encoded on the other
  (`ysf2dmr_codec.cpp`, five frames per YSF frame, three per DMR burst). VW / FR (IMBE) and V/D mode 1 are
  a different vocoder: they are dropped and the screen, the log and the web page say "set the radio to DN".
* Network: the **DMR task's login**. With the cross mode active `mmdvmDmrNetworkWanted()` is true and
  the DMR task runs network-only (`DMR_RUN_NET_ONLY`): login, keepalive, reconnect, link / unlink and the
  hotspot's short calls, but no modem. Two FreeRTOS queues carry DMRD packets between the tasks; the
  cross mode paces its bursts (one per 60 ms) before handing them over. Switching between DMR and the
  cross mode keeps the login; any other mode logs out as before.
* One talkgroup at a time (`x_tg` in NVS namespace `xmode`), TS2, group calls, source = the hotspot's DMR
  ID. It is linked with a short call (`dmrRequestLinkTg()`) when the mode starts, after each new login and
  when it changes.
  Network calls to other destinations are ignored (`other_tg`).
* RF to network: voice LC header x3, bursts A-F with the embedded LC, the last superframe filled with
  silence, terminator with LC. Network to RF: YSF header, VD2 frames FN 0-6 (DCH: destination, source,
  "TG n"), terminator; the source is the DMR station's callsign from the ID lookup, or its ID.
* The flow follows G4KLX / CA6JAU YSF2DMR (MMDVM_CM); the code is new (MMDVM_CM is GPL-2.0-or-later). Its
  bit layout was checked against MMDVM_CM, whose output gave the test vectors in `test/test_ysf2dmr.cpp`
  of the CE fork (120 checks, they pass on this copy too).
* The web player hears both directions: the DN frames from the radio (`voiceTapYsf`) and the DMR bursts
  from the network (`voiceTapDmr`).
* Written by Fernando (fernandofatech) for his Community Edition fork (5637ebf, fixes up to 9414ad6),
  ported here with thanks.

## DMR > YSF notes (cross mode)

* The mirror of C4FM > DMR, with the same AMBE+2 streams (fernandofatech's `ysf2dmr_codec`):
  `Dmr2YsfDown` turns the radio's bursts into DN frames, `Ysf2DmrUp` the reflector's DN frames into bursts.
* Who owns what: the modem runs DMR and belongs to the **DMR task**, as in the DMR mode (`dmrLocal()` in
  `mmdvm_dmr.cpp`). Its "network" is the bridge: `sendRfToNet()` hands the radio's DMRD packets to
  `dmr2ysfFromRf()`, and `handleDMRNetwork()` takes the reflector's calls from `dmr2ysfToRf()` and runs
  them through `processDMRDPacket()` like packets from a master (jitter cushion, Talker Alias, modem pacing).
  No DMR login while it runs (logged out; a switch back to DMR logs in again).
* The core task runs only the mode's loop for a mode whose modem mode is DMR (`dmrTaskOwnsModem()`): no
  modem reads, no SET_CONFIG of its own. The loop is the bridge plus the **YSF mode's network side**
  (`ysfNetStart/Stop/Loop`): link, polls, FCS, callers, the reflector of the YSF page. The bridge is the
  YSF mode's radio: `ysfRadioFrame()` feeds it frames built from DMR, and `ysfSetRadioOut()` takes the
  reflector's frames instead of the modem.
* Radio -> reflector: YSF header with the caller's callsign (DMR ID lookup, else the hotspot's callsign),
  DN frames FN 0-6, terminator. Data calls (SMS, GPS) are not sent.
* Reflector -> radio: group call on TS2 to the talkgroup the radio called last (NVS `xmode/d_tg`, default 9),
  voice LC header x3, bursts A-F, the last superframe filled with silence, terminator. Source ID = the YSF
  caller's DMR ID when radioid.net knows the callsign (`ysfDmrIdLookup`, from the second call on), else the
  hotspot's; the Talker Alias carries "CALLSIGN Name". Callers in VW / FR or V/D mode 1 are not keyed up
  (`not_dn`, a note on the page).
* Host check: the 65 test overs, DMR -> DN and DN -> DMR, bit exact (29160 AMBE frames).

## NXDN > DMR notes (cross mode)

* Built as a copy of C4FM > DMR (fernandofatech): the modem runs NXDN and belongs to the mode core; the DMR
  task stays logged in and runs network-only (`mmdvmDmrNetworkWanted()`, `netBridgeActive()` in
  `mmdvm_dmr.cpp`). The same two queues of DMRD packets, the same 60 ms pacing, the talkgroup linked with
  `dmrRequestLinkTg()` after each DMR login (NVS `xmode/n_tg`).
* The NXDN network form (33 bytes) already holds the 49-bit AMBE+2 frames without FEC, in the order a, b, c
  of `Ambe49`: no NXDN FEC is touched, only the DMR one is redone (`nxdn2dmr_codec`).
* Radio -> DMR: `NxdnRfCall` (the NXDN mode's), voice records into `Nxdn2DmrUp` (a half stolen by a FACCH1
  becomes two silent frames), DMR bursts A-F from the user's DMR ID to the TG on TS2, voice LC header x3,
  terminator. The radio's group TG is kept as the TG it hears DMR calls on (NVS `xmode/n_rtg`).
* DMR -> radio: `Dmr2NxdnDown` builds voice records with the VCALL spread over the SACCH (late entry finds
  the caller), a VCALL header and a TX_REL trailer, through `NxdnNetCall` to the modem as the NXDN mode does.
  NXDN source ID = the DMR ID when it fits (1-65519), else 65519 (DefaultID of G4KLX's DMR2NXDN).
* Host check: the 65 test overs (`test-audio/nxdn` and `test-audio/dmr`, the same AMBE frames), NXDN -> DMR
  and DMR -> NXDN bit exact (28716 / 29160 AMBE frames), and the records pass `NxdnNetCall`.

## DMR > NXDN notes (cross mode)

* Built like DMR > YSF: the modem runs DMR and belongs to the **DMR task** (`dmrLocal()` covers both modes).
  `sendRfToNet()` hands the radio's DMRD packets to `dmr2nxdnFromRf()`, `handleDMRNetwork()` takes the
  reflector's calls from `dmr2nxdnToRf()` and runs them through `processDMRDPacket()`. No DMR login.
* The core loop is the bridge plus the **NXDN mode's network side** (`nxdnNetStart/Stop/Loop`): link, polls,
  callers, the reflector of the NXDN page. The bridge is the NXDN mode's radio: `nxdnRadioStart/Record/End()`
  send its records as if they came from the modem, and `nxdnSetRadioOut()` takes the reflector's records
  instead of the modem (still through `NxdnNetCall`, for the call start, late entry and the end).
* Radio -> reflector: `Dmr2NxdnDown` (the streams of NXDN > DMR), a VCALL header and a TX_REL trailer, from
  the user's NXDN ID (NVS `xmode/dn_id`; default the DMR ID when it fits, else 65519) to the linked TG.
* Reflector -> radio: `Nxdn2DmrUp`, group call on TS2 to the talkgroup the radio called last (NVS
  `xmode/dn_tg`, default 9). Source ID = the caller's DMR ID when radioid.net knows the callsign of their
  NXDN ID (`nxdnCallName` -> `ysfDmrIdLookup`), else the hotspot's.
* Buffers and queues in PSRAM, made at the first start (no internal RAM while the mode is off).
* Host check: the same streams and test overs as NXDN > DMR.

## C4FM > NXDN and NXDN > YSF notes (cross modes)

* No DMR at all: the modem belongs to the **core** (YSF for C4FM > NXDN, NXDN for NXDN > YSF) and the network
  side is another mode's, run by the same core loop: the NXDN mode's (`nxdnNetStart/Stop/Loop`,
  `nxdnRadioStart/Record/End`, `nxdnSetRadioOut`) as for DMR > NXDN, or the YSF mode's (`ysfNetStart/Stop/Loop`,
  `ysfRadioFrame`, `ysfSetRadioOut`) as for DMR > YSF. Everything runs in the core task: no queues, no locks.
* With a bridge set (`radioOut`), the NXDN and YSF modes show their reflector calls under the active mode
  (`setModeCallRoute(mmdvmActiveMode, ...)`), leave `dmrRfRxActive` and the web player tap to the bridge.
* Voice: `Ysf2NxdnUp` (YSF DN frames -> NXDN records with the VCALL in the SACCH) and `Nxdn2YsfDown` (NXDN
  records -> the 5 VCH of each V/D mode 2 frame), on the same AMBE+2 FIFO as the DMR streams: no DMR step.
* C4FM > NXDN: radio -> reflector from the user's NXDN ID (the setting of DMR > NXDN, `xmode/dn_id`) to the
  linked TG; reflector -> radio as YSF header, V/D mode 2 FN 0-6 and terminator with the caller's callsign
  (`nxdnCallName`, else the NXDN ID). A radio in VW / V/D mode 1 is shown but not sent ("set the radio to DN").
* NXDN > YSF: radio -> reflector with the callsign of the radio's NXDN ID (radioid.net, else the hotspot's);
  reflector -> radio to the NXDN group the radio called last (`xmode/ny_rtg`, default 1), source ID = the
  YSF caller's DMR ID when it fits in 16 bits, else 65519. Only DN callers; VW / FR are counted and named.
* Buffers in PSRAM, made at the first start (no internal RAM while the modes are off).
* Host check: the 65 test overs (`test-audio/ysf-dn` and `test-audio/nxdn`, the same AMBE frames), YSF DN ->
  NXDN and NXDN -> YSF DN bit exact (28730 / 28716 AMBE frames), the records pass `NxdnNetCall`, the YSF
  frames have FN 0-6 in order, and a late-entry `NxdnNetCall` finds the VCALL from the SACCH.

## C4FM > P25 and P25 > YSF notes (cross modes)

* Built like C4FM > NXDN and NXDN > YSF: the modem belongs to the **core** (YSF for C4FM > P25, P25 for P25 > YSF)
  and the network side is the P25 mode's (`p25NetStart/Stop/Loop`, `p25RadioFrame`, `p25RadioEnd`,
  `p25SetRadioOut`) or the YSF mode's. Everything runs in the core task.
* With a bridge set, the P25 mode shows its reflector calls under the active mode, leaves `dmrRfRxActive`, the
  RF timeout and the web player tap to the bridge, and hands the frames `P25NetAssembler` builds (header, LDUs,
  terminator, missing voice repeated) to the bridge instead of the modem. `p25RadioFrame` takes a whole LDU as if
  the modem sent it: the P25 mode decodes the NID and LC and sends the records as for its own radio.
* Voice: YSF VW (voice FR) and P25 carry the same IMBE (144 bits, the same FEC and interleaving), so
  `ysfp25_codec` only moves the voice frames: `ysfVwGetImbe` / `ImbeToYsfVw` (5 per 100 ms frame, the first
  voice frame FN 0 FT 1 with the data channel and 2, then FN 1 FT 1, then FN 0 FT 0, as a Yaesu sends them) and
  `p25LduGetImbe` / `ImbeToP25` (9 per 180 ms LDU, LDU1 and LDU2 in turn, clear), with an `ImbeFifo` between.
* C4FM > P25: radio -> reflector from the user's DMR ID to the linked TG, with the P25 page's NAC; reflector ->
  radio as VW header (CSD1 `*****ESP32` + callsign), voice and terminator with the caller's callsign
  (`p25CallName`, else the ID). A radio in DN / V/D mode 1 is shown but not sent ("set the radio to VW").
  Encrypted reflector calls are not sent to the radio.
* P25 > YSF: radio -> reflector with the callsign of the radio's ID (DMR ID lookup, else the hotspot's). The YSF
  call waits for the encryption sync (the header or the first LDU2): encrypted calls are not sent. Reflector ->
  radio as header, LDUs and terminator to the P25 talkgroup the radio called last (`xmode/py_rtg`, default 1),
  source = the YSF caller's DMR ID (`ysfDmrIdLookup`), else the user's. Only VW callers; DN is counted and named.
* Buffers in PSRAM, made at the first start (no internal RAM while the modes are off).
* Host check: the 65 test overs (`test-audio/p25`, IMBE, and `test-audio/ysf`, the same frames in VW calls made
  by `tools/test-reflector/make_ysf_vw.cpp`): VW -> IMBE bit exact (28496 frames, no FEC corrections), IMBE ->
  VW calls rebuilt byte for byte (header, voice, terminator), IMBE -> LDUs -> IMBE bit exact with the right NID,
  LC and clear ES, and the LDUs equal what the P25 mode itself builds from them (`p25NetBuildRecord` ->
  `P25NetAssembler`: header, every LDU, terminator).
