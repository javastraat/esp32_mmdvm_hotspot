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
 * bm_servers.h - Homebrew DMR masters built into the firmware
 *
 * The fallback list: the web form uses the list downloaded from pistar.uk (system_dmrhostdir.h) when it
 * is loaded, this one before that or when the download fails. This list is from fernandofatech's
 * Community Edition fork (9a98529), all credit to him.
 *
 * Every network here speaks the same Homebrew/MMDVM protocol, so only host, port and password
 * change. password == nullptr means a personal password from the network's self-care page
 * (BrandMeister "Hotspot Security", TGIF "User Security"); otherwise it is the public default.
 * Sources: pistar.uk DMR_Hosts.txt (06-Dec-2026) and the network pages.
 * XLX reflectors (port 62030) are not here: they have their own list and choice ("XLX reflector" in the
 * web form, src/system/system_xlxdir.h); a reflector can still be entered as a custom server.
 */

#ifndef WEB_COMMON_SERVER_UTILS_H
#define WEB_COMMON_SERVER_UTILS_H

#include <Arduino.h>

struct BMServer {
  const char* address;
  const char* name;
  const char* network;    // option group in the web form
  uint16_t    port;
  const char* password;   // public default, or nullptr for a personal password
};

inline constexpr BMServer bmServers[] = {
  {"2041.master.brandmeister.network", "2041 Netherlands", "BrandMeister", 62031, nullptr},
  {"44.148.230.201", "2001 Europe HAMNET", "BrandMeister", 62031, nullptr},
  {"2022.master.brandmeister.network", "2022 Greece", "BrandMeister", 62031, nullptr},
  {"2061.master.brandmeister.network", "2061 Belgium", "BrandMeister", 62031, nullptr},
  {"2081.master.brandmeister.network", "2081 France", "BrandMeister", 62031, nullptr},
  {"2082.master.brandmeister.network", "2082 France", "BrandMeister", 62031, nullptr},
  {"2141.master.brandmeister.network", "2141 Spain", "BrandMeister", 62031, nullptr},
  {"2162.master.brandmeister.network", "2162 Hungary", "BrandMeister", 62031, nullptr},
  {"2222.master.brandmeister.network", "2222 Italy", "BrandMeister", 62031, nullptr},
  {"2262.master.brandmeister.network", "2262 Romania", "BrandMeister", 62031, nullptr},
  {"2282.master.brandmeister.network", "2282 Switzerland", "BrandMeister", 62031, nullptr},
  {"2302.master.brandmeister.network", "2302 Czech Republic", "BrandMeister", 62031, nullptr},
  {"2322.master.brandmeister.network", "2322 Austria", "BrandMeister", 62031, nullptr},
  {"2341.master.brandmeister.network", "2341 United Kingdom", "BrandMeister", 62031, nullptr},
  {"2382.master.brandmeister.network", "2382 Denmark", "BrandMeister", 62031, nullptr},
  {"2402.master.brandmeister.network", "2402 Sweden", "BrandMeister", 62031, nullptr},
  {"2421.master.brandmeister.network", "2421 Norway", "BrandMeister", 62031, nullptr},
  {"2441.master.brandmeister.network", "2441 Finland", "BrandMeister", 62031, nullptr},
  {"2502.master.brandmeister.network", "2502 Russia", "BrandMeister", 62031, nullptr},
  {"2503.master.brandmeister.network", "2503 Russia", "BrandMeister", 62031, nullptr},
  {"23.111.17.39", "2551 Ukraine", "BrandMeister", 62031, nullptr},
  {"2602.master.brandmeister.network", "2602 Poland", "BrandMeister", 62031, nullptr},
  {"2621.master.brandmeister.network", "2621 Germany", "BrandMeister", 62031, nullptr},
  {"2622.master.brandmeister.network", "2622 Germany", "BrandMeister", 62031, nullptr},
  {"2682.master.brandmeister.network", "2682 Portugal", "BrandMeister", 62031, nullptr},
  {"2721.master.brandmeister.network", "2721 Ireland", "BrandMeister", 62031, nullptr},
  {"2841.master.brandmeister.network", "2841 Bulgaria", "BrandMeister", 62031, nullptr},
  {"2931.master.brandmeister.network", "2931 Slovenia", "BrandMeister", 62031, nullptr},
  {"3021.master.brandmeister.network", "3021 Canada", "BrandMeister", 62031, nullptr},
  {"3102.master.brandmeister.network", "3102 United States", "BrandMeister", 62031, nullptr},
  {"3103.master.brandmeister.network", "3103 United States", "BrandMeister", 62031, nullptr},
  {"3104.master.brandmeister.network", "3104 United States", "BrandMeister", 62031, nullptr},
  {"3341.master.brandmeister.network", "3341 Mexico", "BrandMeister", 62031, nullptr},
  {"4251.master.brandmeister.network", "4251 Israel", "BrandMeister", 62031, nullptr},
  {"4501.master.brandmeister.network", "4501 South Korea", "BrandMeister", 62031, nullptr},
  {"4602.master.brandmeister.network", "4602 China", "BrandMeister", 62031, nullptr},
  {"5021.master.brandmeister.network", "5021 Malaysia", "BrandMeister", 62031, nullptr},
  {"5051.master.brandmeister.network", "5051 Australia", "BrandMeister", 62031, nullptr},
  {"5151.master.brandmeister.network", "5151 Philippines", "BrandMeister", 62031, nullptr},
  {"6551.master.brandmeister.network", "6551 South Africa", "BrandMeister", 62031, nullptr},
  {"7242.master.brandmeister.network", "7242 Brazil", "BrandMeister", 62031, nullptr},
  {"7301.master.brandmeister.network", "7301 Chile", "BrandMeister", 62031, nullptr},
  {"tgif.network", "TGIF", "TGIF", 62031, nullptr},
  {"freedmr.network365.com.br", "Brazil", "FreeDMR", 62031, "passw0rd"},
  {"freedmreu.gb7fr.org.uk", "Europe (UK)", "FreeDMR", 62031, "passw0rd"},
  {"hotspots.freedmr.it", "Italy", "FreeDMR", 62031, "PASSWORD"},
  {"norway.freedmr.no", "Norway", "FreeDMR", 62031, "passw0rd"},
  {"freedmr.dvnz.nz", "New Zealand", "FreeDMR", 62031, "passw0rd"},
  {"7241.adn.systems", "7241 Brazil", "ADN Systems", 62031, "passw0rd"},
  {"2131.adn.systems", "2131 Andorra/Spain", "ADN Systems", 62031, "passw0rd"},
  {"2841.adn.systems", "2841 Bulgaria", "ADN Systems", 62031, "passw0rd"},
  {"7301.adn.systems", "7301 Chile", "ADN Systems", 62031, "passw0rd"},
  {"201.62.48.62", "Brazil", "DMR+ (IPSC2)", 55555, "PASSWORD"},
  {"191.252.103.40", "Brazil 2", "DMR+ (IPSC2)", 55555, "PASSWORD"},
  {"dmr.freestar.network", "Main", "SystemX (FreeSTAR)", 62031, "passw0rd"},
  {"europe.freestar.network", "Europe", "SystemX (FreeSTAR)", 62031, "passw0rd"},
  {"usa.freestar.network", "USA", "SystemX (FreeSTAR)", 62031, "passw0rd"},
  {"mx.freestar.network", "Mexico", "SystemX (FreeSTAR)", 62031, "passw0rd"},
};
inline constexpr int bmServerCount = sizeof(bmServers) / sizeof(bmServers[0]);

inline const BMServer *findKnownServer(const String &address) {
  for (int i = 0; i < bmServerCount; i++)
    if (address.equalsIgnoreCase(bmServers[i].address)) return &bmServers[i];
  return nullptr;
}

// Friendly name, e.g. "BrandMeister 7242 Brazil"
inline String getServerDisplayName(const String &serverAddress) {
  const BMServer *s = findKnownServer(serverAddress);
  return s ? String(s->network) + " " + s->name : serverAddress;
}

#endif // WEB_COMMON_SERVER_UTILS_H
