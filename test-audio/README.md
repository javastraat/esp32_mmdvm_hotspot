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

`NN` is the order, `CALL` the callsign that speaks the over.

## Hear it on your radio, step by step

You need: a computer with Python 3 (Mac and Linux have it; on Windows install it from python.org), the
project folder (download or `git clone` it), and the hotspot on the same network as the computer.

1. **Find your computer's IP address** (for example `192.168.1.20`).
   Mac: System Settings → Network. Windows: `ipconfig`. Linux: `ip addr`.
2. **Start the test reflector.** Open a terminal in the project folder and type one of the commands
   below (M17, P25, D-Star or YSF). It says `waiting for the hotspot`. If your computer asks to allow incoming network
   connections for Python, allow it.
3. **Link the hotspot to your computer.** In the hotspot's web page, switch to the same mode (M17, P25,
   D-Star or YSF) and link to your computer's IP address as shown below. The terminal says `linked`.
4. **Listen.** 5 seconds later the QSO starts:
   - **On your radio:** the hotspot sends every over out over its modem, like any reflector call. Set the
     radio to the hotspot's frequency, in the same mode (M17 with the hotspot's CAN, P25 with its NAC and
     talkgroup 10, D-Star in DV mode with the hotspot's callsign + module as RPT1,
     YSF in AMS or VW with DG-ID 00. Check that the radio is on simplex: a repeater shift makes it send on another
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

Each over arrives as its own call. The QSO starts 5 s after the hotspot links and repeats every 15 s
(`--again`), for 30 minutes (`--minutes`). Stop with Ctrl-C, then link the hotspot back to its normal reflector.
