/*
 * ESP32 MMDVM Hotspot
 * Copyright (c) 2025-2026 PD2EMC and PD8JO
 *
 * Amateur Radio Non-Commercial License: free for licensed radio amateurs,
 * no commercial use without the written consent of the authors.
 * See LICENSE in the project root:
 * https://github.com/javastraat/esp32_mmdvm_hotspot
 */

// Host tests of the modem erase and unlock (src/system/stm32_boot.h) against a pretend STM32.
// Build and run from the repo root (modem files as arguments are checked too):
//   c++ -std=c++17 -I. -o test_stm32_boot test/test_stm32_boot.cpp && ./test_stm32_boot firmware/mmdvm/*.bin
#include <cstdio>
#include <deque>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
#include "src/system/stm32_boot.h"

static int failures = 0, checks = 0;
#define CHECK(cond) do { checks++; if (!(cond)) { failures++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

struct Chip {
  // the chip
  uint8_t eraseCmd = 0x43;
  bool locked = false, protectedPages = false, hasGet = true, dead = false, silentReset = false, unlockWorks = true, canRead = true;
  bool full = true;                  // old firmware is in it
  // what happened
  int erased = 0, unlocked = 0, restarts = 0, wrongErase = 0;
  std::string logText;

  std::vector<uint8_t> in; std::deque<uint8_t> out; int state = 0; uint32_t addr = 0; bool down = false;
  void ack() { out.push_back(0x79); } void nack() { out.push_back(0x1F); }

  void write(const uint8_t *d, size_t n) {
    if (dead || down) return;
    in.insert(in.end(), d, d + n);
    if (state == 0 && in.size() >= 2) {
      uint8_t c = in[0]; CHECK((uint8_t)~in[0] == in[1]); in.clear();
      if (c == 0x00 && hasGet) {
        std::vector<uint8_t> l = {0x00, 0x01, 0x02, 0x11, 0x21, 0x31, eraseCmd, 0x63, 0x73, 0x82, 0x92};
        ack(); out.push_back((uint8_t)l.size()); out.push_back(eraseCmd == 0x43 ? 0x22 : 0x30);
        for (uint8_t x : l) out.push_back(x);
        ack();
      } else if (c == 0x11 && !locked && canRead) { ack(); state = 1; }
      else if (c == eraseCmd && !locked) { ack(); state = 3; }
      else if (c == 0x92 && unlockWorks) { ack(); locked = false; full = false; unlocked++; down = true; if (!silentReset) ack(); }
      else if (c == 0x73 && !locked) { ack(); protectedPages = false; unlocked++; down = true; if (!silentReset) ack(); }
      else { if (c == 0x43 || c == 0x44) wrongErase += c != eraseCmd; nack(); }
    } else if (state == 1 && in.size() >= 5) {
      CHECK((in[0] ^ in[1] ^ in[2] ^ in[3]) == in[4]);
      addr = (uint32_t)in[0] << 24 | in[1] << 16 | in[2] << 8 | in[3]; in.clear();
      CHECK(addr >= 0x08000000 && addr < 0x08010000);
      ack(); state = 2;
    } else if (state == 2 && in.size() >= 2) {
      CHECK((uint8_t)~in[0] == in[1]); int n2 = in[0] + 1; in.clear(); ack();
      for (int i = 0; i < n2; i++) out.push_back(full ? (uint8_t)(0x79 - (i & 1)) : 0xFF);   // 0x79 in the data is not an ACK
      state = 0;
    } else if (state == 3 && in.size() >= (eraseCmd == 0x43 ? 2u : 3u)) {
      CHECK(eraseCmd == 0x43 ? (in[0] == 0xFF && in[1] == 0x00) : (in[0] == 0xFF && in[1] == 0xFF && in[2] == 0x00));
      in.clear(); erased++; if (!protectedPages) full = false; ack(); state = 0;
    }
  }
  int read(uint32_t) { if (out.empty()) return -1; int b = out.front(); out.pop_front(); return b; }
  bool restart() { restarts++; out.clear(); in.clear(); state = 0; down = false; return !dead; }
  void log(const char *t) { logText += t; logText += '\n'; }
};

