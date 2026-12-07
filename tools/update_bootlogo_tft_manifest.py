#!/usr/bin/env python3
#
# ESP32 MMDVM Hotspot
# Copyright (c) 2025-2026 PD2EMC and PD8JO - see LICENSE
#
# update_bootlogo_tft_manifest.py - Scans images/bootlogos_tft/ for bootlogo_tft_*.bin + .png
# pairs and writes logos.json, which the gallery page (index.html) reads to list them.
# Run this after adding/removing/renaming logos in that folder.

import json
import os

DIR = os.path.join(os.path.dirname(__file__), "..", "images", "bootlogos_tft")


def main():
    names = set()
    pngs, bins = set(), set()
    for f in os.listdir(DIR):
        base, ext = os.path.splitext(f)
        ext = ext.lower()
        if ext == ".png":
            pngs.add(base)
        elif ext == ".bin":
            bins.add(base)

    names = sorted(pngs & bins)
    out = os.path.join(DIR, "logos.json")
    with open(out, "w") as fp:
        json.dump(names, fp, indent=2)
        fp.write("\n")

    print(f"{out}: {len(names)} logo(s)")
    for n in names:
        print(" -", n)


if __name__ == "__main__":
    main()
