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
 * system_dmrfavs.h - DMR favourite talkgroups (web DMR page, knob menu)
 *
 * NVS "mmdvm/dmr_favs" (one string, see dmrfav_logic.h), so the configuration export and the snapshots
 * carry them. A favourite belongs to the network it was added on; only those of the current DMR network
 * are listed. Linking one is dmrRequestLinkTg() (mmdvm_dmr.h): a short key-up, only when the user asks.
 *
 * The favourites (a list with names, link from the web and from the screen) come from fernandofatech's
 * (Fernando Francisco Azevedo, PU2TQF) Community Edition fork
 * (github.com/fernandofatech/esp32-mmdvm-hotspot-ce), all credit to him; written for this firmware with
 * the network added to each favourite.
 */
#pragma once
#include <Arduino.h>
#include "src/system/dmrfav_logic.h"

void         dmrFavsLoad(const String &text);       // loadSettings()
// The network the favourites belong to now: "BrandMeister", "TGIF", ..., the host name of a custom
// server; "" = none (XLX reflector, UniversalMesh relay)
String       dmrFavsNet();
int          dmrFavsList(DmrFav *out);              // of the current network, out[DMR_MAX_FAVS]
int          dmrFavsTotal();                        // of all networks
bool         dmrFavsHas(uint32_t tg);
DmrFavResult dmrFavsAdd(uint32_t tg, const String &name);   // "" = the BrandMeister name when known
bool         dmrFavsRemove(uint32_t tg);
const char  *dmrFavsResultText(DmrFavResult r);
