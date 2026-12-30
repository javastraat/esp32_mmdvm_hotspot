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
 * system_dirgate.h - one gate for all downloaded lists (DMR masters, BrandMeister talkgroups, XLX,
 * YSF, FCS, M17, P25, NXDN)
 *
 * A list download is an HTTPS request of up to a few hundred KB in the web server task: it needs
 * internal RAM for TLS (~40 KB without PSRAM; with PSRAM the TLS buffers are there and a few KB remain
 * internal) and keeps the web server busy while it runs. Run during a call or with
 * little RAM left, it starved the DMR network task (master timeout, reconnect) and hung the web page.
 * So every list asks here right before it downloads:
 *   - only when the radio has been quiet for a few seconds (no RF or network call, modem not on the
 *     air, no mode switch, no POCSAG), the network is up and enough internal RAM is free
 *   - one download at a time, with a short pause between two (the web server answers in between)
 *   - a failed download waits before the next try: 10 min, 30 min, 1 h, 3 h, then every 6 h
 * Loading a list from its LittleFS cache does not go through the gate (no network, milliseconds).
 * Optional (NVS "dir_pause", off by default): pause DMR during list downloads - the DMR task logs out
 * of the network (RPTCL) before the first download and logs in again 5 s after the last one (at most
 * 3 min, then no new pause for 10 min). Not with ESP-NOW, and not when another mode is active.
 * The Server Lists page (/system-lists) shows the state of every list and can refresh them.
 */
#pragma once
#include <Arduino.h>

enum DirList : uint8_t { DIRL_DMRHOST, DIRL_TG, DIRL_XLX, DIRL_YSF, DIRL_FCS, DIRL_M17, DIRL_P25, DIRL_NXDN, DIRL_DSTAR, DIRL_PLAYER, DIRL_BANDS, DIRL_COUNT };   // DIRL_PLAYER: web player decoder (player_decoder.h), DIRL_BANDS: system_bands.h

struct DirGateInfo {
  uint8_t       fails;        // failed downloads in a row
  bool          waiting;      // asked to download, the gate is closed (see dirGateWhyClosed)
  bool          running;      // downloading right now
  bool          tried;        // a download ran since boot
  bool          lastOk;       // result of the last download
  uint32_t      lastEpoch;    // when the last download ran (0 = clock not set)
  unsigned long retryInMs;    // 0 = may try now, else time left of the wait after a failure
};

const char *dirListName(DirList l);
void        dirGateTick();                 // web server task, every loop: notes when the radio was last busy
bool        dirGateDue(DirList l);         // false while a failed list waits for its next try
bool        dirGateOpen(DirList l);        // web server task, right before a download: false = not now, ask again
void        dirGateDone(DirList l, bool ok);
void        dirGateClearWait(DirList l);   // Refresh button: forget the wait after a failure
void        dirGateCancel(DirList l);      // a waiting download is not needed any more (got the data another way)
String      dirGateWhyClosed();
unsigned long dirGateQuietForMs();         // radio quiet and no list download waiting/running for this long (0 = busy now)            // "" = downloads may run now, else the reason
DirGateInfo dirGateInfo(DirList l);
// For the pages while a list waits: "waiting: radio busy (call on the air) (23 s), downloads anyway in
// 37 s", "downloading", or "" (not waiting). With PSRAM a list waits at most 60 s for a quiet radio.
String      dirGateWaitText(DirList l);
bool        dirGatePauseDmr();             // setting: pause DMR during list downloads
void        dirGateSetPauseDmr(bool on);   // saves it in NVS
bool        dirGateDmrPaused();            // DMR is logged out for a download right now
