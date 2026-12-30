# ESP32 MMDVM Hotspot
# Copyright (c) 2025-2026 PD2EMC and PD8JO
#
# Amateur Radio Non-Commercial License: free for licensed radio amateurs,
# no commercial use without the written consent of the authors.
# See LICENSE in the project root:
# https://github.com/javastraat/esp32_mmdvm_hotspot

curl -X POST http://esp32-mmdvm.local/api/send-pocsag  -d "ric=2041152&message=Hello1&encoding=alpha"
curl -X POST http://esp32-mmdvm.local/api/send-pocsag  -d "ric=2041152&message=Hello2&encoding=alpha"
curl -X POST http://esp32-mmdvm.local/api/send-pocsag  -d "ric=2041152&message=Hello3&encoding=alpha"
curl -X POST http://esp32-mmdvm.local/api/send-pocsag  -d "ric=2041152&message=Hello4&encoding=alpha"

