# PlatformIO pre-script (platformio.ini: extra_scripts): compile src/system/build_info.cpp again on every
# build, so "Build Date" on the web pages, MQTT and the serial console is the time of this build and not
# of the last time the file happened to change (see src/system/build_info.h).
import os
Import("env")
os.utime(os.path.join(env.subst("$PROJECT_DIR"), "src", "system", "build_info.cpp"), None)
