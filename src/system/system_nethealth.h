/*
 * ESP32 MMDVM Hotspot
 * Copyright (c) 2025-2026 PD2EMC and PD8JO
 *
 * Amateur Radio Non-Commercial License: free for licensed radio amateurs,
 * no commercial use without the written consent of the authors.
 * See LICENSE in the project root:
 * https://github.com/javastraat/esp32_mmdvm_hotspot
 */

/*
 * system_nethealth.h - Network health check when the DMR master goes silent
 *
 * Seen on Wi-Fi: the ESP stays "connected" (so the Wi-Fi monitor does nothing), but no traffic
 * passes any more - no BrandMeister, no web page. The DMR task reports its master state here:
 *   - master lost       -> one health line in the log (link, RSSI, AP, memory, gateway reachable?)
 *   - login round failed (about 40 s without an answer) -> gateway check; unreachable while Wi-Fi
 *     still says connected = a "zombie" connection: Wi-Fi is dropped, the Wi-Fi task reconnects
 *   - still unreachable after 2 Wi-Fi reconnects -> restart (not in the first 10 minutes of uptime)
 *   - logged in again   -> counters reset, "network back" in the log
 * Gateway reachable but no master answer = the master or the internet path: nothing is done.
 */
#ifndef SYSTEM_NETHEALTH_H
#define SYSTEM_NETHEALTH_H

void netHealthMasterLost();
bool netHealthLoginRoundFailed();   // true = our own network works, so it is the master or the internet
void netHealthMasterBack();

#endif // SYSTEM_NETHEALTH_H
