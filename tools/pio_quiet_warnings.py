# ESP32 MMDVM Hotspot - Copyright (c) 2025-2026 PD2EMC and PD8JO
# Amateur Radio Non-Commercial License, see LICENSE in the project root.
#
# PlatformIO pre-script (platformio.ini: extra_scripts = pre:tools/pio_quiet_warnings.py)
#
# siara-cc/Sqlite3Esp32's sqlite3.c assigns string literals to char * in ~70 places, which newer GCC
# reports as -Wdiscarded-qualifiers: harmless, but it buries our own warnings. The flag is C-only, so it
# goes in CFLAGS (C files only; passing it to C++ would give a warning of its own). Library builds
# inherit the project environment, so this reaches the library too.
Import("env")
env.Append(CFLAGS=["-Wno-discarded-qualifiers"])
