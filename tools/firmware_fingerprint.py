#!/usr/bin/env python3
#
# ESP32 MMDVM Hotspot
# Copyright (c) 2025-2026 PD2EMC and PD8JO - see LICENSE
#
# firmware_fingerprint.py - Looks inside an ESP32 firmware file and tells who built it and whether it
# contains this project's code. Works offline on an app image (firmware.bin) or a full flash dump
# (4/8/16 MB, e.g. read with esptool read_flash). Reads only; changes nothing.
#
# Usage:
#   python3 tools/firmware_fingerprint.py suspect.bin
#   python3 tools/firmware_fingerprint.py suspect.bin --reference .pio/build/eth-elite/firmware.bin
#   python3 tools/firmware_fingerprint.py suspect.bin --reference https://example.org/firmware.bin
#   python3 tools/firmware_fingerprint.py suspect.bin --versions       (which upstream release was copied)
#   python3 tools/firmware_fingerprint.py suspect.bin --versions ce    (... of the Community Edition releases)
#   python3 tools/firmware_fingerprint.py suspect.bin --versions all   (both)
#   (other files - text, PDF - are refused; --force analyses them anyway)
#
# Report:
#   1. Builder traces: user names and project folders from source paths the compiler leaves behind
#      (C:\Users\<name>\..., /home/<name>/..., /Users/<name>/...), Arduino core / ESP-IDF version,
#      Arduino IDE or PlatformIO, the app descriptor(s), the date the sketch itself was compiled.
#   2. Identity: version-like strings, URLs, e-mail addresses, web pages, IP addresses (not from
#      server lists).
#   3. Our fingerprints: strings that only this project puts in its firmware, with a verdict, and a
#      check whether the author credits are still there.
#   4. Known copies: markers of copies we have seen before (seller name, test server, build folder).
#   5. Log tags: every "[Tag]" log prefix in the file; with --reference, the ones our build does not have
#      (what the other party added).
#   6. With --reference (a file or a web link): distinctive strings of our own build (log lines, web
#      texts, API routes) that also appear in the suspect file.
#   7. With --versions: every firmware/update.bin ever committed to this git repository is compared with
#      the file; the closest one is the release it was most likely made from (needs git, ~30 seconds).
#      With --versions ce: the same for every GitHub release of the Community Edition (CE, Fernando's
#      fork), which is based on our code. Needs internet; downloads are kept in ~/.cache/firmware_fingerprint
#      so only new releases are downloaded next time. --versions all: upstream and CE, and which is closer.
#
# Note: two unrelated Arduino ESP32 builds share thousands of framework strings, so only the project's
# own texts count as evidence, never framework or library strings.

import argparse
import json
import os
import re
import struct
import subprocess
import sys
import urllib.request
from collections import Counter

# Strings only this firmware contains. "strong" = one match is already a clear sign; "weak" = common
# words that only count together with others.
# Author credits: missing while our code is there = credits removed.
CREDITS = ["PD2EMC", "PD8JO", "pd8jo.nl", "einstein.amsterdam"]

# Markers of copies we have already seen (evidence/), to recognise the same source again.
KNOWN_COPIES = [
    ("fpvgame.online",   "eBay/JumboSpot seller: footer link and test DMR server (2026-12)"),
    ("by JumboSpot",     "eBay/JumboSpot seller: footer copyright replacing the upstream one"),
    ("[DMR-TEST]",       "eBay/JumboSpot seller: DMR test transmission at every boot"),
    ("3.3.3-cn",         "eBay/JumboSpot seller: Arduino core from Espressif's China mirror"),
    ("esp32_mmdvm_hotspot-tft", "eBay/JumboSpot seller: build folder F:\\esp32_mmdvm\\esp32_mmdvm_hotspot-tft"),
    ("ESP-DMR-HOTSPOT",  "TNYSPOT (user 'mz'): separate project, not upstream - for reference"),
    ("User-Agent: esp32-mmdvm-hotspot-ce", "Community Edition (Fernando's fork, credits kept) - not a copy"),
]

