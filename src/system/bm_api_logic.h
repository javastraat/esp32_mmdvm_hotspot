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
 * bm_api_logic.h - Pure helpers of the BrandMeister / TGIF Manager (no Arduino), tested on the host (test/)
 *
 * The answers of both APIs are small JSON documents (a hotspot has a handful of static talkgroups), so
 * they are read into one buffer and walked here, without a JSON library: a talkgroup array, a number or
 * a string field of the top-level object. BrandMeister sends numbers as strings ("talkgroup":"91"),
 * TGIF as numbers: both are accepted.
 *
 * Ported from fernandofatech's (Fernando Francisco Azevedo, PU2TQF) Community Edition fork
 * (github.com/fernandofatech/esp32-mmdvm-hotspot-ce), all credit to him.
 */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>

enum BmNet : uint8_t { BMNET_OTHER = 0, BMNET_BM = 1, BMNET_TGIF = 2 };

// Which manager fits the DMR master the hotspot logs in to (host name or address)
inline uint8_t bmNetOfHost(const char *host) {
  if (!host || !*host) return BMNET_OTHER;
  size_t n = strlen(host);
  auto endsWith = [&](const char *suf) {
    size_t m = strlen(suf);
    if (n < m) return false;
    for (size_t i = 0; i < m; i++)
      if (tolower((unsigned char)host[n - m + i]) != suf[i]) return false;
    return n == m || host[n - m - 1] == '.';
  };
  if (endsWith("brandmeister.network")) return BMNET_BM;
  if (endsWith("tgif.network")) return BMNET_TGIF;
  return BMNET_OTHER;
}

// The ID the hotspot logs in with: the 7-digit DMR ID, or ID * 100 + ESSID (same as mmdvm_dmr.cpp)
inline uint32_t bmDeviceId(uint32_t dmrId, uint8_t essid) {
  return essid > 0 ? dmrId * 100 + essid : dmrId;
}

struct BmTgSlot { uint32_t tg; uint8_t slot; };

// ---- A tiny JSON walker over [p, e) ------------------------------------------------------------
struct BmJ { const char *p; const char *e; };

inline void bmjWs(BmJ &j) {
  while (j.p < j.e && (*j.p == ' ' || *j.p == '\n' || *j.p == '\r' || *j.p == '\t')) j.p++;
}

// A string; copied into buf (when given) without its escapes resolved, cut to n - 1 bytes
inline bool bmjStr(BmJ &j, char *buf, size_t n) {
  if (j.p >= j.e || *j.p != '"') return false;
  j.p++;
  size_t k = 0;
  while (j.p < j.e && *j.p != '"') {
    char c = *j.p++;
    if (c == '\\') { if (j.p >= j.e) return false; c = *j.p++; }
    if (buf && k + 1 < n) buf[k++] = c;
  }
  if (j.p >= j.e) return false;
  j.p++;
  if (buf && n) buf[k] = 0;
  return true;
}

inline bool bmjSkip(BmJ &j, int depth = 0) {
  bmjWs(j);
  if (j.p >= j.e || depth > 24) return false;
  char c = *j.p;
  if (c == '"') return bmjStr(j, nullptr, 0);
  if (c == '{' || c == '[') {
    char close = c == '{' ? '}' : ']';
    j.p++;
    bmjWs(j);
    if (j.p < j.e && *j.p == close) { j.p++; return true; }
    while (j.p < j.e) {
      if (c == '{') {
        bmjWs(j);
        if (!bmjStr(j, nullptr, 0)) return false;
        bmjWs(j);
        if (j.p >= j.e || *j.p != ':') return false;
        j.p++;
      }
      if (!bmjSkip(j, depth + 1)) return false;
      bmjWs(j);
      if (j.p >= j.e) return false;
      if (*j.p == ',') { j.p++; continue; }
      if (*j.p == close) { j.p++; return true; }
      return false;
    }
    return false;
  }
  const char *s = j.p;                                   // number, true, false, null
  while (j.p < j.e && !strchr(",}] \n\r\t", *j.p)) j.p++;
  return j.p > s;
}

// Positions j at the value of `key` in the object j points at (top level of that object only)
inline bool bmjFind(BmJ &j, const char *key) {
  bmjWs(j);
  if (j.p >= j.e || *j.p != '{') return false;
  j.p++;
  char k[40];
  while (j.p < j.e) {
    bmjWs(j);
    if (j.p < j.e && *j.p == '}') return false;
    if (!bmjStr(j, k, sizeof(k))) return false;
    bmjWs(j);
    if (j.p >= j.e || *j.p != ':') return false;
    j.p++;
    bmjWs(j);
    if (strcmp(k, key) == 0) return true;
    if (!bmjSkip(j)) return false;
    bmjWs(j);
    if (j.p < j.e && *j.p == ',') j.p++;
  }
  return false;
}

// The value j points at as a number: 12, "12", true (1), false (0). null and anything else: false.
inline bool bmjNum(BmJ &j, long *v) {
  bmjWs(j);
  char buf[24];
  if (j.p < j.e && *j.p == '"') {
    if (!bmjStr(j, buf, sizeof(buf))) return false;
  } else {
    size_t k = 0;
    while (j.p < j.e && !strchr(",}] \n\r\t", *j.p) && k + 1 < sizeof(buf)) buf[k++] = *j.p++;
    buf[k] = 0;
    if (strcmp(buf, "true") == 0) { *v = 1; return true; }
    if (strcmp(buf, "false") == 0) { *v = 0; return true; }
  }
  if (!buf[0]) return false;
  char *end;
  long n = strtol(buf, &end, 10);
  if (*end) return false;
  *v = n;
  return true;
}

// Number field of the top-level object
inline bool bmJsonNum(const char *json, size_t len, const char *key, long *v) {
  BmJ j{json, json + len};
  return bmjFind(j, key) && bmjNum(j, v);
}

// String field of the top-level object ("" and false when absent or not a string)
inline bool bmJsonStr(const char *json, size_t len, const char *key, char *out, size_t n) {
  if (n) out[0] = 0;
  BmJ j{json, json + len};
  return bmjFind(j, key) && j.p < j.e && *j.p == '"' && bmjStr(j, out, n);
}

// The talkgroup/slot pairs of an array of objects: the top-level array (key nullptr) or the array
// field `key` of the top-level object. "talkgroup" (or "group") and "slot" of each object; objects
// without a talkgroup are left out. Returns how many were stored (at most max), -1 when not found.
inline int bmParseTgArray(const char *json, size_t len, const char *key, BmTgSlot *out, int max) {
  BmJ j{json, json + len};
  if (key && !bmjFind(j, key)) return -1;
  bmjWs(j);
  if (j.p >= j.e || *j.p != '[') return -1;
  j.p++;
  int count = 0;
  while (j.p < j.e) {
    bmjWs(j);
    if (j.p < j.e && *j.p == ']') break;
    if (j.p < j.e && *j.p == '{') {
      long tg = 0, slot = 0;
      BmJ o = j;
      if (!(bmjFind(o, "talkgroup") && bmjNum(o, &tg))) { o = j; if (!(bmjFind(o, "group") && bmjNum(o, &tg))) tg = 0; }
      o = j;
      if (!(bmjFind(o, "slot") && bmjNum(o, &slot))) slot = 0;
      if (tg > 0 && tg <= 16777215 && slot >= 0 && slot <= 2 && count < max) out[count++] = {(uint32_t)tg, (uint8_t)slot};
    }
    if (!bmjSkip(j)) return count;
    bmjWs(j);
    if (j.p < j.e && *j.p == ',') j.p++;
  }
  return count;
}
