markdown
# Master Implementation Specification: Add NXDN Digital Voice Mode to `esp32_mmdvm_hotspot`

## 0. Step Zero: Fetch Official `g4klx/MMDVMHost` Reference Files
Before writing code, download the exact upstream C++ reference files from `g4klx/MMDVMHost` into a temporary directory (`tmp_mmdvmhost_nxdn/`) so you can verify all convolutional/puncturing tables, SACCH/FACCH1 framing, RAN encoding, and UDP `NXDND` byte offsets verbatim:

```bash
mkdir -p tmp_mmdvmhost_nxdn && cd tmp_mmdvmhost_nxdn && \
for f in NXDNDefines.h NXDNConvolution.h NXDNConvolution.cpp \
         NXDNCRC.h NXDNCRC.cpp NXDNLayer3.h NXDNLayer3.cpp \
         NXDNLICH.h NXDNLICH.cpp NXDNFACCH1.h NXDNFACCH1.cpp \
         NXDNSACCH.h NXDNSACCH.cpp NXDNControl.h NXDNControl.cpp \
         NXDNNetwork.h NXDNNetwork.cpp MMDVMDefines.h Modem.h Modem.cpp; do \
  curl -sL "https://githubusercontent.com" -o "$f"; \
done && cd ..
```
*(Delete `tmp_mmdvmhost_nxdn/` after porting, preserve G4KLX copyright/GPLv2 headers in ported codec/framing files, and document them in `THIRD_PARTY_NOTICES.md`.)*

---

## 1. Objective & `esp32_mmdvm_hotspot` Architecture Context
Implement full **NXDN (6.25 kHz / 4800 bps)** digital voice mode (**Network → RF** and **RF → Network**) in `esp32_mmdvm_hotspot` (ESP32-S3 + FreeRTOS + Arduino framework), integrating cleanly into the existing multi-mode core (`src/mmdvm/MODES.md`) alongside DMR, YSF, P25, and M17.

### Hardware, Modem & RTOS Constraints
* **Modem Hardware:** External `MMDVM_HS` (STM32 + ADF7021) over UART (default TX=43, RX=44). All `MMDVM_HS_Hat` firmware versions (`v1.5.2` and `v1.6.1`) already support NXDN 4FSK modulation, symbol timing, and frame sync.
* **Dual-Core FreeRTOS Layout:**
  * **Core 1 (Real-Time / RF):** Runs `MODEM` and `NXDN` tasks. Must **never** perform blocking DNS lookups, SD/SQLite queries, or dynamic heap allocations (`new`/`malloc`) inside the TX/RX loop. Pre-allocate all ring/jitter buffers statically.
  * **Core 0 (Network / UI / Storage):** Runs WiFi/Ethernet, WebServer, NVS, Display updates, MQTT, and asynchronous NXDN ID (`nxdn.csv` / RadioID) user lookups.
* **Dynamic Mode Switching:** Only one voice mode (`DMR`, `YSF`, `P25`, `M17`, or `NXDN`) is active at a time and switches dynamically without rebooting (mirroring `src/mmdvm/MODES.md` and `src/mmdvm/mmdvm_ysf.cpp`).

---

## 2. MMDVM Serial Protocol Specification (ESP32 ↔ `MMDVM_HS`)

All MMDVM serial frames follow: `[0xE0] [Length (1B, total frame len)] [Command (1B)] [Payload...]`

### 2.1 Mode & Configuration Commands
* **`MMDVM_SET_CONFIG` (`0x01`):** Enable the NXDN mode bit (`0x10` in config byte 1—verify exact bitmask in `tmp_mmdvmhost_nxdn/Modem.cpp` and `src/system/system_modem.cpp`) and configure NXDN TX delay/level if exposed.
* **`MMDVM_SET_MODE` (`0x02`):** When switching active voice mode to NXDN, send `[0xE0, 0x04, 0x02, 0x04]` (`STATE_NXDN = 0x04` — verify against `MMDVMDefines.h`). When returning to standby, send `STATE_IDLE = 0x00`.
* **`MMDVM_GET_STATUS` (`0x00`):** Poll periodically. Verify in `tmp_mmdvmhost_nxdn/Modem.cpp` and `system_modem.cpp` which byte in the `GET_STATUS` response reports **`nxdnSpace`** (available NXDN TX buffer slots in the STM32 modem). Never write `0x40` frames when `nxdnSpace < 1`.

### 2.2 NXDN Data Frames

