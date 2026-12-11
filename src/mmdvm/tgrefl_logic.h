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
 * tgrefl_logic.h - small pure helpers shared by P25 and NXDN: the reflector lists and favourites.
 * Header only, no Arduino, tested on the host (test/test_p25nxdn.cpp).
 *
 * P25Hosts / NXDNHosts lines (pistar.uk): "<talkgroup><TAB><host><TAB><port>", '#' starts a comment.
 * In P25 and NXDN a reflector is reached as a talkgroup: its number is the talkgroup.
 * Ported from fernandofatech's Community Edition fork (9a98529), all credit to him.
 */
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

struct TgReflector {
  uint32_t id;           // talkgroup = reflector number (1-65535)
  char host[48];
  uint16_t port;
};

// One line of a hosts file (without the newline). False for comments, empty or broken lines.
inline bool tgParseHostLine(const char *line, TgReflector &r) {
  if (!line) return false;
  while (*line == ' ' || *line == '\t') line++;
  if (!*line || *line == '#' || !isdigit((unsigned char)*line)) return false;
  char *end = nullptr;
  long id = strtol(line, &end, 10);
  if (id <= 0 || id > 65535 || !end || (*end != ' ' && *end != '\t')) return false;
  const char *h = end;
  while (*h == ' ' || *h == '\t') h++;
  const char *he = h;
  while (*he && *he != ' ' && *he != '\t' && *he != '\r') he++;
  int hl = (int)(he - h);
  if (hl <= 0 || hl >= (int)sizeof(r.host)) return false;
  const char *p = he;
  while (*p == ' ' || *p == '\t') p++;
  long port = strtol(p, &end, 10);
  if (port <= 0 || port > 65535) return false;
  memcpy(r.host, h, hl);
  r.host[hl] = 0;
  r.id = (uint32_t)id;
  r.port = (uint16_t)port;
  return true;
}

// "10200,31672" -> list (no duplicates, 1-65535), returns the count
inline int tgFavoritesParse(const char *s, uint32_t *out, int max) {
  int n = 0;
  while (s && *s && n < max) {
    char *end = nullptr;
    long v = strtol(s, &end, 10);
    if (end == s) { s++; continue; }
    bool dup = false;
    for (int i = 0; i < n; i++) if (out[i] == (uint32_t)v) dup = true;
    if (v > 0 && v <= 65535 && !dup) out[n++] = (uint32_t)v;
    s = end;
    while (*s == ',' || *s == ' ') s++;
  }
  return n;
}
