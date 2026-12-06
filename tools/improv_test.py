#!/usr/bin/env python3
#
# ESP32 MMDVM Hotspot
# Copyright (c) 2025-2026 PD2EMC and PD8JO - see LICENSE
#
# improv_test.py - Talks Improv Wi-Fi (serial) to a running hotspot, like the web flasher does.
# Protocol: https://www.improv-wifi.com/serial/
#
# Usage:
#   python3 tools/improv_test.py /dev/cu.usbmodem1101                 # state + device info + scan
#   python3 tools/improv_test.py /dev/cu.usbmodem1101 "MySSID" "pass"  # also send WiFi settings
#
# Needs: pyserial (pip install pyserial). Close the serial monitor first (one program per port).

import sys
import time

import serial

TYPES = {1: "STATE", 2: "ERROR", 3: "RPC", 4: "RESULT"}
STATES = {2: "READY", 3: "PROVISIONING", 4: "PROVISIONED"}
ERRORS = {0: "none", 1: "invalid RPC", 2: "unknown RPC", 3: "unable to connect", 0xFF: "unknown"}


def packet(type_, data):
    raw = b"IMPROV" + bytes([1, type_, len(data)]) + bytes(data)
    return raw + bytes([sum(raw) & 0xFF]) + b"\n"


def rpc(cmd, payload=b""):
    return packet(3, bytes([cmd, len(payload)]) + payload)


def strings(data):
    out, i = [], 0
    while i < len(data):
        n = data[i]
        out.append(data[i + 1:i + 1 + n].decode(errors="replace"))
        i += 1 + n
    return out


def read_packets(port, seconds, stop=None):
    """Prints Improv packets (and ignores log text) for up to `seconds`; stop(type, data) ends early."""
    buf = b""
    end = time.time() + seconds
    while time.time() < end:
        buf += port.read(256)
        while True:
            i = buf.find(b"IMPROV")
            if i < 0 or len(buf) < i + 9:
                buf = buf[max(0, len(buf) - 8):] if i < 0 else buf[i:]
                break
            n = buf[i + 8]
            if len(buf) < i + 10 + n:
                buf = buf[i:]
                break
            pkt = buf[i:i + 10 + n]
            buf = buf[i + 10 + n:]
            if sum(pkt[:-1]) & 0xFF != pkt[-1]:
                print("  (bad checksum)")
                continue
            type_, data = pkt[7], pkt[9:9 + n]
            if type_ == 1:
                print("  STATE ", STATES.get(data[0], hex(data[0])))
            elif type_ == 2:
                print("  ERROR ", ERRORS.get(data[0], hex(data[0])))
            elif type_ == 4:
                print("  RESULT cmd", data[0], strings(data[2:]))
            else:
                print("  ", TYPES.get(type_, type_), data.hex())
            if stop and stop(type_, data):
                return


def main():
    if len(sys.argv) < 2:
        print(__doc__ or "usage: improv_test.py PORT [SSID PASSWORD]")
        sys.exit(1)
    port = serial.Serial(sys.argv[1], 115200, timeout=0.1)

    print("Request current state")
    port.write(rpc(2))
    read_packets(port, 2)

    print("Request device info")
    port.write(rpc(3))
    read_packets(port, 2)

    print("Request WiFi networks")
    port.write(rpc(4))
    read_packets(port, 10, stop=lambda t, d: t == 4 and d[0] == 4 and d[1] == 0)

    if len(sys.argv) >= 4:
        ssid, password = sys.argv[2].encode(), sys.argv[3].encode()
        print("Send WiFi settings for", sys.argv[2])
        port.write(rpc(1, bytes([len(ssid)]) + ssid + bytes([len(password)]) + password))
        read_packets(port, 45, stop=lambda t, d: (t == 4 and d[0] == 1) or (t == 2 and d[0] == 3))


if __name__ == "__main__":
    main()