| Command Name | Byte | Direction | Total Frame Len | Payload Layout |
| :--- | :--- | :--- | :--- | :--- |
| `MMDVM_NXDN_DATA` | `0x40` | Bidirectional | `37` (`0x25`) | `[Control/Status (1B)]` + `[NXDN Air Frame — 33 bytes]` |
| `MMDVM_NXDN_LOST` | `0x41` | Modem → ESP32 | `3` (`0x03`) | No payload. RF signal lost mid-transmission (triggers end-of-call). |

* **Control/Status Byte (`payload[0]`):**
  * **ESP32 → Modem (TX):** Always `0x00`.
  * **Modem → ESP32 (RX):** `0x00` = valid sync; bit `0x01` = frame sync missed/interpolated.

---

## 3. NXDN Air-Interface Frame Structure (`33 Bytes` = `264 Bits` @ `80 ms` Cadence)

Every NXDN frame exchanged over UART (`0x40`) is **33 bytes (264 bits)** long and represents **80 ms** of air time (4 × 20 ms AMBE+2 voice subframes):

1. **Frame Sync (20 bits / 2.5 bytes):** `0xCDF59` (first 20 bits of the 33-byte frame).
2. **LICH (Link Information Channel — 16 bits / 2 bytes, `NXDNLICH.cpp`):**
   * Encodes RF Channel Type (`RTCH`), Functional Channel Type (`USC` — Voice vs. Header/Terminator), Direction (`Inbound`/`Outbound`), and Option bits with parity.
3. **SACCH (Slow Associated Control Channel — 60 bits / 7.5 bytes, `NXDNSACCH.cpp`):**
   * Carries the **6-bit RAN** (Radio Access Number, `0`–`63`, default `1`; `0` = promiscuous/any RAN) plus a 4-part rotating **Layer 3 (`VCALL`)** message across 4 consecutive frames (320 ms superframe) so late-entry receivers recover Source ID, Destination TG, and Call Type.
4. **Payload / Voice + FACCH1 (168 bits / 21 bytes):**
   * **Header Frame (`VCALL`):** Sent at start of transmission (`FACCH1` carrying Layer 3 `Message Type = 0x01` `VCALL`, Call Type `Group` vs `Private`, **16-bit Source NXDN ID**, **16-bit Destination TG/ID**, Cipher Type `0x00` unencrypted).
   * **Voice Frames:** 4 × 36-bit AMBE+2 voice codewords (144 bits total, convolutionally encoded/punctured) + padding/FEC (`NXDNConvolution.cpp`, `NXDNCRC.cpp`).
   * **Trailer Frame (`TX_REL`):** Sent at end of transmission (`FACCH1` carrying Layer 3 `Message Type = 0x08` `TX_REL` Transmission Release) so subscriber radios drop squelch immediately.

*(Port `NXDNConvolution.*`, `NXDNCRC.*`, `NXDNLICH.*`, `NXDNSACCH.*`, `NXDNFACCH1.*`, and `NXDNLayer3.*` directly from `tmp_mmdvmhost_nxdn/` rather than deriving puncturing matrices or CRC-6/CRC-12/CRC-15 polynomials from scratch.)*

---

## 4. NXDN Reflector / Gateway UDP Protocol (`NXDNNetwork.cpp`, Default Port `41400`)

NXDN reflectors (`NXDNReflector` / `NXDNGateway`, default UDP port `41400`) use stateless UDP with no login handshake:

### 4.1 Control Packets
* **Poll / Link / Keepalive (`17 bytes` — Send every 5,000 ms while NXDN mode is active):**
  * Bytes `0..4`: `"NXDNP"` (`0x4E 0x58 0x44 0x4E 0x50`)
  * Bytes `5..14`: Station callsign uppercase, right-padded with ASCII spaces (`0x20`) to 10 bytes (e.g., `"PD2EMC    "`).
  * Bytes `15..16`: **16-bit Target Talkgroup ID** (`uint16_t` big-endian, e.g., `10200` = `0x27D8` or `65000` = `0xFDE8`).
* **Unlink / Disconnect (`17 bytes` — Send when leaving NXDN mode or changing reflectors):**
  * Bytes `0..4`: `"NXDNU"` (`0x4E 0x58 0x44 0x4E 0x55`)
  * Bytes `5..14`: 10-byte space-padded callsign.
  * Bytes `15..16`: `0x00, 0x00` (or active TG—verify in `NXDNNetwork.cpp`).

### 4.2 Voice / Data UDP Packet (`NXDND` — `43 Bytes`)
Every 80 ms NXDN frame is transmitted over UDP as a fixed **43-byte** packet:
* Bytes `0..4`: `"NXDND"` (`0x4E 0x58 0x44 0x4E 0x44`)
* Bytes `5..6`: **Source NXDN ID** (`uint16_t` big-endian, `1`–`65535`)
* Bytes `7..8`: **Destination TG / Unit ID** (`uint16_t` big-endian, `1`–`65535`)
* Byte `9`: **Flags byte**:
  * Bit `0x01`: `1` = Group Call, `0` = Unit-to-Unit (Private) Call
  * Bit `0x02`: `1` = Header (`VCALL`) or Trailer (`TX_REL`) control frame, `0` = Voice frame
