#!/usr/bin/env python3
#
# ESP32 MMDVM Hotspot
# Copyright (c) 2025-2026 PD2EMC and PD8JO - see LICENSE
#
# make_tft_logo.py - Converts an image into a colour boot logo for TFT boards (320x170).
#
# Usage (from the repository root):
#   python3 tools/make_tft_logo.py <image> <name> [--bg RRGGBB] [--fill]
# Writes:
#   images/bootlogos_tft/bootlogo_tft_<name>.bin   the logo for the hotspot
#   images/bootlogos_tft/bootlogo_tft_<name>.png   preview (exactly what the TFT shows)
#
# The image is scaled to fit 320x150 (the bottom 20 px show the version / recovery line) and centred
# on a background colour: by default the colour of the image's top-left pixel, or --bg. --fill scales
# to cover the whole 320x170 instead (parts of the image may be cut off).
#
# Install: upload the .bin to LittleFS (file browser), click the monitor icon, reboot.
#
# File format (little-endian):
#   "TL01"  magic
#   uint16  width (320), uint16 height (170)
#   RGB565 pixels, row by row, run-length encoded as [count 1..255][colour low byte][colour high byte]
# Needs: Pillow.

import argparse
import os
import struct

from PIL import Image

W, H = 320, 170
LOGO_AREA_H = 150          # bottom 20 px: version + "Press 3x for recovery"
MAX_BYTES = 120000         # the firmware only loads smaller files (loadTftLogo() in tft_display.cpp)
# Too big? Drop the lowest colour bits until it fits (fewer colours = longer runs). Same steps as the
# Boot Screen Maker in the web interface.
MASKS = [0xFFFF, 0xF7DE, 0xE79C, 0xC718, 0x8610]
OUT_DIR = "images/bootlogos_tft"


def rgb565(r, g, b):
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)


def rle(pixels):
    out = bytearray()
    i = 0
    while i < len(pixels):
        c = pixels[i]
        n = 1
        while i + n < len(pixels) and pixels[i + n] == c and n < 255:
            n += 1
        out += bytes([n, c & 0xFF, c >> 8])
        i += n
    return out


def main():
    ap = argparse.ArgumentParser(description="Make a colour TFT boot logo (320x170, RLE RGB565)")
    ap.add_argument("image")
    ap.add_argument("name", help="short name, e.g. brandmeister → bootlogo_tft_brandmeister.bin")
    ap.add_argument("--bg", help="background colour RRGGBB (default: top-left pixel of the image)")
    ap.add_argument("--fill", action="store_true", help="cover the whole screen (may crop)")
    args = ap.parse_args()

    src = Image.open(args.image).convert("RGB")
    bg = tuple(int(args.bg[i:i + 2], 16) for i in (0, 2, 4)) if args.bg else src.getpixel((0, 0))

    canvas = Image.new("RGB", (W, H), bg)
    if args.fill:
        scale = max(W / src.width, H / src.height)
        img = src.resize((round(src.width * scale), round(src.height * scale)), Image.LANCZOS)
        canvas.paste(img, ((W - img.width) // 2, (H - img.height) // 2))
    else:
        scale = min(W / src.width, LOGO_AREA_H / src.height)
        img = src.resize((round(src.width * scale), round(src.height * scale)), Image.LANCZOS)
        canvas.paste(img, ((W - img.width) // 2, (LOGO_AREA_H - img.height) // 2))

    full = [rgb565(r, g, b) for r, g, b in canvas.getdata()]
    for mask in MASKS:
        pixels = [p & mask for p in full]
        data = b"TL01" + struct.pack("<HH", W, H) + rle(pixels)
        if len(data) < MAX_BYTES:
            break
    if len(data) >= MAX_BYTES:
        raise SystemExit(f"too much detail: {len(data)} bytes even with fewer colours (max {MAX_BYTES - 1})")
    if mask != 0xFFFF:
        print(f"note: fewer colour bits (mask {mask:04X}) to stay under {MAX_BYTES} bytes")

    os.makedirs(OUT_DIR, exist_ok=True)
    base = os.path.join(OUT_DIR, "bootlogo_tft_" + args.name)
    open(base + ".bin", "wb").write(data)
    # preview with the RGB565 colours the panel really shows
    prev = Image.new("RGB", (W, H))
    prev.putdata([(((p >> 11) & 31) * 255 // 31, ((p >> 5) & 63) * 255 // 63, (p & 31) * 255 // 31) for p in pixels])
    prev.save(base + ".png")
    print(f"{base}.bin: {len(data)} bytes (raw would be {W * H * 2}), preview {base}.png")


if __name__ == "__main__":
    main()
