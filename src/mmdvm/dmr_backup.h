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
 * dmr_backup.h - Which DMR server is next: the normal one or the backup server?
 *
 * The backup server (fallback master) and the way it takes turns come from the Community Edition by Fernando
 * Francisco Azevedo (fernandofatech, PU2TQF), used with credit.
 *
 * No Arduino code: test/test_dmr_backup.cpp runs it on the Mac. Used by mmdvm_dmr.cpp.
 *   - A round of logins without any answer: the other server is next. Not when our own network is down.
 *   - Refused (wrong password, ID not allowed): another server does not help, so stay. But a backup that refuses us
 *     sends us back to the normal server, or the hotspot would never get there again.
 *   - New settings: start with the normal server.
 */

#ifndef DMR_BACKUP_H
#define DMR_BACKUP_H

struct DmrBackup {
  volatile bool onBackup = false;                 // the other tasks read this (screens, web page)

  // true = the other server is next
  bool noAnswer(bool haveBackup, bool networkWorks) {
    if (!haveBackup) { onBackup = false; return false; }
    if (!networkWorks) return false;
    onBackup = !onBackup;
    return true;
  }
  // true = back to the normal server
  bool refused() { bool was = onBackup; onBackup = false; return was; }
  void settingsChanged() { onBackup = false; }
};

#endif // DMR_BACKUP_H