FINGERPRINTS = [
    ("strong", "MMDVM-Setup",                      "setup access point name"),
    ("strong", "mmdvm1234",                        "setup access point password"),
    ("strong", "esp32_mmdvm_hotspot",              "project name / repository"),
    ("strong", "javastraat",                       "GitHub account of the project"),
    ("strong", "einstein.amsterdam",               "project author's website"),
    ("strong", "Amateur Radio Non-Commercial",     "license text"),
    ("strong", "[MODEM Task]",                     "log tag"),
    ("weak",   "[DAPNET Task]",                    "log tag (generic name)"),
    ("weak",   "[POCSAG Task]",                    "log tag (generic name)"),
    ("strong", "[OLED Task]",                      "log tag"),
    ("strong", "[Setup] Firmware version",         "boot log line"),
    ("strong", "/api/save-espnow-sender",          "web API route"),
    ("strong", "/api/snapshots/list",              "web API route (config snapshots)"),
    ("strong", "service-espnow",                   "web page route"),
    ("strong", "Forward BrandMeister to the mesh", "web page text"),
    ("strong", "_ESP32_BETA",                      "version suffix of beta builds"),
    ("strong", "JumboSPOT",                        "board profile name"),
    ("strong", "ESP32 MMDVM Web Server - Modular RTOS", "boot banner"),
    ("strong", "E4:B3:23:F1:42:B4",                "default ESP-NOW receiver MAC (config.h)"),
    ("strong", "dmr-database.github.io",           "author's DMR Database link"),
    ("strong", "factory-setup.bin",                "OTA / factory file name on the upstream GitHub"),
    ("strong", "bootlogos.zip",                    "boot logo pack on the upstream GitHub"),
    ("weak",   "version_beta.txt",                 "OTA beta version file name"),
    ("weak",   "footer-links",                     "web footer CSS class"),
    ("weak",   "PD2EMC",                           "author callsign"),
    ("weak",   "PD8JO",                            "co-author callsign"),
    ("weak",   "esp32-mmdvm",                      "default host name"),
    ("weak",   "[DMR Task]",                       "log tag"),
    ("weak",   "[NTP Task]",                       "log tag"),
    ("weak",   "[MESH]",                           "log tag"),
    ("weak",   "WRONG PASSWORD",                   "DMR status text"),
    ("weak",   "UniversalMesh",                    "mesh library (PD8JO), also used by others"),
]

APP_DESC_MAGIC = struct.pack("<I", 0xABCD5432)

# Community Edition: Fernando's fork of this project, published as GitHub releases
CE_REPO = "fernandofatech/esp32-mmdvm-hotspot-ce"
CE_ASSET = "tdisplay-s3-app.bin"   # in every CE release; the texts are the same for every board
CACHE_DIR = os.path.join(os.path.expanduser("~"), ".cache", "firmware_fingerprint")


def extract_strings(data, min_len=5):
    """Printable ASCII runs, like the Unix 'strings' tool."""
    return [m.group().decode("ascii") for m in re.finditer(rb"[\x20-\x7e]{%d,}" % min_len, data)]


def app_descriptors(data):
    """ESP-IDF app descriptors (esp_app_desc_t): version, project name, build time, IDF version.
    In Arduino builds the project name is often 'arduino-lib-builder' (the core's, not the sketch's)."""
    found = []
    pos = data.find(APP_DESC_MAGIC)
    while pos != -1:
        def field(off, n):
            return data[pos + off:pos + off + n].split(b"\0")[0].decode("ascii", "replace")
        found.append((pos, field(16, 32), field(48, 32), field(80, 16), field(96, 16), field(112, 32)))
        pos = data.find(APP_DESC_MAGIC, pos + 4)
    return found


