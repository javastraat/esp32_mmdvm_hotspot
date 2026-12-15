#!/usr/bin/env python3
# ESP32 MMDVM Hotspot - test reflector for the web player
# Copyright (c) 2025-2026 PD2EMC and PD8JO
# Amateur Radio Non-Commercial License, see LICENSE in the project root.
"""
A tiny M17, P25, D-Star or YSF reflector on your computer that plays a recorded QSO to a hotspot, so the web player
(/player) can be tested without a radio and without a real reflector. Nothing goes to the internet: the
hotspot links to this computer and gets the overs one by one, each as its own call from its own callsign.
(The hotspot does send them out over its modem, like every reflector call.)

The overs are files in a folder, played in name order: NN_CALLSIGN.bit (M17: Codec 2 3200, 8 bytes per
20 ms, as c2enc writes them), NN_CALLSIGN.imbe (P25: 11 bytes per 20 ms, the 88 IMBE bits) or NN_CALLSIGN.ambe
(D-Star: 9 bytes per 20 ms, the voice part of a D-Star frame as on air) or NN_CALLSIGN.ysf (YSF: whole
120-byte frames of 100 ms, header to terminator; test-audio/ysf is wide mode, made by make_ysf_vw.cpp).
test-audio/m17, test-audio/p25 and test-audio/dstar hold the podcast QSO of PD2EMC and PD8JO.

M17:  python3 tools/test-reflector/qso_reflector.py m17 test-audio/m17
      then link the hotspot (M17 page, or the API): reflector M17-TST, module C, host <this computer>, port 17000
P25:  python3 tools/test-reflector/qso_reflector.py p25 test-audio/p25 --tg 10 --id PD2EMC=2041152 --id PD8JO=2040186
      then link the hotspot (P25 page): talkgroup 10, host <this computer>, port 41000
      P25 has no callsigns, only DMR IDs: give each callsign of the file names its DMR ID (--id).
YSF:  python3 tools/test-reflector/qso_reflector.py ysf test-audio/ysf
      then link the hotspot (YSF page): a host typed by hand, <this computer>, port 42000
D-Star: python3 tools/test-reflector/qso_reflector.py dstar test-audio/dstar
      then link the hotspot (D-Star page): Link to XRFTST, module C, Own host <this computer> (DExtra, UDP 30001)

Options: --pause S (between overs, default 1.5), --again S (before the QSO starts over, default 15),
--minutes M (stop after, default 30), --enc (P25 only: mark the calls encrypted; the player must stay silent),
--record FILE (YSF only: save the frames of your own radio's calls, as the hotspot forwards them), --no-play (only
link and record).
Protocol as the hotspot speaks it: src/mmdvm/m17_codec.h, src/mmdvm/p25_codec.cpp, src/mmdvm/dstar_codec.h.
"""
import argparse, os, random, socket, sys, time

# ---- M17 -------------------------------------------------------------------------------------------
M17_CHARS = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-/."


def m17_call(cs):
    if cs == "@ALL":
        return b"\xff" * 6
    v = 0
    for c in reversed(cs.upper()):
        v = v * 40 + M17_CHARS.index(c)
    return v.to_bytes(6, "big")


def m17_crc(data):
    c = 0xFFFF
    for b in data:
        c ^= b << 8
        for _ in range(8):
            c = ((c << 1) ^ 0x5935) if c & 0x8000 else (c << 1)
            c &= 0xFFFF
    return c


def m17_send_call(sock, addr, src, bits):
    """One stream: 16 bytes (two Codec 2 3200 frames) per 40 ms packet."""
    sid = random.randint(1, 0xFFFF)
    lsd = m17_call("@ALL") + m17_call(src) + (0x0005).to_bytes(2, "big") + bytes(14)   # stream, voice 3200
    frames = [bits[i:i + 16] for i in range(0, len(bits) - 15, 16)]
    t0 = time.monotonic()
    for fn, f in enumerate(frames):
        last = 0x8000 if fn == len(frames) - 1 else 0
        pkt = b"M17 " + sid.to_bytes(2, "big") + lsd + (fn | last).to_bytes(2, "big") + f
        sock.sendto(pkt + m17_crc(pkt).to_bytes(2, "big"), addr)
        wait = t0 + (fn + 1) * 0.040 - time.monotonic()
        if wait > 0:
            time.sleep(wait)
    return len(frames)