* Bytes `10..42`: **33-byte raw NXDN air-interface frame** (identical to the 33-byte payload in `MMDVM_NXDN_DATA` `0x40`!).

*(Verify exact flag bit masks in `tmp_mmdvmhost_nxdn/NXDNNetwork.cpp` `write()` and `read()`.)*

---

## 5. Critical Implementation Traps to Verify Against `MMDVMHost`

1. **16-Bit NXDN IDs vs. 7-Digit DMR CCS7 IDs:**
   * Unlike P25 (which shares 7-digit CCS7 IDs with DMR), NXDN uses **16-bit IDs (`1`–`65535`)** for both Source Radio ID and Talkgroup ID.
   * Add a dedicated `nxdn_id` (`uint16_t`) setting in Hotspot Config (default `0` or mapped if configured) alongside the station callsign, and support optional `nxdn.csv` lookup (from RadioID.net) on SD card / LittleFS / online lookup so decoded 16-bit NXDN IDs resolve to operator callsigns and names!
2. **Header (`VCALL`) & Trailer (`TX_REL`) Framing on Network → RF:**
   * When a network transmission starts (first `NXDND` packet arrives), ensure a `VCALL` header frame is emitted to the modem first, followed by voice frames paced at **80 ms per frame**, gated by `nxdnSpace`.
   * When UDP packets stop arriving for `> 400 ms` (or when a `TX_REL` trailer arrives), ensure a `TX_REL` trailer frame (`0x40`) is sent to the modem so receiving NXDN radios unmute cleanly without a squelch tail.
3. **RAN (Radio Access Number) Filtering (`RF → Network`):**
   * Decode the 6-bit RAN from incoming SACCH/Layer 3 frames (`NXDNControl.cpp`). Accept all traffic when configured `nxdn_ran == 0`, otherwise filter by matching `nxdn_ran` (`1`–`63`).
4. **80 ms Jitter Buffer (`Network → RF`):**
   * Pre-buffer **2–3 frames (160–240 ms)** in a static ring buffer before starting RF TX so WiFi jitter does not cause audio dropouts.

---

## 6. `esp32_mmdvm_hotspot` Integration Deliverables

Implement the following cleanly, matching `src/mmdvm/mmdvm_ysf.*`, `src/web/pages/mode_ysf.h`, and `include/config.h`:

1. **NXDN Codec & Framing Library (`src/mmdvm/nxdn/`):**
   * Port `NXDNDefines.h`, `NXDNConvolution.*`, `NXDNCRC.*`, `NXDNLICH.*`, `NXDNSACCH.*`, `NXDNFACCH1.*`, and `NXDNLayer3.*` from `tmp_mmdvmhost_nxdn/` with zero dynamic heap allocations in hot paths.
2. **Core 1 Protocol Engine (`src/mmdvm/mmdvm_nxdn.h` & `src/mmdvm/mmdvm_nxdn.cpp`):**
   * State machine (`IDLE`, `RF_RX`, `NET_RX`), `WiFiUDP` reflector client (`NXDNP` 5s keepalive, `NXDNU` unlink, 43-byte `NXDND` pack/unpack), 80 ms paced static jitter buffer, and `MODES` dispatcher integration (`src/mmdvm/MODES.md`).
3. **Configuration (`include/config.h` & NVS / Config Export / Snapshots):**
Use code with caution.
• nxdn_enabled (bool, default false), nxdn_id (uint16_t, default 0), nxdn_reflector_host (string), nxdn_reflector_port (uint16_t, default 41400), nxdn_tg (uint16_t, default 10200), nxdn_ran (uint8_t, default 1), nxdn_self_only (bool, default false).
4. Core 0 User Lookup, Display, Web UI & MQTT Hooks:
	• Resolve decoded 16-bit SrcID via nxdn.csv (SD card / LittleFS / online RadioID NXDN API) asynchronously on Core 0, falling back to displaying NXDN ID <num>.
	• Push live call events (Callsign/ID, Name, Country/Flag, SrcID, DstTG, BER, Duration, RF/NET) to the dashboard ("On Air" & "Last 15 Calls"), OLED/TFT displays, and MQTT.
	• Replace the placeholder src/web/pages/mode_nxdn.h (and add src/web/handlers/ endpoints) with a full /mode-nxdn configuration & reflector status page matching /mode-ysf and /mode-dmr.