def sketch_build_dates(data):
    """__DATE__ " " __TIME__ pairs ("Oct 16 2026", "01:50:42") outside the app descriptor: the moment the
    sketch (or a library) was compiled. Pairs followed by a git hash belong to the Wi-Fi/PHY libraries."""
    found = []
    rx = re.compile(rb"(?:(\d\d:\d\d:\d\d)\0+)?([A-Z][a-z]{2} [ \d]\d \d{4})\0+(\d\d:\d\d:\d\d)?")
    desc = [p for p, *_ in app_descriptors(data)]
    for m in rx.finditer(data):
        if not (m.group(1) or m.group(3)) or any(0 <= m.start() - p < 256 for p in desc):
            continue
        if re.match(rb"\0*[0-9a-f]{8}\0", data[m.end():m.end() + 12]):
            continue
        found.append(f"{m.group(2).decode()} {(m.group(3) or m.group(1)).decode()}")
    return list(dict.fromkeys(found))


def distinctive(s):
    """A project's own text: log lines, web page code, API routes (not framework or library strings)."""
    if len(s) < 14 or re.search(r"[\\/](esp-idf|IDF|components|packages|framework-)", s):
        return False
    return bool(re.match(r"\s*\[[A-Za-z][\w\- ]{1,24}\]", s) or "/api/" in s
                or re.search(r"<(div|span|h[1-4]|label|button|p|input|option|script)[ >]", s))


def download(url):
    """Fetch a URL (firmware file or GitHub API) and return the bytes."""
    req = urllib.request.Request(url, headers={"User-Agent": "firmware_fingerprint"})
    with urllib.request.urlopen(req, timeout=60) as r:
        return r.read()


def similarity(theirs, blob):
    """(Jaccard similarity, shared count) of the distinctive strings of a firmware blob and the suspect."""
    ours = {s for s in extract_strings(blob) if distinctive(s)}
    union = ours | theirs
    return (len(ours & theirs) / len(union) if union else 0.0), len(ours & theirs)


def our_versions(theirs):
    """Compare with every firmware/update.bin in this git repository. Returns a list of
    (similarity, shared, date, version, commit), best first; similarity = Jaccard of distinctive strings."""
    repo = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    log = subprocess.run(["git", "-C", repo, "log", "--format=%h %as", "--", "firmware/update.bin"],
                         capture_output=True, text=True)
    if log.returncode:
        return None
    res = []
    for line in log.stdout.split("\n"):
        if not line.strip():
            continue
        commit, date = line.split()
        blob = subprocess.run(["git", "-C", repo, "show", f"{commit}:firmware/update.bin"],
                              capture_output=True).stdout
        if not blob:
            continue
        ver = next((x for x in extract_strings(blob) if re.fullmatch(r"\d{8}_ESP32(_BETA)?", x)), "?")
        res.append((*similarity(theirs, blob), date, ver, commit))
    return sorted(res, key=lambda r: (-r[0], r[2]))   # best first; on a tie the oldest commit


def ce_versions(theirs):
    """Compare with the app image of every Community Edition GitHub release (cached in CACHE_DIR).
    Same tuples as our_versions, with the release tag as version and the file name as last field."""
    releases, page = [], 1
    try:
        while True:
            batch = json.loads(download(f"https://api.github.com/repos/{CE_REPO}/releases?per_page=100&page={page}"))
            releases += batch
            if len(batch) < 100:
                break
            page += 1
    except Exception as e:
        print(f"  could not read the CE release list: {e}")
        return None
    os.makedirs(CACHE_DIR, exist_ok=True)
    res, new = [], 0
    for rel in releases:
        apps = [a for a in rel.get("assets", []) if a["name"].endswith("-app.bin")]
        asset = next((a for a in apps if a["name"] == CE_ASSET), apps[0] if apps else None)
        if not asset:
            continue
        tag = rel["tag_name"]
        path = os.path.join(CACHE_DIR, re.sub(r"[^\w.-]", "_", f"ce-{tag}-{asset['name']}"))
        if not os.path.exists(path):
            try:
                blob = download(asset["browser_download_url"])
            except Exception as e:
                print(f"  {tag}: download failed ({e}), skipped")
                continue
            with open(path + ".part", "wb") as f:
                f.write(blob)
            os.replace(path + ".part", path)
            new += 1
        with open(path, "rb") as f:
            blob = f.read()
        res.append((*similarity(theirs, blob), rel.get("published_at") or "", tag, asset["name"]))
    if new:
        print(f"  ({new} new CE release(s) downloaded to {CACHE_DIR})")
    return sorted(res, key=lambda r: (-r[0], r[2]))