# ---- P25 -------------------------------------------------------------------------------------------
P25_LEN = {0x62: 22, 0x6B: 22, 0x63: 14, 0x6C: 14, 0x6A: 16, 0x73: 16, 0x80: 17}
P25_IMBE_AT = [10, 1, 5, 5, 5, 5, 5, 5, 4]


def p25_record(i, ldu2, imbe, src, tg, alg):
    t = (0x6B if ldu2 else 0x62) + i
    out = bytearray(P25_LEN.get(t, 17))
    out[0] = t
    if i == 0:
        out[1:10] = bytes([0x02, 0x02, 0x0C, 0x0B, 0x12, 0x64, 0x00, 0x00, 0x80])
    elif i == 1:
        out[13] = 0x02
    elif i == 8:
        out[3] = 0x02
    else:
        out[16] = 0x02
    if not ldu2:
        if i == 3: out[1:4] = tg.to_bytes(3, "big")
        if i == 4: out[1:4] = src.to_bytes(3, "big")
        if i == 5: out[1:4] = bytes([0xF0, 0x9D, 0x6A])
        if i == 6: out[1:4] = bytes([0x19, 0xD4, 0x26])
        if i == 7: out[1:4] = bytes([0xE0, 0xEB, 0x7B])
    else:
        if i == 5: out[1] = alg                       # 0x80 = clear
        if i == 6: out[1:4] = bytes([0xAC, 0xB8, 0xA4])
        if i == 7: out[1:4] = bytes([0x9B, 0xDC, 0x75])
    out[P25_IMBE_AT[i]:P25_IMBE_AT[i] + 11] = imbe
    return bytes(out)


