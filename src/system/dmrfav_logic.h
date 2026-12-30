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
 * dmrfav_logic.h - DMR favourite talkgroups: the list and its text form (no Arduino), tested on the host (test/)
 *
 * One list for all networks: TG 91 on BrandMeister is not TG 91 on TGIF, so every favourite carries the
 * network it belongs to. Text form (one NVS string): "BrandMeister|91|World-wide;TGIF|31665|TGIF".
 *
 * Favourite talkgroups with a name come from fernandofatech's (Fernando Francisco Azevedo, PU2TQF)
 * Community Edition fork (github.com/fernandofatech/esp32-mmdvm-hotspot-ce), all credit to him for the idea.
 */
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <string>

static const int DMR_MAX_FAVS = 16;                // all networks together
struct DmrFav { uint32_t tg; char net[32]; char name[28]; };   // name: UTF-8, may be ""

enum DmrFavResult : uint8_t { DFR_ADDED, DFR_RENAMED, DFR_BAD_TG, DFR_FULL, DFR_NO_NETWORK, DFR_NOT_SAVED };

// Talkgroups that can be linked on a network: not local (9), unlink (4000), the XLX modules
// (4001-4026) or the parrot (9990); the same rule as isLinkableTg() in mmdvm_dmr.cpp
inline bool dmrFavValidTg(uint32_t tg) {
  return tg > 0 && tg <= 16776415 && tg != 9 && tg != 9990 && !(tg >= 4000 && tg <= 4026);
}

// Copy without the separators, control characters and outer spaces, cut on a UTF-8 character boundary
inline void dmrFavClean(const char *in, size_t len, char *out, size_t size) {
  size_t n = 0, i = 0;
  while (i < len && in[i] == ' ') i++;
  for (; i < len && in[i]; i++) {
    unsigned char c = (unsigned char)in[i];
    if (c < 0x20 || c == 0x7F || c == ';' || c == '|') continue;
    if (n + 1 >= size) {                           // full: drop a character that does not fit whole
      if ((c & 0xC0) == 0x80) {
        while (n && ((unsigned char)out[n - 1] & 0xC0) == 0x80) n--;
        if (n) n--;
      }
      break;
    }
    out[n++] = (char)c;
  }
  while (n && out[n - 1] == ' ') n--;
  out[n] = 0;
}

inline int dmrFavFind(const DmrFav *f, int count, const char *net, uint32_t tg) {
  for (int i = 0; i < count; i++) if (f[i].tg == tg && !strcmp(f[i].net, net)) return i;
  return -1;
}

// Add, or give an existing one a new name (an empty name keeps the old one)
inline DmrFavResult dmrFavAdd(DmrFav *f, int &count, const char *net, uint32_t tg, const char *name) {
  DmrFav e;
  dmrFavClean(net, strlen(net), e.net, sizeof(e.net));
  dmrFavClean(name, strlen(name), e.name, sizeof(e.name));
  e.tg = tg;
  if (!e.net[0]) return DFR_NO_NETWORK;
  if (!dmrFavValidTg(tg)) return DFR_BAD_TG;
  int i = dmrFavFind(f, count, e.net, tg);
  if (i >= 0) { if (e.name[0]) f[i] = e; return DFR_RENAMED; }
  if (count >= DMR_MAX_FAVS) return DFR_FULL;
  f[count++] = e;
  return DFR_ADDED;
}

inline bool dmrFavRemove(DmrFav *f, int &count, const char *net, uint32_t tg) {
  int i = dmrFavFind(f, count, net, tg);
  if (i < 0) return false;
  for (; i < count - 1; i++) f[i] = f[i + 1];
  count--;
  return true;
}

// Bad entries are skipped (the text can come from an edited configuration file)
inline int dmrFavParse(const char *s, DmrFav *out) {
  int count = 0;
  while (s && *s) {
    const char *end = strchr(s, ';');
    if (!end) end = s + strlen(s);
    std::string item(s, end - s);
    s = *end ? end + 1 : end;
    size_t a = item.find('|');
    if (a == std::string::npos) continue;
    size_t b = item.find('|', a + 1);
    std::string net = item.substr(0, a), num = item.substr(a + 1, b == std::string::npos ? b : b - a - 1);
    std::string name = b == std::string::npos ? std::string() : item.substr(b + 1);
    dmrFavAdd(out, count, net.c_str(), (uint32_t)strtoul(num.c_str(), nullptr, 10), name.c_str());
  }
  return count;
}

inline std::string dmrFavFormat(const DmrFav *f, int count) {
  std::string s;
  for (int i = 0; i < count; i++) {
    if (i) s += ';';
    s += f[i].net; s += '|'; s += std::to_string(f[i].tg); s += '|'; s += f[i].name;
  }
  return s;
}
