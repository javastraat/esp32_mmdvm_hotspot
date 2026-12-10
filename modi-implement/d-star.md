
omarkdown
# Master Implementation Specification: Add D-Star Digital Voice Mode to `esp32_mmdvm_hotspot`

## 0. Step Zero: Fetch Official `g4klx/MMDVMHost` Reference Files
Before writing code, download the exact upstream C++ reference files from `g4klx/MMDVMHost` into a temporary directory (`tmp_mmdvmhost_dstar/`) so you can verify all 41-byte header layouts, CRC-CCITT math, slow-speed data scramblers, and serial framing verbatim:

```bash
mkdir -p tmp_mmdvmhost_dstar && cd tmp_mmdvmhost_dstar && \
for f in DStarDefines.h DStarHeader.h DStarHeader.cpp \
         DStarSlowData.h DStarSlowData.cpp \
         DStarControl.h DStarControl.cpp DStarNetwork.h DStarNetwork.cpp \
         CRC.h CRC.cpp MMDVMDefines.h Modem.h Modem.cpp; do \
  curl -sL "https://githubusercontent.com" -o "$f"; \
done && cd ..
```
*(Note: In G4KLX's ecosystem, `MMDVMHost` talks to `ircDDBGateway` via a local UDP protocol, while `ircDDBGateway` implements the external `DCS`, `DExtra`, and `DPlus` reflector protocols. Because `esp32_mmdvm_hotspot` connects **directly** to D-Star reflectors without a separate gateway daemon, implement the `DCS/XLX` (`30051`), `DExtra/XRF` (`30001`), and `DPlus/REF` (`20001`) UDP reflector protocols directly inside `mmdvm_dstar.cpp` as detailed in Section 4 below. Delete `tmp_mmdvmhost_dstar/` after porting and document G4KLX credits in `THIRD_PARTY_NOTICES.md`.)*

---

## 1. Objective & `esp32_mmdvm_hotspot` Architecture Context
Implement full **D-Star (GMSK 4800 bps / AMBE)** digital voice mode (**Network → RF** and **RF → Network**) in `esp32_mmdvm_hotspot` (ESP32-S3 + FreeRTOS + Arduino framework), integrating cleanly into the existing multi-mode core (`src/mmdvm/MODES.md`) alongside DMR, YSF, P25, M17, and NXDN.

### Hardware, Modem & RTOS Constraints
* **Modem Hardware:** External `MMDVM_HS` (STM32 + ADF7021) over UART (default TX=43, RX=44). All `MMDVM_HS_Hat` firmware versions (`v1.5.2` and `v1.6.1`) already support D-Star GMSK modulation, Gaussian filtering, bit sync, and Golay/convolutional header FEC.
* **Dual-Core FreeRTOS Layout:**
  * **Core 1 (Real-Time / RF):** Runs `MODEM` and `DSTAR` tasks. Must **never** perform blocking DNS lookups, SD/SQLite queries, or dynamic heap allocations (`new`/`malloc`) inside the 20 ms TX/RX loop. Pre-allocate all ring/jitter buffers statically.
  * **Core 0 (Network / UI / Storage):** Runs WiFi/Ethernet, WebServer, NVS, Display updates, MQTT, and callsign country-prefix lookup.
* **Dynamic Mode Switching:** Only one voice mode (`DMR`, `YSF`, `P25`, `M17`, `NXDN`, or `D-Star`) is active at a time and switches dynamically without rebooting (mirroring `src/mmdvm/MODES.md` and `src/mmdvm/mmdvm_ysf.cpp`).

---

## 2. MMDVM Serial Protocol Specification (ESP32 ↔ `MMDVM_HS`)

All MMDVM serial frames follow: `[0xE0] [Length (1B, total frame len)] [Command (1B)] [Payload...]`

### 2.1 Mode & Configuration Commands
* **`MMDVM_SET_CONFIG` (`0x01`):** Enable the D-Star mode bit (`0x01` in config byte 1—verify exact bitmask in `tmp_mmdvmhost_dstar/Modem.cpp` and `src/system/system_modem.cpp`) and set D-Star TX delay/level if exposed.
* **`MMDVM_SET_MODE` (`0x02`):** When switching active voice mode to D-Star, send `[0xE0, 0x04, 0x02, 0x01]` (`STATE_DSTAR = 0x01`). When returning to standby, send `STATE_IDLE = 0x00`.
* **`MMDVM_GET_STATUS` (`0x00`):** Poll periodically. Verify in `tmp_mmdvmhost_dstar/Modem.cpp` and `system_modem.cpp` which byte in the `GET_STATUS` response reports **`dstarSpace`** (available D-Star TX buffer slots in the STM32 modem). Never write `0x10`/`0x11`/`0x12` frames when `dstarSpace < 1`.

### 2.2 D-Star Data Frames (`20 ms` Voice Cadence)

| Command Name | Byte | Direction | Total Frame Len | Payload Layout |
| :--- | :--- | :--- | :--- | :--- |
| `MMDVM_DSTAR_HEADER` | `0x10` | Bidirectional | `44` (`0x2C`) | `[41-byte D-Star Radio Header]` (no status byte; verify in `Modem.cpp`) |
| `MMDVM_DSTAR_DATA` | `0x11` | Bidirectional | `15` (`0x0F`) | `[12-byte D-Star DV Frame: 9B AMBE + 3B Slow Data]` |
| `MMDVM_DSTAR_EOT` | `0x12` | Bidirectional | `3` (`0x03`) | No payload. Clean End-of-Transmission marker. |
| `MMDVM_DSTAR_LOST` | `0x13` | Modem → ESP32 | `3` (`0x03`) | No payload. RF signal lost mid-transmission (triggers end-of-call). |

*(Important: Verify in `tmp_mmdvmhost_dstar/Modem.cpp` `writeDStarHeader()` and `writeDStarData()` that `0x10` and `0x11` do **not** have an extra leading status byte—unlike DMR/P25/YSF, `MMDVM_DSTAR_HEADER` is `[0xE0, 0x2C, 0x10, <41 bytes>]` and `MMDVM_DSTAR_DATA` is `[0xE0, 0x0F, 0x11, <12 bytes>]`.)*

---

## 3. D-Star Air-Interface Frame Structures (`41-Byte Header` & `12-Byte DV Frame`)

### 3.1 D-Star Radio Header (`41 Bytes`, `DStarHeader.cpp`)
* Bytes `0..2`: **Flag 1, Flag 2, Flag 3** (`0x00, 0x00, 0x00` for normal simplex/repeater voice; bit `0x40` in Flag 1 = repeater/gateway routing).
* Bytes `3..10`: **`RPT2` (8 bytes ASCII, space-padded)** — Destination Repeater / Gateway callsign + module (e.g., `"PD2EMC G"`).
* Bytes `11..18`: **`RPT1` (8 bytes ASCII, space-padded)** — Source Repeater / Hotspot callsign + module (e.g., `"PD2EMC B"`).
* Bytes `19..26`: **`URCALL` (8 bytes ASCII, space-padded)** — Target callsign or command (`"CQCQCQ  "`, `"DCS001CL"`, `"       U"` unlink, `"       I"` info, `"       E"` echo).
* Bytes `27..34`: **`MYCALL1` (8 bytes ASCII, space-padded)** — Transmitting operator's callsign (e.g., `"PD2EMC  "`).
* Bytes `35..38`: **`MYCALL2` (4 bytes ASCII, space-padded)** — Suffix / rig ID (e.g., `"5100"`, `"ID52"`, `"    "`).
* Bytes `39..40`: **PFCS (2 bytes, CRC-CCITT)** over bytes `0..38` (`CRC::addCCITT161` / `checkCCITT161` in `CRC.cpp`).

### 3.2 D-Star DV Frame (`12 Bytes` @ `20 ms`, `DStarSlowData.cpp`)
Every 20 ms frame (`0x11`) consists of:
* Bytes `0..8`: **9 bytes AMBE voice data** (72 bits).
* Bytes `9..11`: **3 bytes Slow-Speed Data (SSD)**:
  * On **Frame 0** (and every 21st frame: `fn % 21 == 0`), bytes `9..11` **must** be the **D-Star Frame Sync pattern**: `0x55, 0x2D, 0x16`.
  * On all other frames (`fn % 21 != 0`), bytes `9..11` carry scrambled (`XOR 0x70, 0x4F, 0x93`) slow-speed data mini-packets:
    * Header/type byte `0x40..0x44`: **20-char D-PRS / Radio Text message** (`DStarSlowData::setText()`).
    * Header/type byte `0x51..0x55`: **Embedded 41-byte Radio Header** (allows late-entry RF receivers to lock onto an active transmission mid-call without catching the initial `0x10` header!).
    * Header/type byte `0x30..0x35`: **GPS / D-PRS NMEA sentences**.
    * Unused filler bytes: `0x66` scrambled (`0x66 ^ 0x70`, `0x66 ^ 0x4F`, `0x66 ^ 0x93` = `0x16, 0x29, 0xF5`).

---

## 4. D-Star Reflector UDP Protocols (Direct Connection Without `ircDDBGateway`)

Implement **DCS / XLX** first (most widely used worldwide and cleanest protocol), then **DExtra / XRF** and **DPlus / REF**.

### 4.1 Protocol A: DCS & XLX Reflectors (Default UDP Port `30051`)
* **Connect Packet (`519 bytes`):**
  * Bytes `0..7`: Local hotspot callsign (8B space-padded, e.g., `"PD2EMC  "`).
  * Byte `8`: Local module (`'B'` or `'C'`).
  * Byte `9`: Target reflector module (`'A'`..`'Z'`, e.g., `'C'`).
  * Byte `10`: `0x00`.
  * Bytes `11..18`: Target reflector name (8B space-padded, e.g., `"DCS001  "` or `"XLX001  "`).
  * Bytes `19..518`: HTML/status description text or zero-padded (`0x00`).
  * Reflector replies with a **14-byte ACK packet** (`bytes 10..13 == "ACK\0"`).
* **Disconnect Packet (`19 bytes`):**
  * Bytes `0..7`: Local callsign (8B), Byte `8`: Local module, Byte `9`: `' '` (space), Byte `10`: `0x00`, Bytes `11..18`: Target reflector name (8B).
* **Keepalive / Poll (`17 bytes` / `22 bytes`):**
  * Reflector sends a **22-byte** ping every ~5 seconds (`bytes 0..7` reflector name); hotspot replies with a **17-byte** pong (`bytes 0..7` local callsign + local module, `byte 8` `0x00`, `bytes 9..16` reflector name + module).
* **Voice Stream Packet (`100 bytes` @ `20 ms`):**
  * Bytes `0..3`: `"0001"` (`0x30 0x30 0x30 0x31`)
  * Bytes `4..6`: `0x00, 0x00, 0x00`
  * Bytes `7..47`: **41-byte D-Star Radio Header** (carried in *every* 100-byte packet, making late-entry trivial!)
  * Bytes `48..49`: **16-bit Stream ID** (big-endian random ID per transmission)
  * Byte `50`: **Packet Sequence Counter** (`0x00`..`0x14` wrapping every 21 frames; **bit `0x40` set on final EOT frame**, e.g., `seq | 0x40`)
  * Bytes `51..53`: 24-bit frame counter (little-endian)
  * Bytes `54..65`: **12-byte D-Star DV Frame** (`9B AMBE + 3B Slow Data`)
  * Bytes `66..99`: Zero padding (`0x00`)

### 4.2 Protocol B: DExtra / XRF Reflectors (Default UDP Port `30001`)
* **Connect Packet (`11 bytes`):** `[Local Callsign (8B)]` + `[Local Module (1B)]` + `[Reflector Module (1B)]` + `[0x00]` → Reflector replies `"ACK\0"` (14 bytes).
* **Keepalive (`9 bytes`):** `[Local Callsign (8B)]` + `[0x00]` every 5 seconds.
* **Voice Header Packet (`56 bytes`):** `"DSVT"` (`4B`) + `0x10` + `0x00, 0x00, 0x00` + `0x20` + `0x00, 0x01, 0x01` + `[Stream ID (2B)]` + `0x80` + `[41-byte D-Star Header]`.
* **Voice Data Packet (`27 bytes` @ `20 ms`):** `"DSVT"` (`4B`) + `0x20` + `0x00, 0x00, 0x00` + `0x20` + `0x00, 0x01, 0x01` + `[Stream ID (2B)]` + `[Seq 0..20, with 0x40 set on EOT (1B)]` + `[12-byte DV Frame]`.

### 4.3 Protocol C: DPlus / REF Reflectors (Default UDP Port `20001`)
* **Connect Handshake:**
  1. Send 5-byte connect request: `[0x05, 0x00, 0x18, 0x00, 0x01]`.
  2. Reflector replies `[0x08, 0xC0, 0x04, 0x00, 0x01, 0x00, 0x00, 0x00]`.
  3. Send **28-byte login packet**: `[0x1C, 0xC0, 0x04, 0x00]` + `[Local Callsign (16B null-padded)]` + `"DV019999"` (`8B`).
  4. Reflector replies with 8-byte `OKRW` confirmation (`bytes 4..7 == "OKRW"`).
* **Keepalive (`3 bytes`):** `[0x03, 0x60, 0x00]` every 1–2 seconds.
Use code with caution.
• Voice Packets (58 bytes Header / 29 bytes Data): Identical to DExtra "DSVT" packets prefixed with a 2-byte length header ([0x3A, 0x80] for 58B header, [0x1D, 0x80] for 29B data).

5. Critical Implementation Traps to Verify Against MMDVMHost

1. RF URCALL Link / Unlink / Echo Commands (RF → Network):
	• D-Star users control reflector linking directly from their radio's URCALL memory:
		• URCALL ending in 'L' (e.g., "DCS001CL", "XLX307BL", "REF001CL", "XRF001CL"): Parse reflector name (bytes 0..5), target module (byte 6), disconnect current reflector, look up reflector IP (from a cached hostfile/table on LittleFS/SD or DNS on Core 0), and connect!
		• URCALL == "       U" (7 spaces + 'U'): Disconnect active reflector.
		• URCALL == "       I" (7 spaces + 'I'): Speak/display local link status.
		• URCALL == "       E" (7 spaces + 'E'): Record incoming RF DV frames into a static buffer and play them back over RF after MMDVM_DSTAR_EOT (0x12) (local parrot/echo test!).
	• Important: Do not forward control URCALL transmissions (L, U, I, E) to the linked reflector as voice traffic.
2. 21-Frame Superframe Sync (0x55, 0x2D, 0x16) & Embedded Header:
	• When transmitting Network → RF, ensure every 21st frame (frameCount % 21 == 0) injects the sync bytes 0x55, 0x2D, 0x16 in bytes 9..11 of the 12-byte DV frame (DStarControl.cpp), and interleave the embedded header in slow data frames 1..20 so radios tuning in late still decode MYCALL.
3. 20 ms Pacing & Jitter Buffer (Network → RF):
	• D-Star runs at 20 ms per frame (50 packets/sec). Pre-buffer 4–6 frames (80–120 ms) in a static ring buffer before emitting MMDVM_DSTAR_HEADER (0x10) followed by MMDVM_DSTAR_DATA (0x11) every 20 ms, gated by dstarSpace.
	• On EOT (seq & 0x40 from network, or > 300 ms UDP timeout), send MMDVM_DSTAR_EOT (0x12) so receiving radios close squelch immediately.
4. Header Callsign Rewriting (Network → RF):
	• Before sending a reflector's 41-byte header to the local RF modem (0x10), rewrite RPT1 to the hotspot's callsign + module (e.g., "PD2EMC B") and RPT2 to "PD2EMC G" and recompute the 2-byte PFCS CRC-CCITT (bytes 39..40), otherwise local D-Star radios will ignore the RF transmission.

6. esp32_mmdvm_hotspot Integration Deliverables

Implement the following cleanly, matching src/mmdvm/mmdvm_ysf.*, src/web/pages/mode_ysf.h, and include/config.h:
1. D-Star Codec & Framing Library (src/mmdvm/dstar/):
	• Port DStarDefines.h, DStarHeader.*, DStarSlowData.*, and CRC.* from tmp_mmdvmhost_dstar/ with zero dynamic heap allocations in hot paths.
2. Core 1 Protocol Engine (src/mmdvm/mmdvm_dstar.h & src/mmdvm/mmdvm_dstar.cpp):
	• State machine (IDLE, RF_RX, NET_RX, ECHO_PLAYBACK), direct UDP reflector client supporting DCS/XLX (30051), DExtra/XRF (30001), and DPlus/REF (20001), RF URCALL command parser (L/U/I/E), 20 ms paced static jitter buffer, and MODES dispatcher integration (src/mmdvm/MODES.md).
3. Core 0 Hostfile / Reflector Resolver:
	• Resolve reflector names (DCS001, XLX001, REF001, XRF001) to IP/port asynchronously on Core 0 (using a cached DPlus_Hosts.txt / DCS_Hosts.txt / DExtra_Hosts.txt or XLX reflector API list on LittleFS/SD so Core 1 never blocks on DNS).
4. Configuration (include/config.h & NVS / Config Export / Snapshots):
	• dstar_enabled (bool, default false), dstar_module (char 'A'..'Z', default 'B'), dstar_reflector (string, e.g., "DCS001 C"), dstar_startup_link (bool, default true), dstar_self_only (bool, default false), dstar_tx_msg (string, 20-char radio text).
5. Core 0 Display, Call History, Web UI & MQTT Hooks:
	• Push live call events (Decoded MYCALL1/MYCALL2, URCALL, RPT1/RPT2, Country/Flag via callsign prefix lookup, BER, Duration, RF/NET) to the dashboard ("On Air" & "Last 15 Calls"), OLED/TFT displays, and MQTT.
	• Replace the placeholder src/web/pages/mode_dstar.h (and add src/web/handlers/ endpoints) with a full /mode-dstar configuration & reflector status page matching /mode-ysf and /mode-dmr (Reflector selector/search, Module selector, Link/Unlink buttons, 20-char Radio Text input, and live link status).

