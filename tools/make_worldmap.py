#!/usr/bin/env python3
#
# ESP32 MMDVM Hotspot
# Copyright (c) 2025-2026 PD2EMC and PD8JO - see LICENSE
#
# make_worldmap.py - Generates:
#   - src/display/worldmap_data.h for the TFT call screen: a 1-bit world map (equirectangular,
#     land = 1) rasterised from Natural Earth land polygons, and a country table (country name,
#     as used by the DMR user database / web flags, -> label point)
#     and which country each land pixel belongs to (run-length encoded, ~2.6 KB), so the call screen
#     can draw soft borders and light up the country of the station on the air. From fernandofatech's
#     Community Edition fork (CE commit 228da23), all credit to him.
#   - src/web/include/worldmap_svg.h for the web Live View: one SVG path per country (ISO alpha-2
#     -> path), resolution-independent (vs. the TFT's small fixed-size bitmap). Drawing every
#     country's path together is both the land fill and the borders (a shared edge between two
#     countries reads as a line) - and lets one specific country be redrawn on top, highlighted,
#     while a call is in progress (the TFT does the same with its country pixels, see above).
#     Technique from fernandofatech's Community Edition fork
#     (github.com/fernandofatech/esp32-mmdvm-hotspot-ce), credited here and in live.h.
#   - images/worldmap_hd.json.gz: the same per-country paths from the sharper 50m dataset (coastlines
#     and borders are quite blocky at the 110m resolution once auto-zoom focuses on one country) -
#     ~10x bigger, so not embedded in the firmware. live.h fetches it directly from GitHub in the
#     browser (optional, best-effort, nothing to configure) and swaps it in if that succeeds;
#     otherwise the embedded 110m data already rendered stays as-is. Nothing is ever stored on the
#     device for this - only the viewer's browser needs it, not the ESP32.
#
# Data: Natural Earth (https://www.naturalearthdata.com), public domain.
# Download the three GeoJSON files once:
#   curl -LO https://raw.githubusercontent.com/nvkelso/natural-earth-vector/master/geojson/ne_110m_land.geojson
#   curl -LO https://raw.githubusercontent.com/nvkelso/natural-earth-vector/master/geojson/ne_50m_admin_0_countries.geojson
#   curl -LO https://raw.githubusercontent.com/nvkelso/natural-earth-vector/master/geojson/ne_110m_admin_0_countries.geojson
#
# Usage (from the repository root):
#   python3 tools/make_worldmap.py ne_110m_land.geojson ne_50m_admin_0_countries.geojson ne_110m_admin_0_countries.geojson
#
# Country names come from src/web/include/country_codes.h (name -> ISO code, used for the web flags),
# so the TFT finds the same country as the flag on the web page.

import gzip
import json
import os
import re
import sys

MAP_W, MAP_H = 188, 76            # pixels
LAT_TOP, LAT_BOTTOM = 85.0, -60.0  # latitude range shown (no Antarctica)
OUT = "src/display/worldmap_data.h"
SVG_OUT = "src/web/include/worldmap_svg.h"
HD_OUT = "images/worldmap_hd.json.gz"
FLAGS = "src/web/include/country_codes.h"
# x = lon (degrees), y = -lat (so north is up in SVG's y-down space). min-y = -LAT_TOP.
SVG_VIEWBOX = f"-180 {-LAT_TOP:.0f} 360 {LAT_TOP - LAT_BOTTOM:.0f}"

# Overseas territories that Natural Earth includes in another country (approximate centre, lat/lon)
EXTRA = {
    "BQ": (12.18, -68.25),   # Bonaire
    "CC": (-12.16, 96.87),   # Cocos (Keeling) Islands
    "CX": (-10.49, 105.62),  # Christmas Island
    "GF": (3.93, -53.13),    # French Guiana
    "GI": (36.14, -5.35),    # Gibraltar
    "GP": (16.25, -61.58),   # Guadeloupe
    "MQ": (14.64, -61.02),   # Martinique
    "RE": (-21.12, 55.54),   # Réunion
    "SJ": (78.22, 15.65),    # Svalbard
    "TK": (-9.20, -171.85),  # Tokelau
    "YT": (-12.83, 45.17),   # Mayotte
}


def rings(geometry):
    if geometry["type"] == "Polygon":
        yield from geometry["coordinates"]
    elif geometry["type"] == "MultiPolygon":
        for poly in geometry["coordinates"]:
            yield from poly


