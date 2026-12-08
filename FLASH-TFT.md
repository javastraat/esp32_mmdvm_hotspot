# Flashing the official firmware on the 1.9" TFT hotspot

For the "ESP32 MMDVM Hotspot, 1.9" LCD" devices sold on AliExpress / eBay (ESP32-S3, colour TFT, rotary knob).
The official firmware has a build for this screen. This guide puts it on your device over USB.

> **ETH-Elite owners:** the [web flasher](https://javastraat.github.io/esp32_mmdvm_hotspot/) also installs the ETH-Elite
> firmware (choose *ETH-Elite*). The steps below are the same; you need no board preset afterwards, and the file is
> `factory_eth_elite.bin` instead of `factory_tft_commercial.bin`.
>
> **LilyGO T-Display-S3 owners (bare board, your own modem wiring):** use `factory_tft.bin` instead, and choose the
> *LilyGO T-Display-S3 + JumboSPOT* board preset in step 3.4 - that board has no rotary encoder and needs its own
> build, it is not interchangeable with the file below.

**Black screen?** That is the typical sign that the standard (OLED) firmware was installed, for example with the
"Update" button of the factory firmware. The hotspot still runs, but nothing drives the colour display.
Flashing the TFT build below fixes that.

> **Please read first**
> - Flashing **erases all settings** (WiFi, callsign, DMR ID, passwords). Write them down first.
> - Never use the "Update" button of the *factory* firmware: it installs the OLED build and the screen goes dark.
> - The TFT build is fully supported on this commercial board, with its own dedicated build (correct knob,
>   modem and screen pins out of the box). If something here does not match your device, please open an
>   issue: it helps the next person.

## What you need

- A USB-C **data** cable (some cables only charge).
- A computer with **Chrome or Edge** (the web flasher needs Web Serial; Firefox and Safari do not work).
- The firmware file: [firmware/factory_tft_commercial.bin](https://github.com/javastraat/esp32_mmdvm_hotspot/raw/main/firmware/factory_tft_commercial.bin)
  (about 2.7 MB, the complete image: bootloader, partition table and firmware).

## 1. Put the device in download mode

1. Unplug the USB cable.
2. Press and **hold the BOOT button**. According to the factory firmware this is GPIO 0, which on these
   devices is also the push button of the rotary knob.
3. Keep holding it, plug in the USB cable, then release.

The screen can stay dark: that is normal in download mode.

## 2. Flash it

### Option A: our web flasher (easiest)

Open <https://javastraat.github.io/esp32_mmdvm_hotspot/> in Chrome or Edge, click the install button, pick the
serial port and keep **Erase device** ticked. That's all: the page flashes the right file by itself.

### Option B: generic browser tool (esptool-js)

1. Open <https://espressif.github.io/esptool-js/> in Chrome or Edge.
2. Set the baud rate to **460800** and click **Connect**. Pick the serial port of the device
   (it may be called "USB JTAG/serial debug unit" or "USB Serial"; these boards use the chip's own USB, so it is
   `COMx` on Windows, `/dev/cu.usbmodem*` on a Mac and `/dev/ttyACM0` on Linux).
3. Under *Program*, set **Flash Address** to `0x0` and choose `factory_tft_commercial.bin`.
4. Tick **Erase all**. This is important: the factory firmware leaves data behind that fills the settings memory,
   and the new firmware would then not be able to save all its settings.
5. Click **Program** and wait until it says it is finished (about a minute).
6. Unplug and replug the USB cable (without holding BOOT).

### Option C: command line (esptool)

```
pip install esptool
esptool --chip esp32s3 erase-flash
esptool --chip esp32s3 --baud 460800 write-flash 0x0 factory_tft_commercial.bin
```

(With older esptool versions the commands are `esptool.py erase_flash` and `esptool.py write_flash`.)

## 3. First setup

1. The hotspot starts its own WiFi: connect to **`MMDVM-Setup`** (password `mmdvm1234`).
2. Open <http://192.168.4.1> and log in with `admin` / `pi-star`.
3. Home page, **First-time Setup** card: enter your callsign and DMR ID (later you can change them under **Settings → Hotspot Config**).
4. **Settings → Modem Settings**: this build already defaults to the right modem pins, rotary knob and screen
   rotation for this board. You can check that *Board preset* says **1.9" TFT hotspot (commercial board)**.
5. **Modes → DMR Mode**: tick **Enable DMR**, check the BrandMeister server and your hotspot password (from BrandMeister Selfcare, default `passw0rd`), then save.
6. **Last:** **Network → WiFi Config**: add your home WiFi and click **Save All & Reboot**. The hotspot leaves the `MMDVM-Setup` network and joins your WiFi, so reconnect your phone or computer to your home WiFi and open <http://esp32-mmdvm.local> (or the IP address shown on the screen). If it cannot join your WiFi, `MMDVM-Setup` comes back after a few attempts.

After the reboot the colour screen shows the hotspot and its IP address. If the picture is upside down, use *Rotate screen 180°* in the
TFT Display card on the home page.

From now on the **Firmware** page can update the device: it downloads the build for the TFT boards by itself.

## Troubleshooting

| Problem | What to try |
|---|---|
| The computer does not see a serial port | Another USB cable (data, not charge-only). Repeat step 1: hold BOOT *while* plugging in. |
| "Failed to connect" in the flasher | Lower the baud rate to 115200, repeat step 1. |
| Screen stays black after flashing | Check that you flashed `factory_tft_commercial.bin` (not the LilyGO or OLED build), and that the device is on your WiFi or reachable at `192.168.4.1`. |
| Settings do not stick | Flash again with **Erase all** ticked. |
| I want the original firmware back | See [Back to the factory firmware](#back-to-the-factory-firmware) below. |

## Back to the factory firmware

Did something go wrong, or do you simply want the original firmware of your device back? A fellow radio amateur
(PU2TQF) published a complete dump of the factory flash of this device. It is not made or supported by us, and we
cannot host it: download it from <https://github.com/fernandofatech/esp32-mmdvm-tft-firmware-fabrica/releases>
(`esp32-mmdvm-tft-20260801_DMR_BETA-fabrica-16MB.bin`), then flash it **at address `0x0`**, the same way as above
(Option B, with *Erase all* ticked, or):

```
esptool --chip esp32s3 erase-flash
esptool --chip esp32s3 write-flash 0 esp32-mmdvm-tft-20260801_DMR_BETA-fabrica-16MB.bin
```

Good to know before you do: the factory firmware sends a 3 second DMR test transmission at every boot on the
configured frequency, and its "Update" button installs the standard OLED firmware again (black screen).

## Credits

ESP32 MMDVM Hotspot by PD2EMC and PD8JO: <https://github.com/javastraat/esp32_mmdvm_hotspot>.
Free for licensed radio amateurs, see [LICENSE](LICENSE). The pin and display setup for this screen follows the
LilyGO T-Display-S3 (MIT), see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) and [HARDWARE.md](HARDWARE.md).

73!
