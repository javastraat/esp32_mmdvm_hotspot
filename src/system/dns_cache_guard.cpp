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
 * dns_cache_guard.cpp - dns_clear_cache() with the lwIP core lock held
 *
 * From the CE edition by Fernando Francisco Azevedo (fernandofatech, PU2TQF), CE commit 18bf4265 (CE PR #70).
 * Crash reported by M7GLB (CE issue #69).
 *
 * NetworkManager::hostByName() of the Arduino core calls dns_clear_cache() from the caller's task,
 * without the lock, whenever the interface gained or lost an address. Every HTTPClient, PubSubClient
 * and WiFiClientSecure connection by name goes through it, so netHostByName() alone does not cover it.
 * With a lookup still pending lwIP asserts and the hotspot restarts, sometimes boot after boot:
 *   "assert failed: udp_remove ... (Required to lock TCPIP core functionality!)"
 * The linker sends the call here (-Wl,--wrap=dns_clear_cache, in platformio.ini and build-firmware.sh).
 * A caller that already holds the lock, or is the tcpip thread itself, goes straight through: the lock
 * is not recursive.
 */
#include "sdkconfig.h"
#include "lwip/opt.h"
#include "lwip/tcpip.h"

extern "C" void __real_dns_clear_cache(void);

extern "C" void __wrap_dns_clear_cache(void)
{
#if LWIP_TCPIP_CORE_LOCKING
  if (sys_thread_tcpip(LWIP_CORE_LOCK_QUERY_HOLDER)) { __real_dns_clear_cache(); return; }
  LOCK_TCPIP_CORE();
  __real_dns_clear_cache();
  UNLOCK_TCPIP_CORE();
#else
  tcpip_callback([](void *) { __real_dns_clear_cache(); }, nullptr);
#endif
}