def rasterise(land_path):
    """Even-odd scanline fill of all land rings at pixel centres."""
    grid = [[0] * MAP_W for _ in range(MAP_H)]
    edges = []
    for feature in json.load(open(land_path))["features"]:
        for ring in rings(feature["geometry"]):
            pts = [((lon + 180.0) / 360.0 * MAP_W, (LAT_TOP - lat) / (LAT_TOP - LAT_BOTTOM) * MAP_H)
                   for lon, lat in ring]
            for (x1, y1), (x2, y2) in zip(pts, pts[1:] + pts[:1]):
                if y1 != y2:
                    edges.append((x1, y1, x2, y2))
    for row in range(MAP_H):
        yc = row + 0.5
        xs = sorted(x1 + (yc - y1) / (y2 - y1) * (x2 - x1)
                    for x1, y1, x2, y2 in edges if (y1 <= yc < y2) or (y2 <= yc < y1))
        for a, b in zip(xs[0::2], xs[1::2]):
            for col in range(max(0, int(a + 0.5)), min(MAP_W, int(b + 0.5))):
                grid[row][col] = 1
    return grid


def rasterise_countries(countries_path, land):
    """Country of every land pixel: the country polygon under the pixel centre; land pixels that no
    polygon covers (the land and country outlines differ a little) take the nearest country."""
    isos, grid = [], [[0] * MAP_W for _ in range(MAP_H)]
    for feature in json.load(open(countries_path))["features"]:
        p = feature["properties"]
        iso = p.get("ISO_A2_EH")
        if not iso or iso == "-99" or iso == "AQ":
            continue
        edges = []
        for ring in rings(feature["geometry"]):
            pts = [((lon + 180.0) / 360.0 * MAP_W, (LAT_TOP - lat) / (LAT_TOP - LAT_BOTTOM) * MAP_H)
                   for lon, lat in ring]
            for (x1, y1), (x2, y2) in zip(pts, pts[1:] + pts[:1]):
                if y1 != y2:
                    edges.append((x1, y1, x2, y2))
        if iso not in isos:
            isos.append(iso)
        cid = isos.index(iso) + 1
        for row in range(MAP_H):
            yc = row + 0.5
            xs = sorted(x1 + (yc - y1) / (y2 - y1) * (x2 - x1)
                        for x1, y1, x2, y2 in edges if (y1 <= yc < y2) or (y2 <= yc < y1))
            for a, b in zip(xs[0::2], xs[1::2]):
                for col in range(max(0, int(a + 0.5)), min(MAP_W, int(b + 0.5))):
                    if land[row][col]:
                        grid[row][col] = cid
    todo = [(r, c) for r in range(MAP_H) for c in range(MAP_W) if land[r][c] and not grid[r][c]]
    while todo:                                        # grow the countries into the uncovered land pixels
        nxt = []
        for r, c in todo:
            near = [grid[r + dr][(c + dc) % MAP_W] for dr, dc in ((0, -1), (0, 1), (-1, 0), (1, 0))
                    if 0 <= r + dr < MAP_H and grid[r + dr][(c + dc) % MAP_W]]
            (grid[r].__setitem__(c, near[0]) if near else nxt.append((r, c)))
        if len(nxt) == len(todo):
            break                                      # islands with no country at all stay plain land
        todo = nxt
    used = sorted({v for row in grid for v in row if v})
    remap = {old: i + 1 for i, old in enumerate(used)}
    grid = [[remap.get(v, 0) if v else 0 for v in row] for row in grid]
    stray = [(r, c) for r, c in todo]                  # land with no country: id 255 (plain land)
    for r, c in stray:
        grid[r][c] = 255
    return [isos[old - 1] for old in used], grid


def svg_country_paths(countries_path):
    """ISO alpha-2 -> one SVG path (evenodd fill, so lake-in-land holes punch out correctly
    regardless of polygon winding) covering that country's rings, in plain (lon, -lat) degrees.
    Two features sharing an ISO code (rare, disputed territories) are concatenated into one path."""
    paths = {}
    for feature in json.load(open(countries_path))["features"]:
        iso = feature["properties"].get("ISO_A2_EH")
        if not iso or iso in ("-99", "AQ"):
            continue   # "-99": no code of its own (disputed areas); AQ: Antarctica, cropped by the
                       # viewBox anyway (LAT_BOTTOM -60) - no point paying for 8+ KB nobody sees
        parts = []
        for ring in rings(feature["geometry"]):
            pts = [f"{lon:.2f},{-lat:.2f}" for lon, lat in ring]
            parts.append("M" + "L".join(pts) + "Z")
        if parts:
            paths[iso] = paths.get(iso, "") + "".join(parts)
    return paths


def country_positions(countries_path):
    pos = {}
    for feature in json.load(open(countries_path))["features"]:
        p = feature["properties"]
        iso = p.get("ISO_A2_EH")
        if iso and iso != "-99" and iso not in pos:
            pos[iso] = (p["LABEL_Y"], p["LABEL_X"])
    pos.update({k: v for k, v in EXTRA.items() if k not in pos})
    return pos


