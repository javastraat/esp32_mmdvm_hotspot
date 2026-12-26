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
 * system_dmrfavs.cpp - DMR favourite talkgroups, see system_dmrfavs.h
 * After fernandofatech's (PU2TQF) Community Edition fork, all credit to him.
 */
#include "src/system/system_dmrfavs.h"
#include <Preferences.h>
#include <vector>
#include "src/system/system_logger.h"
#include "src/system/system_dmrhostdir.h"   // dmrNetworkName()
#include "src/system/system_tgdir.h"        // BrandMeister talkgroup names
#include "src/system/bm_api_logic.h"        // bmNetOfHost()

extern String dmrServer;
extern bool dmrServerEspNow;
extern bool dmrXlxActive();

static DmrFav favs[DMR_MAX_FAVS];
static int favCount = 0;
static portMUX_TYPE favMux = portMUX_INITIALIZER_UNLOCKED;   // web task and TFT task

static int copyAll(DmrFav *out) {
  portENTER_CRITICAL(&favMux);
  int n = favCount;
  memcpy(out, favs, n * sizeof(DmrFav));
  portEXIT_CRITICAL(&favMux);
  return n;
}

static void putAll(const DmrFav *in, int n) {
  portENTER_CRITICAL(&favMux);
  memcpy(favs, in, n * sizeof(DmrFav));
  favCount = n;
  portEXIT_CRITICAL(&favMux);
}

void dmrFavsLoad(const String &text) {
  std::vector<DmrFav> tmp(DMR_MAX_FAVS);            // 1 KB: not on the TFT task's stack
  int n = dmrFavParse(text.c_str(), tmp.data());
  putAll(tmp.data(), n);
}

// NVS first, then the list in use: what is shown is what is saved
static bool store(const DmrFav *f, int n) {
  std::string s = dmrFavFormat(f, n);
  Preferences p;
  bool ok = false;
  if (p.begin("mmdvm", false)) {
    ok = p.putString("dmr_favs", s.c_str()) == s.length();
    p.end();
  }
  if (ok) putAll(f, n);
  else addLogMessage("[DMR] ERROR: could not save the favourite talkgroups (NVS full?)");
  return ok;
}

String dmrFavsNet() {
  if (dmrServerEspNow || dmrXlxActive()) return "";
  String n = dmrNetworkName();
  if (n.length() && !n.startsWith("Homebrew")) return n;   // "Homebrew (other)": many small networks, use the host
  if (bmNetOfHost(dmrServer.c_str()) == BMNET_TGIF) return "TGIF";
  char host[sizeof(DmrFav::net)];                   // a server that is in no list: its own name
  String h = dmrServer;
  h.toLowerCase();
  dmrFavClean(h.c_str(), h.length(), host, sizeof(host));
  return host;
}

int dmrFavsList(DmrFav *out) {
  String net = dmrFavsNet();
  int n = copyAll(out), k = 0;
  for (int i = 0; i < n; i++) if (net == out[i].net) { if (k != i) out[k] = out[i]; k++; }
  return k;
}

int dmrFavsTotal() { return favCount; }

bool dmrFavsHas(uint32_t tg) {
  String net = dmrFavsNet();
  portENTER_CRITICAL(&favMux);
  bool has = dmrFavFind(favs, favCount, net.c_str(), tg) >= 0;
  portEXIT_CRITICAL(&favMux);
  return has;
}

DmrFavResult dmrFavsAdd(uint32_t tg, const String &name) {
  String net = dmrFavsNet();
  String nm = name;
  nm.trim();
  if (!nm.length() && net == "BrandMeister") nm = tgDirName(tg);
  std::vector<DmrFav> tmp(DMR_MAX_FAVS);            // 1 KB: not on the TFT task's stack
  int n = copyAll(tmp.data());
  DmrFavResult r = dmrFavAdd(tmp.data(), n, net.c_str(), tg, nm.c_str());
  if (r != DFR_ADDED && r != DFR_RENAMED) return r;
  if (!store(tmp.data(), n)) return DFR_NOT_SAVED;
  addLogMessage("[DMR] Favourite TG " + String(tg) + (r == DFR_ADDED ? " added (" : " saved (") + net + ")");
  return r;
}

bool dmrFavsRemove(uint32_t tg) {
  String net = dmrFavsNet();
  std::vector<DmrFav> tmp(DMR_MAX_FAVS);            // 1 KB: not on the TFT task's stack
  int n = copyAll(tmp.data());
  if (!dmrFavRemove(tmp.data(), n, net.c_str(), tg) || !store(tmp.data(), n)) return false;
  addLogMessage("[DMR] Favourite TG " + String(tg) + " removed (" + net + ")");
  return true;
}

const char *dmrFavsResultText(DmrFavResult r) {
  switch (r) {
    case DFR_ADDED:      return "Added to favourites";
    case DFR_RENAMED:    return "Favourite saved";
    case DFR_BAD_TG:     return "Not a talkgroup that can be linked";
    case DFR_FULL:       return "Favourites are full (16): remove one first";
    case DFR_NO_NETWORK: return "Not available on this network";
    default:             return "Could not be saved (settings memory full?)";
  }
}
