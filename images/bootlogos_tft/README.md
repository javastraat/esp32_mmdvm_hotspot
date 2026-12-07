# TFT Colour Boot Logos

Colour boot screen images for the 1.9" TFT boards (LilyGO T-Display-S3 pinout), shown on boot
instead of the plain text splash. Each logo is a `.bin` (what the device reads) + a `.png`
preview (exactly what the TFT will show).

## Format

- 320×170, RGB565, run-length encoded — `"TL01"` magic, width/height, then `[count][colour lo][colour hi]` runs
- Only the top 150px is "safe": the bottom 20px is reserved for the version string and
  "Press 3x for recovery", drawn by the firmware on top of the logo
- Built from any source image by `tools/make_tft_logo.py` (see below) — see that script's header
  comment for the exact format

## Installing on a device

1. Open the device's web UI → System Admin → file browser
2. Upload the `.bin` file to the root of LittleFS
3. Click the monitor icon next to it to select it as the active boot logo
4. Reboot to see it

## Previewing before you install (`index.html`)

Open `index.html` through a local web server (not by double-clicking the file — browsers
block `fetch()` on `file://`):

```bash
cd images/bootlogos_tft
python3 -m http.server
# then open http://localhost:8000/
```

It reads `logos.json` and shows every logo that has both a `.bin` and a `.png` in this folder —
nothing is hardcoded. Click a card to download its `.bin`.

### Adding or removing a logo

`logos.json` is generated, not hand-edited. After adding/removing/renaming a `.bin`/`.png` pair
here, regenerate it:

```bash
python3 tools/update_bootlogo_tft_manifest.py
```

## Available Logos

| # | Preview | File |
|---|---------|------|
| 1 | <img src="bootlogo_tft_allstarlink.png" width="280" alt="bootlogo_tft_allstarlink"> | [bootlogo_tft_allstarlink.bin](bootlogo_tft_allstarlink.bin) |
| 2 | <img src="bootlogo_tft_brandmeister.png" width="280" alt="bootlogo_tft_brandmeister"> | [bootlogo_tft_brandmeister.bin](bootlogo_tft_brandmeister.bin) |
| 3 | <img src="bootlogo_tft_brandmeister1.png" width="280" alt="bootlogo_tft_brandmeister1"> | [bootlogo_tft_brandmeister1.bin](bootlogo_tft_brandmeister1.bin) |
| 4 | <img src="bootlogo_tft_dmr.png" width="280" alt="bootlogo_tft_dmr"> | [bootlogo_tft_dmr.bin](bootlogo_tft_dmr.bin) |
| 5 | <img src="bootlogo_tft_dmr1.png" width="280" alt="bootlogo_tft_dmr1"> | [bootlogo_tft_dmr1.bin](bootlogo_tft_dmr1.bin) |
| 6 | <img src="bootlogo_tft_dmr_brandmeister.png" width="280" alt="bootlogo_tft_dmr_brandmeister"> | [bootlogo_tft_dmr_brandmeister.bin](bootlogo_tft_dmr_brandmeister.bin) |
| 7 | <img src="bootlogo_tft_dpmr.png" width="280" alt="bootlogo_tft_dpmr"> | [bootlogo_tft_dpmr.bin](bootlogo_tft_dpmr.bin) |
| 8 | <img src="bootlogo_tft_dstar.png" width="280" alt="bootlogo_tft_dstar"> | [bootlogo_tft_dstar.bin](bootlogo_tft_dstar.bin) |
| 9 | <img src="bootlogo_tft_echolink.png" width="280" alt="bootlogo_tft_echolink"> | [bootlogo_tft_echolink.bin](bootlogo_tft_echolink.bin) |
| 10 | <img src="bootlogo_tft_esp32mmdvm.png" width="280" alt="bootlogo_tft_esp32mmdvm"> | [bootlogo_tft_esp32mmdvm.bin](bootlogo_tft_esp32mmdvm.bin) |
| 11 | <img src="bootlogo_tft_esp32mmdvm1.png" width="280" alt="bootlogo_tft_esp32mmdvm1"> | [bootlogo_tft_esp32mmdvm1.bin](bootlogo_tft_esp32mmdvm1.bin) |
| 12 | <img src="bootlogo_tft_espmmdvm.png" width="280" alt="bootlogo_tft_espmmdvm"> | [bootlogo_tft_espmmdvm.bin](bootlogo_tft_espmmdvm.bin) |
| 13 | <img src="bootlogo_tft_hamnet.png" width="280" alt="bootlogo_tft_hamnet"> | [bootlogo_tft_hamnet.bin](bootlogo_tft_hamnet.bin) |
| 14 | <img src="bootlogo_tft_irlp.png" width="280" alt="bootlogo_tft_irlp"> | [bootlogo_tft_irlp.bin](bootlogo_tft_irlp.bin) |
| 15 | <img src="bootlogo_tft_m17.png" width="280" alt="bootlogo_tft_m17"> | [bootlogo_tft_m17.bin](bootlogo_tft_m17.bin) |
| 16 | <img src="bootlogo_tft_mesh_networks.png" width="280" alt="bootlogo_tft_mesh_networks"> | [bootlogo_tft_mesh_networks.bin](bootlogo_tft_mesh_networks.bin) |
| 17 | <img src="bootlogo_tft_nxdn.png" width="280" alt="bootlogo_tft_nxdn"> | [bootlogo_tft_nxdn.bin](bootlogo_tft_nxdn.bin) |
| 18 | <img src="bootlogo_tft_ourlogo.png" width="280" alt="bootlogo_tft_ourlogo"> | [bootlogo_tft_ourlogo.bin](bootlogo_tft_ourlogo.bin) |
| 19 | <img src="bootlogo_tft_p25.png" width="280" alt="bootlogo_tft_p25"> | [bootlogo_tft_p25.bin](bootlogo_tft_p25.bin) |
| 20 | <img src="bootlogo_tft_wiresx.png" width="280" alt="bootlogo_tft_wiresx"> | [bootlogo_tft_wiresx.bin](bootlogo_tft_wiresx.bin) |
| 21 | <img src="bootlogo_tft_ysf.png" width="280" alt="bootlogo_tft_ysf"> | [bootlogo_tft_ysf.bin](bootlogo_tft_ysf.bin) |

This table is static — unlike `index.html`, it won't auto-update, so regenerate it (or ask for it
to be regenerated) after adding/removing logos. GitHub renders the images directly from this
folder, so it also works as a browsable catalogue on github.com without needing a local server.

## Making a new logo

```bash
python3 tools/make_tft_logo.py <source-image> <name> [--bg RRGGBB] [--fill]
```

- Writes `bootlogo_tft_<name>.bin` + `.png` into this folder
- Default mode fits the whole image into the 320×150 safe area, centred on a background colour
  (the image's top-left pixel, or `--bg`) — use this for an actual logo/emblem where nothing
  should be cropped
- `--fill` instead covers the full 320×170 (cropping evenly off the edges as needed) — use this
  for wide banner-style artwork that's meant to bleed off the sides
- Then run `update_bootlogo_tft_manifest.py` so the gallery picks it up

Flat, solid-colour artwork compresses much better than busy/gradient/photographic images —
a simple logo lands around 20-40KB, a noisy one can end up close to (or even past) the
108,800-byte raw size. Not a storage problem (TFT boards have 9.9MB of LittleFS), just affects
upload time.
