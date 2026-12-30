# ESP32 MMDVM Hotspot
# Copyright (c) 2025-2026 PD2EMC and PD8JO
#
# Amateur Radio Non-Commercial License: free for licensed radio amateurs,
# no commercial use without the written consent of the authors.
# See LICENSE in the project root:
# https://github.com/javastraat/esp32_mmdvm_hotspot

esptool.py --chip esp32 --port /dev/cu.usbserial-110 --baud 115200 write_flash -z \
  0x1000 ulanzi-espnow.ino.bootloader.bin \
  0x8000 ulanzi-espnow.ino.partitions.bin \
  0xe000 boot_app0.bin \
  0x10000 ulanzi-espnow.ino.bin
