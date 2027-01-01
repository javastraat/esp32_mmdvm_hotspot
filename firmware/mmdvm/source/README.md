# Source of the modem firmware in `firmware/mmdvm/`

These files are **MMDVM_HS**, the firmware of the modem chip (STM32) on the hotspot board. It is not our work:

- Copyright (C) Jonathan Naylor (G4KLX), Andy Uribe (CA6JAU) and contributors, see the headers of the source files
- License: GNU General Public License v2.0 or later, full text in [LICENCE](LICENCE)
- Original source: https://github.com/juribeparada/MMDVM_HS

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
