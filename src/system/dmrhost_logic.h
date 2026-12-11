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
 * dmrhost_logic.h - one line of pistar.uk DMR_Hosts.txt -> a Homebrew DMR master (pure C++, no Arduino,
 * so it can be tested on a host against the real file).
 *
 * Line format (tabs / spaces): Name  DMR-ID  Host  Password  Port, e.g.
 *   BM_2041_Netherlands   2041   2041.master.brandmeister.network   passw0rd   62031
 * The name prefix gives the network: BM_ BrandMeister, TGIF_ TGIF, FreeDMR_ and FD_ FreeDMR (FD_ADN_ is
 * ADN Systems), FreeSTAR_ SystemX, DMR+_ DMR+ (IPSC2), HB_ other Homebrew masters. XLX reflectors have
 * their own list (system_xlxdir.h) and are skipped, so are the local DMRGateway / DMR2YSF / DMR2NXDN
 * entries. BrandMeister and TGIF need the personal password from their self-care page, so the "passw0rd"
 * in the file is not used for them.
 */
#pragma once
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>

struct DmrHostEntry {
  char     name[32];       // "2041 Netherlands" (the network prefix removed, '_' -> ' ')
  char     host[48];
  char     network[24];    // option group: "BrandMeister", "TGIF", ...
  char     password[20];   // public default, "" = personal password
  uint16_t port;
  uint8_t  group;          // sort order of the network (DMR_HOST_GROUPS)
};

// Networks in the order the web form lists them
static const char *const DMR_HOST_GROUPS[] = {"BrandMeister", "TGIF", "FreeDMR", "ADN Systems",
                                              "SystemX (FreeSTAR)", "DMR+ (IPSC2)", "Homebrew (other)"};
static const int DMR_HOST_GROUP_COUNT = sizeof(DMR_HOST_GROUPS) / sizeof(DMR_HOST_GROUPS[0]);

inline bool dmrHostPrefix(const char *s, const char *p) { return strncmp(s, p, strlen(p)) == 0; }

// False for comments, XLX, local entries and lines that do not parse
inline bool dmrParseHostLine(const char *line, DmrHostEntry &e) {
  char f[5][64];
  int n = 0;
  const char *p = line;
  while (n < 5) {
    while (*p == ' ' || *p == '\t' || *p == '\r') p++;
    if (!*p || *p == '\n') break;
    int len = 0;
    while (*p && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') {
      if (len < 63) f[n][len++] = *p;
      p++;
    }
    f[n][len] = 0;
    n++;
  }
  if (n < 5 || f[0][0] == '#') return false;
  const char *name = f[0], *host = f[2], *pass = f[3];
  long port = strtol(f[4], nullptr, 10);
  if (port <= 0 || port > 65535 || !host[0]) return false;
  if (dmrHostPrefix(name, "XLX") || dmrHostPrefix(name, "DMRGateway") || dmrHostPrefix(name, "DMR2") ||
      dmrHostPrefix(host, "127.") || port == 62030)
    return false;

  struct Map { const char *prefix; uint8_t group; bool personal; };
  static const Map MAP[] = {{"BM_", 0, true},       {"TGIF_", 1, true},     {"FreeDMR_", 2, false},
                            {"FD_ADN_", 3, false},  {"FD_", 2, false},      {"FreeSTAR_", 4, false},
                            {"DMR+_", 5, false},    {"HB_", 6, false}};
  const Map *m = nullptr;
  for (const Map &x : MAP)
    if (dmrHostPrefix(name, x.prefix)) { m = &x; break; }
  if (!m) return false;                              // unknown kind of entry

  const char *rest = name + strlen(m->prefix);
  if (!*rest) rest = name;
  size_t i = 0;
  for (; rest[i] && i < sizeof(e.name) - 1; i++) e.name[i] = rest[i] == '_' ? ' ' : rest[i];
  e.name[i] = 0;
  if (!strcmp(e.name, "Network")) {                  // "TGIF_Network": just "TGIF"
    strncpy(e.name, DMR_HOST_GROUPS[m->group], sizeof(e.name) - 1);
    e.name[sizeof(e.name) - 1] = 0;
  }
  strncpy(e.host, host, sizeof(e.host) - 1);
  e.host[sizeof(e.host) - 1] = 0;
  strncpy(e.network, DMR_HOST_GROUPS[m->group], sizeof(e.network) - 1);
  e.network[sizeof(e.network) - 1] = 0;
  if (m->personal || !strcmp(pass, "none")) e.password[0] = 0;
  else {
    strncpy(e.password, pass, sizeof(e.password) - 1);
    e.password[sizeof(e.password) - 1] = 0;
  }
  e.port = (uint16_t)port;
  e.group = m->group;
  return true;
}
