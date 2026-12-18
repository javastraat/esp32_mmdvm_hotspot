# Test audio for the web player

A podcast QSO between PD2EMC and PD8JO about the ESP32 MMDVM Hotspot (script: `podcast.txt` in the
project root), cut into its 65 overs.

| File | What |
|---|---|
| `podcast-pauses.mp3` | The whole QSO with 1.5 s between the overs. Listen to this to check where each over starts and ends. |
| `m17/NN_CALL.bit` | Each over as Codec 2 3200 (M17), 8 bytes per 20 ms |
| `p25/NN_CALL.imbe` | Each over as IMBE (P25), 11 bytes per 20 ms |
| `ysf/NN_CALL.ysf` | Each over as a YSF wide mode (VW) call: whole 120-byte frames, header to terminator, built like a Yaesu radio sends VW (`tools/test-reflector/make_ysf_vw.cpp`, from the P25 overs) |
| `dstar/NN_CALL.ambe` | Each over as D-Star voice (2400 bit/s MBE, coded with RadioFoundry's encoder), 9 bytes per 20 ms |
| `ysf-dn/NN_CALL.ysf` | Each over as a YSF normal mode (DN, V/D mode 2) call: whole 120-byte frames, header to terminator, the AMBE+2 frames of the DMR overs put into DN frames with fernandofatech's `ysf2dmr_codec` (`tools/test-reflector/make_ysf_dn.cpp`) |
| `nxdn/NN_CALL.nxdn` | Each over as an NXDN group call on TG 10, as an NXDN reflector sends it: the 33 data bytes of an `NXDND` packet per 80 ms (VCALL header, voice with the VCALL in the SACCH, TX_REL trailer), built with the hotspot's NXDN code (`tools/test-reflector/make_nxdn_voice.cpp`) from the AMBE+2 frames of the DMR overs. Made-up IDs: PD2EMC = 65001, PD8JO = 65002 |
| `dmr/NN_CALL.dmr` | Each over as a DMR group call on TG 9: whole 33-byte bursts of 60 ms (voice LC header, voice bursts A..F with the embedded LC, terminator), built with the hotspot's own DMR code (`tools/test-reflector/make_dmr_voice.cpp`). The voice is AMBE+2, coded with the encoder of VA3BPF's [dmr-vocoder](https://github.com/va3bpf/dmr-vocoder) (see below). PD2EMC = 2041152, PD8JO = 2040186 |

`NN` is the order, `CALL` the callsign that speaks the over.

## Hear it on your radio, step by step

You need: a computer with Python 3 (Mac and Linux have it; on Windows install it from python.org), the
project folder (download or `git clone` it), and the hotspot on the same network as the computer.

1. **Find your computer's IP address** (for example `192.168.1.20`).
   Mac: System Settings → Network. Windows: `ipconfig`. Linux: `ip addr`.
2. **Start the test reflector.** Open a terminal in the project folder and type one of the commands
   below (M17, P25, D-Star, YSF, DMR or NXDN). It says `waiting for the hotspot`. If your computer asks to allow incoming network
   connections for Python, allow it.
3. **Link the hotspot to your computer.** In the hotspot's web page, switch to the same mode (M17, P25,
   D-Star, YSF, DMR or NXDN) and link to your computer's IP address as shown below. The terminal says `linked`.
4. **Listen.** 5 seconds later the QSO starts:
   - **On your radio:** the hotspot sends every over out over its modem, like any reflector call. Set the
     radio to the hotspot's frequency, in the same mode (M17 with the hotspot's CAN, P25 with its NAC and
     talkgroup 10, D-Star in DV mode with the hotspot's callsign + module as RPT1,
     YSF in AMS or VW with DG-ID 00, DMR on the hotspot's colour code and timeslot 2 with TG 9 in the RX group
     list, NXDN on the hotspot's RAN with talkgroup 10. Check that the radio is on simplex: a repeater shift makes it send on another
     frequency).
   - **In the browser:** open `/player` on the hotspot (for example `http://192.168.1.50/player`).