def p25_send_call(sock, addr, src, tg, data, alg):
    """Nine records per LDU, one IMBE frame (20 ms) each, LDU1 and LDU2 in turn, then the terminator."""
    frames = [data[i:i + 11] for i in range(0, len(data) - 10, 11)]
    while len(frames) % 18:
        frames.append(frames[-1])
    t0 = time.monotonic()
    for n, f in enumerate(frames):
        sock.sendto(p25_record(n % 9, (n // 9) % 2 == 1, f, src, tg, alg), addr)
        wait = t0 + (n + 1) * 0.020 - time.monotonic()
        if wait > 0:
            time.sleep(wait)
    end = bytes([0x80]) + bytes(16)
    sock.sendto(end, addr)
    sock.sendto(end, addr)
    return len(frames)


# ---- D-Star (DExtra) -------------------------------------------------------------------------------
DSTAR_SYNC = bytes([0x55, 0x2D, 0x16])                   # slow data of frame 0 of every 21
DSTAR_FILLER = bytes([0x16, 0x29, 0xF5])                 # slow data of the other frames (nothing to say)
DSTAR_END = bytes([0x55, 0xC8, 0x7A, 0, 0, 0, 0, 0, 0, 0x25, 0x1A, 0xC6])


def dstar_crc(data):                                     # CRC-CCITT X.25
    c = 0xFFFF
    for b in data:
        c ^= b
        for _ in range(8):
            c = (c >> 1) ^ 0x8408 if c & 1 else c >> 1
    return c ^ 0xFFFF


def dstar_header(my, module):
    f = lambda s, n: s.upper().ljust(n)[:n].encode()
    h = bytes(3) + f("XRFTST " + module, 8) + f("XRFTST G", 8) + f("CQCQCQ", 8) + f(my, 8) + f("", 4)
    return h + dstar_crc(h).to_bytes(2, "little")


def dstar_send_call(sock, addr, src, module, data):
    """A header, then one 12 byte frame (9 voice + 3 slow data) per 20 ms, seq 0..20, then the end frame."""
    sid = random.randint(1, 0xFFFF).to_bytes(2, "little")
    pre = lambda t: b"DSVT" + bytes([t, 0, 0, 0, 0x20, 0, 1, 2]) + sid
    hdr = pre(0x10) + b"\x80" + dstar_header(src, module)
    sock.sendto(hdr, addr)
    sock.sendto(hdr, addr)
    frames = [data[i:i + 9] for i in range(0, len(data) - 8, 9)]
    t0 = time.monotonic()
    for n, f in enumerate(frames):
        seq = n % 21
        sock.sendto(pre(0x20) + bytes([seq]) + f + (DSTAR_SYNC if seq == 0 else DSTAR_FILLER), addr)
        wait = t0 + (n + 1) * 0.020 - time.monotonic()
        if wait > 0:
            time.sleep(wait)
    sock.sendto(pre(0x20) + bytes([(len(frames) % 21) | 0x40]) + DSTAR_END, addr)
    return len(frames)


# ---- YSF -------------------------------------------------------------------------------------------
def ysf_send_call(sock, addr, src, data):
    """The frames of the file as YSFD packets, one per 100 ms; the last one (the terminator) marked as the end."""
    pad = lambda s: s.upper().ljust(10)[:10].encode()
    frames = [data[i:i + 120] for i in range(0, len(data) - 119, 120)]
    t0 = time.monotonic()
    for n, f in enumerate(frames):
        last = n == len(frames) - 1
        sock.sendto(b"YSFD" + pad("YSF-TST") + pad(src) + pad("ALL") + bytes([((n & 0x7F) << 1) | last]) + f, addr)
        wait = t0 + (n + 1) * 0.100 - time.monotonic()
        if wait > 0:
            time.sleep(wait)
    return len(frames)


# ---- main ------------------------------------------------------------------------------------------
def main():
    ap = argparse.ArgumentParser(description="Play a recorded QSO to a hotspot as an M17 or P25 test reflector.")
    ap.add_argument("mode", choices=["m17", "p25", "dstar", "ysf"])
    ap.add_argument("folder")
    ap.add_argument("--tg", type=int, default=10, help="P25 talkgroup (default 10)")
    ap.add_argument("--id", action="append", default=[], help="P25: CALLSIGN=DMRID for every callsign")
    ap.add_argument("--pause", type=float, default=1.5)
    ap.add_argument("--again", type=float, default=15.0)
    ap.add_argument("--minutes", type=float, default=30.0)
    ap.add_argument("--enc", action="store_true", help="P25: mark the calls encrypted")
    ap.add_argument("--no-play", action="store_true", help="only link (and record): play nothing")
    ap.add_argument("--record", help="YSF: save what the hotspot sends (your radio's calls) as 120-byte frames "
                                     "in this file, to see how a real radio builds them")
    a = ap.parse_args()

    ext = {"m17": ".bit", "p25": ".imbe", "dstar": ".ambe", "ysf": ".ysf"}[a.mode]
    ids = dict(x.upper().split("=", 1) for x in a.id)
    overs = []
    for name in sorted(os.listdir(a.folder)):
        if not name.endswith(ext):
            continue
        call = name[:-len(ext)].split("_", 1)[-1].upper()
        if a.mode == "p25" and call not in ids:
            sys.exit(f"P25 needs a DMR ID for {call}: add --id {call}=<DMR ID>")
        with open(os.path.join(a.folder, name), "rb") as f:
            overs.append((call, f.read()))
    if not overs:
        sys.exit(f"no *{ext} files in {a.folder}")

    port = {"m17": 17000, "p25": 41000, "dstar": 30001, "ysf": 42000}[a.mode]
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.bind(("0.0.0.0", port))
    s.settimeout(0.2)
    print(f"[{a.mode}] {len(overs)} overs, waiting for the hotspot on UDP {port}", flush=True)
    st = {"client": None, "next_call": 0.0, "module": "C"}
    end = time.monotonic() + a.minutes * 60

    def linked(addr, text):
        if st["client"] != addr:                           # new, or the hotspot restarted (another port)
            print(f"[{a.mode}] linked: {addr[0]}{text}", flush=True)
            if not st["client"]:
                st["next_call"] = time.monotonic() + 5
        st["client"] = addr

    def unlinked():
        st["client"] = None
        print(f"[{a.mode}] unlinked", flush=True)

    def handle(data, addr):
        """A packet from a hotspot: link, poll or unlink."""
        if a.mode == "m17" and data[:4] == b"CONN":
            s.sendto(b"ACKN", addr)
            linked(addr, f" (module {chr(data[10])})")
        elif a.mode == "m17" and data[:4] == b"DISC":
            s.sendto(b"DISC", addr)
            unlinked()
        elif a.mode == "p25" and data[:1] == b"\xF0":
            s.sendto(b"\xF0" + b"P25-TST   ", addr)
            linked(addr, "")
        elif a.mode == "p25" and data[:1] == b"\xF1":
            unlinked()
        elif a.mode == "ysf" and data[:4] == b"YSFP":
            s.sendto(b"YSFP" + b"YSF-TST   ", addr)
            linked(addr, " " + data[4:14].decode(errors="replace").strip())
        elif a.mode == "ysf" and data[:4] == b"YSFU":
            unlinked()
        elif a.mode == "ysf" and data[:4] == b"YSFD" and len(data) >= 155 and a.record:
            with open(a.record, "ab") as f:                  # gateway(10) source(10) dest(10) counter, frame
                f.write(data[35:155])
            if data[34] & 1:
                print(f"[ysf] recorded a call from {data[14:24].decode(errors='replace').strip()}", flush=True)
        elif a.mode == "dstar" and len(data) == 11:
            if data[9:10] == b" ":                             # module ' ' = unlink
                unlinked()
            else:
                st["module"] = chr(data[9])
                s.sendto(data[:10] + b"ACK\x00", addr)
                linked(addr, f" {data[:7].decode().strip()} (module {st['module']})")

    def keepalive():
        c = st["client"]
        if c and a.mode == "m17":
            s.sendto(b"PING" + m17_call("M17-TST"), c)       # the hotspot drops a silent reflector
        if c and a.mode == "dstar":
            s.sendto(b"XRFTST " + st["module"].encode() + b"\x00", c)

    def drain():
        """Everything that came in during an over (polls, a relink after a restart of the hotspot)."""
        s.setblocking(False)
        try:
            while True:
                handle(*s.recvfrom(256))
        except (BlockingIOError, OSError):
            pass
        finally:
            s.settimeout(0.2)

    last_ping = 0.0
    while time.monotonic() < end:
        try:
            handle(*s.recvfrom(256))
        except socket.timeout:
            pass
        now = time.monotonic()
        if now - last_ping > 3:
            keepalive()
            last_ping = now
        if st["client"] and st["next_call"] and now >= st["next_call"] and not a.no_play:
            for k, (call, data) in enumerate(overs):
                drain()
                c = st["client"]
                if not c or time.monotonic() >= end:
                    break
                if a.mode == "m17":
                    n = m17_send_call(s, c, call, data)
                elif a.mode == "ysf":
                    n = ysf_send_call(s, c, call, data)
                elif a.mode == "dstar":
                    n = dstar_send_call(s, c, call, st["module"], data)
                else:
                    n = p25_send_call(s, c, int(ids[call]), a.tg, data, 0xAA if a.enc else 0x80)
                keepalive()
                print(f"[{a.mode}] over {k + 1}/{len(overs)} {call}: {n * {'m17': 40, 'ysf': 100}.get(a.mode, 20) / 1000:.1f} s",
                      flush=True)
                time.sleep(a.pause)
            last_ping = time.monotonic()
            st["next_call"] = time.monotonic() + a.again
            print(f"[{a.mode}] QSO done, again in {a.again:.0f} s", flush=True)
    print("done", flush=True)


if __name__ == "__main__":
    main()
