/*
 * ESP32 MMDVM Hotspot
 * Copyright (c) 2025-2026 PD2EMC and PD8JO
 *
 * Amateur Radio Non-Commercial License: free for licensed radio amateurs,
 * no commercial use without the written consent of the authors.
 * See LICENSE in the project root:
 * https://github.com/javastraat/esp32_mmdvm_hotspot
 */

// Host tests of the backup DMR server (src/mmdvm/dmr_backup.h). Build and run from the repo root:
//   c++ -std=c++17 -I. -o test_dmr_backup test/test_dmr_backup.cpp && ./test_dmr_backup
#include <cstdio>
#include "src/mmdvm/dmr_backup.h"

static int failures = 0, checks = 0;
#define CHECK(cond) do { checks++; if (!(cond)) { failures++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

enum Server { ANSWERS, SILENT, REFUSES };

// Rounds of logins as in the DMR task, until one server lets us in. Returns the rounds needed, 0 = not within max.
static int login(DmrBackup &b, bool haveBackup, Server normal, Server backup, bool network, int max) {
  for (int round = 1; round <= max; round++) {
    Server s = !network ? SILENT : (b.onBackup && haveBackup) ? backup : normal;
    if (s == ANSWERS) return round;
    if (s == REFUSES) b.refused(); else b.noAnswer(haveBackup, network);
  }
  return 0;
}

int main() {
  { DmrBackup b; CHECK(login(b, true, ANSWERS, ANSWERS, true, 9) == 1); CHECK(!b.onBackup); }   // normal day
  { DmrBackup b; CHECK(login(b, true, SILENT, ANSWERS, true, 9) == 2); CHECK(b.onBackup);       // server down
    CHECK(login(b, true, ANSWERS, ANSWERS, true, 9) == 1); CHECK(b.onBackup);                   // stays on the backup
    CHECK(login(b, true, ANSWERS, SILENT, true, 9) == 2); CHECK(!b.onBackup); }                 // backup down: back
  { DmrBackup b; CHECK(login(b, true, SILENT, SILENT, true, 7) == 0);                           // both down: takes turns
    CHECK(login(b, true, ANSWERS, SILENT, true, 2) > 0); CHECK(!b.onBackup); }
  { DmrBackup b; CHECK(login(b, false, SILENT, ANSWERS, true, 9) == 0); CHECK(!b.onBackup); }   // no backup filled in
  { DmrBackup b; CHECK(login(b, true, SILENT, ANSWERS, false, 9) == 0); CHECK(!b.onBackup); }   // own network down: stay
  { DmrBackup b; CHECK(login(b, true, REFUSES, ANSWERS, true, 9) == 0); CHECK(!b.onBackup); }   // wrong password: stay
  { DmrBackup b; b.noAnswer(true, true); CHECK(b.onBackup);                                     // backup refuses us
    CHECK(login(b, true, ANSWERS, REFUSES, true, 9) == 2); CHECK(!b.onBackup); }
  { DmrBackup b; CHECK(login(b, true, SILENT, REFUSES, true, 9) == 0);                          // keeps trying both
    CHECK(login(b, true, ANSWERS, REFUSES, true, 2) > 0); }
  { DmrBackup b; b.noAnswer(true, true); b.settingsChanged(); CHECK(!b.onBackup); }             // new settings
  { DmrBackup b; b.noAnswer(true, true); CHECK(b.onBackup); b.noAnswer(false, true); CHECK(!b.onBackup); }   // backup removed
  printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