def print_versions(res, name, what):
    """Top matches of one source; returns (similarity, tied versions) of the best, or None."""
    if not res:
        print(f"  no {name} releases to compare")
        return None
    for sim, shared, date, ver, ref in res[:5]:
        print(f"  {100 * sim:5.1f} %  {ver:20} {what} {date[:10]} ({ref}), {shared} texts shared")
    newest, oldest = max(res, key=lambda r: r[2]), min(res, key=lambda r: r[2])
    print(f"  For comparison: newest {newest[3]} {100 * newest[0]:.1f} %, "
          f"oldest {oldest[3]} {100 * oldest[0]:.1f} % ({len(res)} releases compared)")
    # Releases whose texts did not change score the same: report them as a range
    tied = sorted({r[3] for r in res if r[0] == res[0][0]})
    if len(tied) > 1:
        print(f"  {len(tied)} releases score the same ({tied[0]} to {tied[-1]}): "
              "their texts did not change between them")
    return (res[0][0], tied)


def builder_traces(strings):
    users, projects, cores, tools = Counter(), Counter(), set(), set()
    win_user = re.compile(r"[A-Za-z]:[\\/]+Users[\\/]+([^\\/]+)[\\/]", re.I)
    nix_user = re.compile(r"/(?:home|Users)/([^/\s]+)/")
    # Sketch / project folder on Linux/macOS: the folder that holds src/, .pio/ or the .ino
    nix_proj = re.compile(r"/(?:home|Users)/[^/]+/(?:[^/]+/)*?([^/]+)/(?:src|\.pio|[^/]+\.ino)")
    core_ver = re.compile(r"packages[\\/]esp32[\\/]hardware[\\/]esp32[\\/](\d+\.\d+\.\d+(?:-\w+)?)")
    # Any Windows source path outside the Arduino/IDF install: its folder up to src\ (or the .ino)
    win_src = re.compile(r"([A-Za-z]:\\(?:[^\\:*?\"<>|]+\\)+?)(?:src\\|[^\\]+\.ino\b)")
    for s in strings:
        for rx in (win_user, nix_user):
            for m in rx.finditer(s):
                users[m.group(1)] += 1
        for m in nix_proj.finditer(s):
            if "packages" not in s and "framework-" not in m.group(1):
                projects[m.group(1)] += 1
        for m in win_src.finditer(s):
            folder = m.group(1).rstrip("\\")
            if not re.search(r"Arduino15|AppData|\\libraries\\|esp-idf|\\IDF\\", folder, re.I):
                projects[folder] += 1
        for m in core_ver.finditer(s):
            cores.add("Arduino ESP32 core " + m.group(1))
        if "Arduino15" in s:
            tools.add("Arduino IDE (Arduino15 package folder)")
        if ".platformio" in s or "framework-arduinoespressif32" in s:
            tools.add("PlatformIO")
    return users, projects, cores, tools


