# Source of the modem firmware in `firmware/mmdvm/`

These files are **MMDVM_HS**, the firmware of the modem chip (STM32) on the hotspot board. It is not our work:

- Copyright (C) Jonathan Naylor (G4KLX), Andy Uribe (CA6JAU) and contributors, see the headers of the source files
- License: GNU General Public License v2.0 or later, full text in [LICENCE](LICENCE)
- Original source: https://github.com/juribeparada/MMDVM_HS
- All names, and the chip library that is in the files too: see [Credits](#credits)

## What we built and what we changed

### v1.6.6

`mmdvm_hs_hat_fw-v1.6.6.bin` (v1.6.6 20270101) is built on 2027-01-01 from commit
[`3a3a60d`](https://github.com/juribeparada/MMDVM_HS/tree/3a3a60d) with
[`mmdvm_hs-3a3a60d-pd2emc.patch`](mmdvm_hs-3a3a60d-pd2emc.patch). The patch is everything we changed:

- `version.h`: the date (the official one is 20261220) and the name text ("FW by CA6JAU, G4KLX, PD2EMC")
- `configs/MMDVM_HS_Hat.h`: `DISABLE_FREQ_CHECK` and `DISABLE_FREQ_BAN` are on

There are no LED versions of it: this firmware knows the command `MMDVM_SET_LIGHTS`, so the hotspot sets the LED (Modem LED on the
Modem Settings page).

### v1.6.1 and v1.5.2

The 18 files with version **v1.6.1 20260130** are built from commit
[`192cba3`](https://github.com/juribeparada/MMDVM_HS/tree/192cba3ecc092b3a3ccffc032dabc8604efd9c2a) with
[`mmdvm_hs-192cba3-pd2emc.patch`](mmdvm_hs-192cba3-pd2emc.patch) (2026-01-30, PD2EMC). The patch is everything we changed:

- `version.h`: version number, date and the name text ("FW by CA6JAU, G4KLX, PD2EMC")
- `configs/MMDVM_HS_Hat.h`: `DISABLE_FREQ_CHECK` and `DISABLE_FREQ_BAN` are on. This is only used for `mmdvm_hs_hat_fw.bin`
  and its two LED versions below

Two more files are built from the same commit and patch on 2026-12-31 (v1.6.1 **20261231**). They are `mmdvm_hs_hat_fw.bin` with a
quiet service LED, for hotspots in a see-through case:

- `mmdvm_hs_hat_fw-led-on.bin`: always on once the hotspot has started the modem (`CONSTANT_SRV_LED`)
- `mmdvm_hs_hat_fw-led-off.bin`: always off (`CONSTANT_SRV_LED_INVERTED`)
- Both: the mode LEDs do not blink while the modem scans (`QUIET_MODE_LEDS`), and the version text says "LED on" or "LED off"

On and off are as seen on the commercial 1.9" TFT board. On a board with the LED wired the other way round they are swapped.

`generic_gpio_fw152.bin` is v1.5.2 (20201108) by CA6JAU, commit
[`89daa20`](https://github.com/juribeparada/MMDVM_HS/tree/89daa20). It is the file of the original
[release v1.5.2](https://github.com/juribeparada/MMDVM_HS/releases/tag/v1.5.2), not built by us.

## Build it yourself

You need `git`, `make` and the Arm GNU Toolchain (`arm-none-eabi-gcc`; we used 15.3.Rel1).

```bash
git clone https://github.com/juribeparada/MMDVM_HS
cd MMDVM_HS
git checkout 192cba3
git submodule update --init
git apply /path/to/mmdvm_hs-192cba3-pd2emc.patch

cp configs/MMDVM_HS_Hat.h Config.h     # the config of your board, see the table
make clean
make                                   # result: bin/mmdvm_f1.bin
```

This is for v1.6.1. For v1.6.6 use commit `3a3a60d` and `mmdvm_hs-3a3a60d-pd2emc.patch`, with `configs/MMDVM_HS_Hat.h`.

For the files marked "USB" use `make bl` in place of `make`; the result is `bin/mmdvm_f1bl.bin`.

| File in `firmware/mmdvm/` | Config | |
|---|---|---|
| `mmdvm_hs_hat_fw.bin` | `MMDVM_HS_Hat.h` | |
| `mmdvm_hs_hat_fw-led-on.bin` | `MMDVM_HS_Hat-led-on.h` | |
| `mmdvm_hs_hat_fw-led-off.bin` | `MMDVM_HS_Hat-led-off.h` | |
| `mmdvm_hs_hat_fw-12mhz.bin` | `MMDVM_HS_Hat-12mhz.h` | |
| `mmdvm_hs_dual_hat_fw.bin` | `MMDVM_HS_Dual_Hat.h` | |
| `mmdvm_hs_dual_hat_fw-12mhz.bin` | `MMDVM_HS_Dual_Hat-12mhz.h` | |
| `zumspot_rpi_fw.bin` | `ZUMspot_RPi.h` | |
| `zumspot_duplex_fw.bin` | `ZUMspot_duplex.h` | |
| `zumspot_dualband_fw.bin` | `ZUMspot_dualband.h` | |
| `zumspot_libre_fw.bin` | `ZUMspot_Libre.h` | USB |
| `zumspot_usb_fw.bin` | `ZUMspot_USB.h` | USB |
| `nano_hotspot_fw.bin` | `Nano_hotSPOT.h` | |
| `nanodv_npi_fw.bin` | `NanoDV_NPI.h` | |
| `nanodv_usb_fw.bin` | `NanoDV_USB.h` | USB |
| `d2rg_mmdvm_hs.bin` | `D2RG_MMDVM_HS.h` | |
| `generic_gpio_fw.bin` | `generic_gpio.h` | |
| `generic_duplex_gpio_fw.bin` | `generic_duplex_gpio.h` | |
| `generic_duplex_usb_fw.bin` | `generic_duplex_usb.h` | USB |
| `skybridge_rpi_fw.bin` | `SkyBridge_RPi.h` | |
| `lonestar_usb_fw.bin` | `LoneStar_USB.h` | USB |

Checked on 2026-12-30: `mmdvm_hs_hat_fw.bin`, `mmdvm_hs_dual_hat_fw-12mhz.bin`, `nano_hotspot_fw.bin`,
`nanodv_npi_fw.bin` and `zumspot_usb_fw.bin`, built this way, are the same as the files here, byte for byte.
`mmdvm_hs_hat_fw-v1.6.6.bin` was checked the same way on 2027-01-01.

## Credits

**Copyright holders named in the source files:** Jonathan Naylor (G4KLX), Andy Uribe (CA6JAU), Colin Durbridge (G4EML),
Florian Wolters (DF2ET), Jim McLaughlin (KI6ZUM), Danilo (DB4PLE) and Mathis Schmieder (DB9MAT).

**Who made the changes between our v1.6.1 and v1.6.6** (from the history of MMDVM_HS, put together by G4KLX and CA6JAU):

| Who | What |
|---|---|
| Chipster (W0CHP) | Setting the LEDs at any time (`MMDVM_SET_LIGHTS`), RX and TX offsets for each mode, the receivers start again after a configuration, EuroNode board |
| Andy Taylor (MW0MWZ) | Speed of the display port, smaller firmware, flash size check, duplex Nano hotSPOT |
| Ivan Kasatenko (SkyWriter) | Transmit bits stay in step when two clock edges merge |
| DO2BBC | YSF start sync tolerance, high-linearity AGC on the Dual Hat |
| Jim Ancona, based on work of KD0OSS | M17 packets, clean M17 preamble |
| BG4TGO (Tom) | The COS LED goes out after a call in P25-only mode |
| radongc | Shorter P25 delay before transmitting |
| Clint Chance | Flushing the serial ports really waits until all is sent |
| KC1AWV, Mark Baseggio | Makefile for aarch64, build notes |

### The chip library in these files

The files also have parts of [STM32F10X_Lib](https://github.com/juribeparada/STM32F10X_Lib), the library for the STM32 chip. Its
parts have their own terms:

| Part | Copyright | Terms |
|---|---|---|
| Standard Peripheral Library V3.5.0 and device files | (C) 2011 STMicroelectronics | The notice of ST in the source files: as is, no liability. It names no license |
| CMSIS Cortex-M3 (`core_cm3.h`) | (C) 2009 ARM Limited | License of ARM, [`CMSIS/License.doc`](https://github.com/juribeparada/STM32F10X_Lib/tree/master/CMSIS) |
| Start-up code | Coocox (2009), changed by CA6JAU | No license in the file |
| USB library V4.0.0, only in the files marked "USB" | (C) 2012 STMicroelectronics | [MCD-ST Liberty SW License Agreement V2](http://www.st.com/software_license_agreement_liberty_v2) |
| Maple USB serial port, only in the files marked "USB" | (C) 2010 Perry Hung, (C) 2010-2012 LeafLabs LLC | MIT, text below. Came by way of STM32duino (Roger Clark) |

```
The MIT License

Copyright (c) 2010 Perry Hung.
Copyright (c) 2010, 2011, 2012 LeafLabs LLC.

Permission is hereby granted, free of charge, to any person
obtaining a copy of this software and associated documentation
files (the "Software"), to deal in the Software without
restriction, including without limitation the rights to use, copy,
modify, merge, publish, distribute, sublicense, and/or sell copies
of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be
included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS
BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN
ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```
