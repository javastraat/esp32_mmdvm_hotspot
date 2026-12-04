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
 * system_tls_psram.h - HTTPS (mbedTLS) memory in PSRAM
 *
 * The Arduino core builds mbedTLS with CONFIG_MBEDTLS_INTERNAL_MEM_ALLOC: every HTTPS connection
 * needs ~45-50 KB of internal RAM. With DMR running there is not that much left, so OTA update,
 * bootlogo install and the firmware check failed with HTTP -1. initTlsPsram() points the mbedTLS
 * allocator at PSRAM (internal RAM only as fallback), without rebuilding the framework.
 * Call once at the start of setup(), before any network connection.
 */

#ifndef SYSTEM_TLS_PSRAM_H
#define SYSTEM_TLS_PSRAM_H

void initTlsPsram();

#endif // SYSTEM_TLS_PSRAM_H