def identity(strings):
    # URLs without trailing punctuation from the surrounding text: ) ] . , ; : ` ' "
    urls = Counter(m.group().rstrip(")].,;:`'\"") for s in strings
                   for m in re.finditer(r"https?://[^\s\"'<>`]{4,200}", s))
    # E-mail addresses; the TLD must end at a word boundary (no "x.comNoise"), library authors skipped
    lib_mail = ("zx2c4.com", "espressif.com", "arduino.cc", "gnu.org", "openssl.org")
    mails = Counter(m.group() for s in strings
                    for m in re.finditer(r"[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[a-z]{2,6}(?![A-Za-z])", s)
                    if not any(x in m.group().lower() for x in lib_mail))
    pages = Counter(m.group() for s in strings for m in re.finditer(r"/[\w\-]+\.html?\b", s))
    ip_rx = r"\b(?:\d{1,3}\.){3}\d{1,3}\b"
    # IP addresses on their own, but not from server lists (lines with ';' such as the YSF reflector list)
    ips = Counter(m.group() for s in strings if ";" not in s for m in re.finditer(ip_rx, s))
    versions = Counter(s.strip() for s in strings
                       if re.search(r"(\d{8}[-_]|\bv?\d+\.\d+\.\d+[a-z]?\b)", s) and len(s) < 60
                       and ";" not in s and not re.fullmatch(ip_rx, s.strip())
                       and re.match(r"\s*[A-Za-z0-9]", s)
                       and not re.search(r"[\\/=]|esp-idf|IDF|lwip|mbedtls|%", s, re.I))
    # Skip common framework / library domains
    noise = ("espressif", "arduino.cc", "github.com/espressif", "w3.org", "mozilla", "apache.org",
             "schema", "xmlsoap", "letsencrypt", "digicert", "openssl")
    urls = Counter({u: n for u, n in urls.items() if not any(x in u.lower() for x in noise)})
    return urls, mails, pages, versions, ips


def reference_overlap(ref_strings, strings):
    """Distinctive strings of our own build (log lines, web texts, routes) found in the suspect."""
    ours = {s for s in ref_strings if distinctive(s)}
    theirs = set(strings)
    return ours, sorted(ours & theirs, key=len, reverse=True)