int main(int argc, char **argv) {
  { Chip c; CHECK(stm32EraseChip(c, false) == Stm32Erase::Ok && !c.full && c.wrongErase == 0 && c.restarts == 0);   // old bootloader
    CHECK(c.logText.find("2.2, erase command 0x43") != std::string::npos && c.out.empty()); }
  { Chip c; c.eraseCmd = 0x44; CHECK(stm32EraseChip(c, false) == Stm32Erase::Ok && !c.full && c.wrongErase == 0);  // new one, as before
    CHECK(c.logText.find("3.0, erase command 0x44") != std::string::npos); }
  { Chip c; c.hasGet = false; CHECK(stm32EraseChip(c, false) == Stm32Erase::Ok && c.wrongErase == 1); }             // no list: tries both
  { Chip c; c.hasGet = false; c.eraseCmd = 0x44; CHECK(stm32EraseChip(c, false) == Stm32Erase::Ok && c.wrongErase == 0); }

  for (uint8_t cmd : {0x43, 0x44}) for (bool silent : {false, true}) {                                            // locked
    Chip c; c.eraseCmd = cmd; c.locked = true; c.silentReset = silent;
    CHECK(stm32EraseChip(c, false) == Stm32Erase::Locked && c.full && c.unlocked == 0 && c.restarts == 0);          // never without asking
    CHECK(stm32EraseChip(c, true) == Stm32Erase::Ok && !c.full && c.unlocked == 1 && c.restarts == 1);
  }
  { Chip c; c.protectedPages = true; CHECK(stm32EraseChip(c, false) == Stm32Erase::WriteProtected && c.full && c.unlocked == 0);
    CHECK(stm32EraseChip(c, true) == Stm32Erase::Ok && !c.full && c.unlocked == 1); }
  { Chip c; c.locked = true; c.unlockWorks = false; CHECK(stm32EraseChip(c, true) == Stm32Erase::Locked && c.full); }  // no endless loop
  { Chip c; CHECK(stm32EraseChip(c, true) == Stm32Erase::Ok && c.unlocked == 0); }                                  // nothing to unlock
  { Chip c; c.canRead = false; CHECK(stm32EraseChip(c, false) == Stm32Erase::Ok); }                                // cannot check: go on
  { Chip c; c.dead = true; CHECK(stm32EraseChip(c, true) == Stm32Erase::NoAnswer); }

  std::vector<uint8_t> f(2048, 0); f[2] = 0; f[3] = 0x20; f[1] = 0x50; f[4] = 0x01; f[5] = 0x20; f[7] = 0x08;
  CHECK(stm32LooksLikeFirmware(f.data(), f.size()) && !stm32LooksLikeFirmware(f.data(), 100) && !stm32LooksLikeFirmware(nullptr, 5000));
  std::string html(3000, ' '); html.replace(0, 15, "<!DOCTYPE html>");
  CHECK(!stm32LooksLikeFirmware((const uint8_t *)html.data(), html.size()));
  std::vector<uint8_t> esp(4096, 0xFF); esp[0] = 0xE9; CHECK(!stm32LooksLikeFirmware(esp.data(), esp.size()));      // a hotspot update file
  for (int i = 1; i < argc; i++) {
    std::ifstream s(argv[i], std::ios::binary); std::vector<uint8_t> b((std::istreambuf_iterator<char>(s)), {});
    bool ok = stm32LooksLikeFirmware(b.data(), b.size()); if (!ok) printf("not accepted: %s\n", argv[i]); CHECK(ok);
  }

  printf("%d checks, %d failures\n", checks, failures);
  return failures != 0;
}