5. **Stop** with Ctrl-C in the terminal, then link the hotspot back to your normal reflector.

## Play it to a hotspot

Run the test reflector on your computer, then link the hotspot to it and open `/player` on the hotspot.

M17:

```
python3 tools/test-reflector/qso_reflector.py m17 test-audio/m17
```
Link: reflector `M17-TST`, module `C`, host = your computer's IP, port `17000`.

P25 (P25 has DMR IDs instead of callsigns):

```
python3 tools/test-reflector/qso_reflector.py p25 test-audio/p25 --tg 10 --id PD2EMC=2041152 --id PD8JO=2040186
```
Link: talkgroup `10`, host = your computer's IP, port `41000`. Add `--enc` to send the calls as encrypted:
the player must then stay silent.

YSF (wide mode, VW):

```
python3 tools/test-reflector/qso_reflector.py ysf test-audio/ysf
```
Link on the YSF page: a host typed by hand, your computer's IP, port `42000`. Listen with the radio in AMS (or VW),
DG-ID 00. `--record FILE --no-play` makes the test reflector record what your own radio sends instead (how the YSF
files were checked against a real Yaesu).

D-Star (DExtra, like an XRF reflector):

```
python3 tools/test-reflector/qso_reflector.py dstar test-audio/dstar
```
Link on the D-Star page: **Link to** `XRFTST`, module `C`, **Own host** = your computer's IP, then **Link**.
(XRFTST is not a real reflector, so nothing else can answer. Don't use a real name like XRF999: the own host
wins, but the name shows in the logs and on the radio.) The own host is saved with the reflector; linking a
reflector from the list, or Unlink, takes it away again.

YSF normal mode (DN): the same, with the DN folder:

```
python3 tools/test-reflector/qso_reflector.py ysf test-audio/ysf-dn
```
Listen with the radio in AMS (or DN), DG-ID 00.

DMR (Homebrew / MMDVM, like a BrandMeister master):

```
python3 tools/test-reflector/qso_reflector.py dmr test-audio/dmr --tg 9 --id PD2EMC=2041152 --id PD8JO=2040186
```
On the DMR page, **first note your BrandMeister server, port and password**: you need them to go back. Then set
the server to your computer's IP, port `62031`, any password, and save. The calls come on timeslot 2
(`--slot 1` for TS1). Afterwards put the BrandMeister server, port and password back.

NXDN (like an NXDN reflector):

```
python3 tools/test-reflector/qso_reflector.py nxdn test-audio/nxdn --id PD2EMC=65001 --id PD8JO=65002
```
Link on the NXDN page: talkgroup `10`, host = your computer's IP, port `41400`. NXDN has 16-bit IDs, so the two
IDs are made up: the hotspot may show a real station's name for them.

The DMR voice was coded with VA3BPF's encoder (from dmr-vocoder, `c/test/ambe_cli.c`), the bursts built with the
hotspot's code. To make them again: build both, then per over (`NN_CALL.raw` = 8 kHz 16-bit mono PCM of the over):

```
ambe_cli enc NN_CALL.raw NN_CALL.ambe
make_dmr_voice make NN_CALL.ambe <DMR ID> 9 test-audio/dmr/NN_CALL.dmr
make_ysf_dn make NN_CALL.ambe CALL test-audio/ysf-dn/NN_CALL.ysf
make_nxdn_voice make NN_CALL.ambe <NXDN ID> 10 test-audio/nxdn/NN_CALL.nxdn
```
(Build lines in `tools/test-reflector/make_dmr_voice.cpp`, `make_ysf_dn.cpp`, `make_nxdn_voice.cpp` and dmr-vocoder's
`c/build.sh`.
`check` reads a file back as the web player does.)

Each over arrives as its own call. The QSO starts 5 s after the hotspot links and repeats every 15 s
(`--again`), for 30 minutes (`--minutes`). Stop with Ctrl-C, then link the hotspot back to its normal reflector.