def main():
    ap = argparse.ArgumentParser(
        formatter_class=argparse.RawDescriptionHelpFormatter,
        description="""\
Who built this ESP32 firmware, and does it contain the code of ESP32 MMDVM Hotspot?

"Upstream" below means the original project: ESP32 MMDVM Hotspot by PD2EMC / PD8JO
(github.com/javastraat/esp32_mmdvm_hotspot). The Community Edition (CE) is a fork of it
(github.com/fernandofatech/esp32-mmdvm-hotspot-ce).

Reads the file only and changes nothing. It reports:
  1. Builder traces: user names and project folders that the compiler leaves in the
     file (C:\\Users\\<name>\\..., /home/<name>/...), toolchain, sketch build date.
  2. Identity: version strings, URLs, e-mail addresses, web pages, IP addresses.
  3. Upstream fingerprints: texts only upstream firmware has, and whether the author credits
     (PD2EMC, PD8JO, pd8jo.nl, einstein.amsterdam) are still there.
  4. Known copies: markers of copies seen before, and of the Community Edition.
  5. Log tags: every "[Tag]" log prefix in the file.
  6. --reference: how many of the texts of one upstream build are in the file.
  7. --versions: which upstream release, or which CE release, it was made from.
  Result: one conclusion with the reasons in plain words.""",
        epilog="""\
results:
  UPSTREAM BUILD                     upstream markers and all credits present
  COMMUNITY EDITION (CE) BUILD       the CE fork: based on upstream, credits present
  COPY OF UPSTREAM FIRMWARE          upstream code, with markers of a known copy
  COPY OF UPSTREAM FIRMWARE - CREDITS REMOVED
                                     upstream code without (all) author credits
  UNCLEAR                            a few matches; compare with --reference or --versions
  NOT UPSTREAM CODE                  none of the texts only upstream firmware has

examples:
  %(prog)s suspect.bin
  %(prog)s suspect.bin --versions all
  %(prog)s suspect.bin --reference .pio/build/eth-elite/firmware.bin
  %(prog)s suspect.bin --reference https://raw.githubusercontent.com/javastraat/esp32_mmdvm_hotspot/refs/heads/main/firmware/update.bin

the file can be:
  an app image (firmware.bin, update.bin, *-app.bin), a factory image, or a full flash
  dump read from a device:  esptool.py --port PORT read_flash 0 ALL dump.bin

notes:
  --versions upstream needs git and this script inside a clone of the upstream repository
  (it reads every firmware/update.bin ever committed, about 30 seconds).
  --versions ce needs internet: the first run downloads one app image per CE release
  (about 140 MB) to ~/.cache/firmware_fingerprint; later runs only fetch new releases.
  Only the project's own texts count as evidence: two unrelated ESP32 builds share
  thousands of framework strings.""")
    ap.add_argument("file", help="the firmware or flash dump to check (.bin)")
    ap.add_argument("--reference", metavar="FILE_OR_URL",
                    help="an upstream build (a file or an http(s) link): how many of its own texts are in the file")
    ap.add_argument("--versions", nargs="?", const="upstream", choices=["upstream", "ce", "all"],
                    help="which release the file was made from: upstream (every firmware/update.bin in git; "
                         "the default when no value is given), ce (every Community Edition GitHub release) "
                         "or all (both, and which one is closer)")
    ap.add_argument("--top", type=int, default=15, metavar="N", help="how many items per list (default 15)")
    ap.add_argument("--force", action="store_true",
                    help="check the file even if it does not look like ESP32 firmware")
    args = ap.parse_args()

    data = open(args.file, "rb").read()
    # An ESP32 image starts with 0xE9 (app image, or the bootloader of a full flash dump) and/or holds an
    # app descriptor. Anything else (text, PDF, zip) would give a meaningless report.
    if not args.force and not (data[:1] == b"\xE9" or APP_DESC_MAGIC in data):
        print(f"{args.file}: this is not an ESP32 firmware file (no image header, no app descriptor).")
        print("Give a firmware .bin or a flash dump, or add --force to analyse it anyway.")
        return 1
    strings = extract_strings(data)
    print(f"File: {args.file} ({len(data):,} bytes, {len(strings):,} strings)\n")

    print("== 1. Builder traces ==")
    users, projects, cores, tools = builder_traces(strings)
    print("  User names in build paths: " + (", ".join(f"{u} ({n}x)" for u, n in users.most_common(args.top)) or "none"))
    print("  Project folders:           " + (", ".join(f"{p} ({n}x)" for p, n in projects.most_common(args.top)) or "none"))
    print("  Toolchain:                 " + (", ".join(sorted(cores | tools)) or "unknown"))
    for pos, ver, proj, ttime, tdate, idf in app_descriptors(data):
        print(f"  App descriptor @0x{pos:06X}: project '{proj}', version '{ver}', built {tdate} {ttime}, IDF {idf}")
    built = sketch_build_dates(data)
    print("  Sketch compiled:           " + (", ".join(built[:3]) or "unknown")
          + ("  (the app descriptor date above is the Arduino core's, not the sketch's)" if built else ""))
    print()

    print("== 2. Identity ==")
    urls, mails, pages, versions, ips = identity(strings)
    for title, c in (("Version-like strings", versions), ("URLs", urls), ("E-mail addresses", mails),
                     ("Web pages", pages), ("IP addresses", ips)):
        items = [x for x, _ in c.most_common(args.top)]
        print(f"  {title}: " + (", ".join(items) if items else "none"))
    print()

    print("== 3. Upstream fingerprints ==")
    blob = "\n".join(strings)
    strong = weak = 0
    found = []
    width = max(len(t) for _, t, _ in FINGERPRINTS)
    for kind, text, what in FINGERPRINTS:
        n = blob.count(text)
        if n:
            strong += kind == "strong"
            weak += kind == "weak"
            found.append((kind, text, what))
        print(f"  {'FOUND' if n else '  -  '}  {kind:6}  {text:{width}} {n:3}x  {what}")
    if strong >= 3:
        verdict = "CONTAINS UPSTREAM CODE (several project-only strings found)"
    elif strong or weak >= 3:
        verdict = "SOME MATCHES - look closer (compare with --reference)"
    else:
        verdict = "NO MATCHES - no sign of upstream code"
    print(f"\n  Verdict: {verdict} (strong {strong}, weak {weak})")
    missing = [c for c in CREDITS if c not in blob]
    if strong >= 3 and missing:
        kept = [c for c in CREDITS if c not in missing]
        print(f"  Credits: MISSING {', '.join(missing)} - upstream code without (all) author credits"
              + (f"; still there: {', '.join(kept)}" if kept else ""))
    elif strong >= 3:
        print("  Credits: present")
    print()

    print("== 4. Known copies ==")
    hits = [(t, w, blob.count(t)) for t, w in KNOWN_COPIES if t in blob]
    for t, w, n in hits:
        print(f"  FOUND  {t:26} {n:3}x  {w}")
    if not hits:
        print("  none of the known copy markers")
    print()

    print("== 5. Log tags ==")
    tag_rx = re.compile(r"^\s*\[([A-Za-z][\w\- ]{1,24})\]")
    tags = Counter(m.group(1) for x in strings for m in [tag_rx.match(x)] if m)
    print("  In the file: " + (", ".join(f"[{t}]" for t, _ in tags.most_common(40)) or "none"))

    ref = None
    if args.reference and re.match(r"https?://", args.reference):
        try:
            ref = extract_strings(download(args.reference))
        except Exception as e:
            print(f"  could not download {args.reference}: {e}")
    elif args.reference:
        ref = extract_strings(open(args.reference, "rb").read())
    if ref:
        our_tags = {m.group(1) for x in ref for m in [tag_rx.match(x)] if m}
        extra = [t for t, _ in tags.most_common() if t not in our_tags]
        print("  Not in the upstream build (added by them): " + (", ".join(f"[{t}]" for t in extra[:40]) or "none"))
    print()

    pct = None
    if ref:
        ours, shared = reference_overlap(ref, strings)
        pct = 100.0 * len(shared) / len(ours) if ours else 0.0
        print("== 6. Compared with the upstream build ==")
        print(f"  {len(shared)} of {len(ours)} distinctive strings of {args.reference} are in the file ({pct:.1f} %)")
        for s in shared[:args.top]:
            print("    " + s[:110])
        print()

    best = {}
    if args.versions:
        theirs = {x for x in strings if distinctive(x)}
        if args.versions in ("upstream", "all"):
            print("== 7. Which upstream release is closest ==")
            print("  (comparing with every firmware/update.bin in git, this takes about half a minute)", flush=True)
            res = our_versions(theirs)
            if res is None:
                print("  git not available, or the script is not inside the upstream repository")
            else:
                best["upstream"] = print_versions(res, "upstream", "committed")
            print()
        if args.versions in ("ce", "all"):
            print("== 7b. Which Community Edition (CE) release is closest ==")
            print(f"  (comparing with every GitHub release of {CE_REPO})", flush=True)
            res = ce_versions(theirs)
            if res is not None:
                best["ce"] = print_versions(res, "CE", "published")
            print()

    print_result(strong, weak, found, missing, hits, users, projects, urls, tags, pct, built, best)
    if strong >= 3 and (missing or any("not upstream" not in w and "not a copy" not in w for _, w, _ in hits)) \
            and not args.versions:
        print("  Tip: add --versions all to see which upstream (or Community Edition) release it was made from.\n")


