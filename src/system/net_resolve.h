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
 * net_resolve.h - host name to IPv4 address, safe from any task
 *
 * From the CE edition by Fernando Francisco Azevedo (fernandofatech, PU2TQF), CE commit f78a48a, who
 * found the panic in a core dump.
 *
 * WiFi.hostByName() (Arduino core 3.x, NetworkManager::hostByName) calls dns_clear_cache() whenever
 * the interface addresses changed since its last call, from the caller's task and without the lwIP
 * core lock. A DNS lookup still pending at that moment (the SNTP client looks up pool.ntp.org) gets
 * its callback right there, SNTP then touches the lwIP timers, and lwIP asserts:
 *   "assert failed: sys_untimeout ... (Required to lock TCPIP core functionality!)"
 * lwip_getaddrinfo() goes through the tcpip thread and is safe from any task; the lwIP DNS cache keeps
 * its own TTLs. (Connections made by host name, NetworkClient / NetworkClientSecure::connect(host),
 * still use hostByName inside the core: dns_cache_guard.cpp makes that call take the lock, and system_ntp.cpp
 * pauses SNTP across IP changes.)
 */
#pragma once
#include <Arduino.h>
#include <IPAddress.h>
#include <lwip/netdb.h>
#include <lwip/sockets.h>

// 1 = resolved (same return convention as WiFi.hostByName), 0 = not found
static inline int netHostByName(const char *host, IPAddress &out)
{
  if (!host || !*host) return 0;
  if (out.fromString(host)) return 1;
  struct addrinfo hints;
  memset(&hints, 0, sizeof(hints));
  hints.ai_family = AF_INET;            // reflectors and DAPNET are reached over IPv4
  hints.ai_socktype = SOCK_DGRAM;
  struct addrinfo *res = nullptr;
  if (lwip_getaddrinfo(host, nullptr, &hints, &res) != 0 || !res) return 0;
  struct sockaddr_in *a = (struct sockaddr_in *)res->ai_addr;
  out = IPAddress(a->sin_addr.s_addr);
  lwip_freeaddrinfo(res);
  return 1;
}