def write_svg_header(country_paths):
    """Web Live View map: one SVG path per country (ISO alpha-2 -> path), as a small script
    (`var countryPaths={...};`) stored gzipped in flash. The device serves it as /js/worldmap.js,
    still gzipped, with a "keep forever" cache header; the page links it as ?v=<hash of the
    content>, so a browser downloads it once and only again when the map itself changes.
    Caching idea from fernandofatech's Community Edition fork (his web/js/worldmap.js)."""
    import hashlib
    body = json.dumps(dict(sorted(country_paths.items())), separators=(",", ":"))
    js = f"var countryPaths={body};\n".encode()
    gz = gzip.compress(js, 9, mtime=0)          # mtime=0: same input -> same bytes
    digest = hashlib.sha1(js).hexdigest()[:8]
    out = []
    out.append("/*\n * worldmap_svg.h - GENERATED by tools/make_worldmap.py, do not edit by hand.\n"
               " *\n * World map from Natural Earth (public domain), https://www.naturalearthdata.com\n"
               " * - for the web Live View (src/web/pages/live.h). One SVG path per country (ISO\n"
               " * alpha-2 -> path); drawing them all together is both the land fill and the\n"
               " * borders, and one country can be redrawn on top, highlighted, while a call is in\n"
               " * progress. The TFT uses the same outlines for its map zoom (tft_display.cpp:\n"
               " * mzLoad(), drawZoomedMap()); the whole-world view there stays the small bitmap.\n"
               " * Technique from fernandofatech's Community Edition fork\n"
               " * (github.com/fernandofatech/esp32-mmdvm-hotspot-ce), credited here and in live.h.\n"
               " *\n * Stored as a gzipped script (`var countryPaths={...};`), served as /js/worldmap.js\n"
               " * with Content-Encoding: gzip and a one-year immutable cache; the page links it with\n"
               " * ?v=WORLDMAP_JS_HASH, so browsers fetch it again only when the map changes. Browser\n"
               " * caching of the map is also from Fernando's CE fork.\n */\n")
    out.append("#ifndef WORLDMAP_SVG_H\n#define WORLDMAP_SVG_H\n\n#include <stdint.h>\n#include <pgmspace.h>\n\n")
    out.append(f'#define WORLDMAP_SVG_VIEWBOX "{SVG_VIEWBOX}"\n')
    out.append(f'#define WORLDMAP_JS_HASH "{digest}"\n')
    out.append(f"#define WORLDMAP_JS_GZ_LEN {len(gz)}\n\n")
    out.append("// evenodd fill; coordinates are plain (lon, -lat) degrees, so a viewBox in degrees\n"
               f"// needs no further projection on the client. {len(js)} bytes raw, {len(gz)} gzipped.\n")
    out.append("inline const uint8_t WORLDMAP_JS_GZ[] PROGMEM = {   // inline: one copy, also used by the TFT map zoom\n")
    for i in range(0, len(gz), 20):
        out.append("  " + ",".join(f"0x{b:02x}" for b in gz[i:i + 20]) + ",\n")
    out.append("};\n\n#endif // WORLDMAP_SVG_H\n")
    open(SVG_OUT, "w", encoding="utf-8").write("".join(out))
    print(f"svg countries: {len(country_paths)} paths, {len(js)} bytes raw, {len(gz)} bytes gzip "
          f"-> written: {SVG_OUT}")


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__ or "usage: make_worldmap.py ne_110m_land.geojson ne_50m_admin_0_countries.geojson ne_110m_admin_0_countries.geojson")
    grid = rasterise(sys.argv[1])
    pos = country_positions(sys.argv[2])

    names = re.findall(r"'([^']+)':'([A-Z]{2})'", open(FLAGS, encoding="utf-8").read())
    table = {}
    for name, iso in names:
        if iso in pos:
            table[name.lower()] = (name, iso, pos[iso])
    missing = sorted({iso for _, iso in names if iso not in pos})
    entries = sorted(table.values(), key=lambda e: e[0].lower())

    row_bytes = (MAP_W + 7) // 8
    out = []
    out.append("/*\n * worldmap_data.h - GENERATED by tools/make_worldmap.py, do not edit by hand.\n"
               " *\n * World map and country positions from Natural Earth (public domain),\n"
               " * https://www.naturalearthdata.com - country names from src/web/include/country_codes.h\n */\n")
    out.append("#ifndef WORLDMAP_DATA_H\n#define WORLDMAP_DATA_H\n\n#include <stdint.h>\n")
    out.append(f"#define WORLDMAP_W {MAP_W}\n#define WORLDMAP_H {MAP_H}\n"
               f"#define WORLDMAP_LAT_TOP {LAT_TOP:.1f}f\n#define WORLDMAP_LAT_BOTTOM {LAT_BOTTOM:.1f}f\n"
               f"#define WORLDMAP_ROW_BYTES {row_bytes}\n\n")
    out.append("// 1 bit per pixel, MSB first, land = 1. Equirectangular: x = (lon+180)/360*W,\n"
               "// y = (LAT_TOP-lat)/(LAT_TOP-LAT_BOTTOM)*H\n")
    out.append(f"static const uint8_t WORLDMAP_BITS[{row_bytes * MAP_H}] = {{\n")
    for row in grid:
        bs = []
        for i in range(row_bytes):
            v = 0
            for b in range(8):
                c = i * 8 + b
                if c < MAP_W and row[c]:
                    v |= 0x80 >> b
            bs.append(f"0x{v:02X}")
        out.append("  " + ",".join(bs) + ",\n")
    out.append("};\n\n")
    cisos, cgrid = rasterise_countries(sys.argv[2], grid)
    # Countries smaller than a pixel (Belgium, Luxembourg, Malta...) get the land pixel under their label
    # point, taken from a neighbour that keeps at least 4, so they can still light up
    count = {}
    for row in cgrid:
        for v in row:
            count[v] = count.get(v, 0) + 1
    for iso in sorted({i for _, i in names}):
        if iso in cisos and count.get(cisos.index(iso) + 1) or iso not in pos:
            continue
        lat, lon = pos[iso]
        c, r = int((lon + 180.0) / 360.0 * MAP_W), int((LAT_TOP - lat) / (LAT_TOP - LAT_BOTTOM) * MAP_H)
        if not (0 <= r < MAP_H and 0 <= c < MAP_W) or not grid[r][c]:
            continue
        owner = cgrid[r][c]
        if owner == 255 or count.get(owner, 0) < 4 or len(cisos) >= 254:
            continue
        if iso not in cisos:
            cisos.append(iso)
        cgrid[r][c] = cisos.index(iso) + 1
        count[owner] -= 1
        count[cgrid[r][c]] = 1
    rle = []
    for row in cgrid:
        col = 0
        while col < MAP_W:
            v, n = row[col], 1
            while col + n < MAP_W and row[col + n] == v and n < 255:
                n += 1
            rle += [n, v]
            col += n
    out.append("// Country of each pixel, row by row, as [run length][country] pairs: 0 = sea, 1..N =\n"
               "// WORLDMAP_CISO[country - 1], 255 = land of no country. Draws the borders and lights up a country.\n")
    out.append(f"#define WORLDMAP_NCOUNTRY {len(cisos)}\n")
    out.append(f"static const char WORLDMAP_CISO[{len(cisos)}][3] = {{" + ",".join(f'"{i}"' for i in cisos) + "};\n")
    out.append(f"static const uint8_t WORLDMAP_CRLE[{len(rle)}] = {{\n")
    for i in range(0, len(rle), 32):
        out.append("  " + ",".join(str(v) for v in rle[i:i + 32]) + ",\n")
    out.append("};\n\n")
    out.append("// Country name (case-insensitive, sorted for binary search) -> label point, tenths of a degree\n")
    out.append("struct WorldmapCountry { const char *name; const char iso[3]; int16_t lat10; int16_t lon10; };\n")
    out.append(f"static const WorldmapCountry WORLDMAP_COUNTRIES[{len(entries)}] = {{\n")
    for name, iso, (lat, lon) in entries:
        esc = name.replace("\\", "\\\\").replace('"', '\\"')
        out.append(f'  {{"{esc}", "{iso}", {round(lat * 10)}, {round(lon * 10)}}},\n')
    out.append("};\n\n#endif // WORLDMAP_DATA_H\n")
    open(OUT, "w", encoding="utf-8").write("".join(out))

    country_paths = svg_country_paths(sys.argv[3])

    write_svg_header(country_paths)

    # Optional hi-res extra: same per-country paths, from the 50m dataset (already downloaded for
    # country_positions() above) instead of 110m - sharper once auto-zoom focuses on one country,
    # but ~10x bigger, so not embedded in the firmware; see the module docstring.
    hd_paths = svg_country_paths(sys.argv[2])
    hd_json = json.dumps(hd_paths, separators=(",", ":"))
    open(HD_OUT, "wb").write(gzip.compress(hd_json.encode(), 9))

    land = sum(map(sum, grid))
    print(f"map {MAP_W}x{MAP_H}: {land} land pixels ({100 * land / (MAP_W * MAP_H):.0f}%), "
          f"{row_bytes * MAP_H} bytes")
    print(f"country pixels: {len(cisos)} countries, {len(rle)} bytes run-length encoded")
    print(f"countries: {len(entries)} names, ISO codes without position: {missing or 'none'}")
    print(f"written: {OUT}")
    print(f"hi-res extra: {len(hd_paths)} paths, {len(hd_json)} bytes raw, "
          f"{os.path.getsize(HD_OUT)} bytes gzip -> written: {HD_OUT}")


if __name__ == "__main__":
    main()