def print_result(strong, weak, found, missing, hits, users, projects, urls, tags, pct, built=None, best=None):
    """Summary at the bottom: the conclusion and, in plain words, why.
    best: {'upstream' or 'ce': (similarity, tied versions)} from --versions."""
    why = []
    strong_found = [(t, w) for k, t, w in found if k == "strong"]
    if strong_found:
        names = "; ".join(f"{w} ({t})" for t, w in strong_found[:6])
        more = f" and {len(strong_found) - 6} more" if len(strong_found) > 6 else ""
        why.append(f"{len(strong_found)} strings that only upstream firmware contains: {names}{more}.")
    if any("javastraat" in u and re.search(r"version|update|firmware", u) for u in urls):
        why.append("It fetches its updates from the upstream GitHub repository (javastraat/esp32_mmdvm_hotspot).")
    if strong >= 3 and missing:
        kept = [c for c in CREDITS if c not in missing]
        why.append(f"Author credits are missing ({', '.join(missing)}), although the rest of the upstream web pages "
                   "is there: the credits were removed"
                   + (f" (only {', '.join(kept)} is still there)." if kept else "."))
    copies = [(t, w) for t, w, _ in hits if "not upstream" not in w and "not a copy" not in w]
    if copies:
        why.append("It matches a copy we have seen before: " + "; ".join(f"{t} ({w})" for t, w in copies) + ".")
    ourname = [p for p in projects if "esp32_mmdvm" in p.lower()]
    if ourname:
        why.append(f"It was built from a folder named after the upstream project: {', '.join(ourname)}.")
    if users:
        why.append("Built on a computer with user name(s): " + ", ".join(users) + ".")
    if built and strong >= 3:
        why.append(f"It was compiled on {built[0]}.")
    found_best = {k: v for k, v in (best or {}).items() if v and v[0] >= 0.2}
    if found_best and strong >= 3:
        names = {"upstream": "the upstream", "ce": "the Community Edition (CE)"}
        src = max(found_best, key=lambda k: found_best[k][0])
        sim, tied = found_best[src]
        which = f"release {tied[0]}" if len(tied) == 1 else f"releases {tied[0]} to {tied[-1]} (same texts)"
        why.append(f"It is closest to {names[src]} {which}, {100 * sim:.0f} % alike: most likely made from that version.")
        other = [k for k in found_best if k != src]
        if other:
            o = other[0]
            why.append(f"It is less like {names[o]} releases (best {100 * found_best[o][0]:.0f} %).")
    if pct is not None:
        why.append(f"{pct:.0f} % of the distinctive texts of the upstream build (log lines, web page code, API routes) "
                   "are in it word for word.")

    own_build = strong >= 3 and not missing and not copies
    ce_closer = (("ce" in found_best and found_best["ce"][0] > (found_best.get("upstream") or (0,))[0])
                 or ("upstream" not in found_best and any(t.endswith("hotspot-ce") for t, _, _ in hits)))
    if own_build and ce_closer:
        result = "COMMUNITY EDITION (CE) BUILD - based on upstream, credits present"
    elif own_build:
        result = "UPSTREAM BUILD - all markers and credits present, no known copy markers"
    elif strong >= 3:
        result = "COPY OF UPSTREAM FIRMWARE" + (" - CREDITS REMOVED" if missing else "")
    elif strong or weak >= 3:
        result = "UNCLEAR - a few matches; compare with --reference before drawing a conclusion"
    else:
        result = "NOT UPSTREAM CODE"
        why.insert(0, "None of the strings that only upstream firmware contains are in it"
                   + (f" ({weak} common log names match, which other MMDVM projects use too)." if weak else "."))
        if pct is not None:
            why.append("Its log tags are its own: " + ", ".join(f"[{t}]" for t, _ in tags.most_common(8)) + ".")
        if projects:
            why.append("It comes from a different project: " + ", ".join(projects) + ".")

    print("== Result ==")
    print(f"  {result}")
    print("  Why:")
    for w in why:
        print("   - " + w)
    print()


if __name__ == "__main__":
    sys.exit(main())
