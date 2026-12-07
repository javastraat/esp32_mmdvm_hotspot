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
