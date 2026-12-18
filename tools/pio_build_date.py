# ESP32 MMDVM Hotspot - Copyright (c) 2025-2026 PD2EMC and PD8JO
# Amateur Radio Non-Commercial License, see LICENSE in the project root.
#
# PlatformIO pre-script (platformio.ini: extra_scripts): compile src/system/build_info.cpp again on every
# build, so "Build Date" on the web pages, MQTT and the serial console is the time of this build and not
# of the last time the file happened to change (see src/system/build_info.h). Writes the stamp header it
# includes (not in git) and touches the file.
import os, time
Import("env")
d = os.path.join(env.subst("$PROJECT_DIR"), "src", "system")
with open(os.path.join(d, "build_stamp.h"), "w") as f:
    f.write("// %s - written by tools/pio_build_date.py, not in git\n" % time.strftime("%Y-%m-%d %H:%M:%S"))
os.utime(os.path.join(d, "build_info.cpp"), None)
