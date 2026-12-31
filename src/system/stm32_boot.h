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
 * stm32_boot.h - Erase and unlock the STM32 of the modem through its built-in serial bootloader
 *
 * Protocol: ST application note AN3155. No Arduino code here: test/test_stm32_boot.cpp runs it on
 * the Mac against a pretend chip. The Port that talks to the real chip is in modem_flasher.cpp:
 *   void write(const uint8_t *data, size_t length);
 *   int  read(uint32_t timeoutMs);     // one byte, -1 = nothing came
 *   bool restart();                    // reset into the bootloader and sync again
 *   void log(const char *text);
 */

#ifndef STM32_BOOT_H
#define STM32_BOOT_H

#include <cstddef>
#include <cstdint>
#include <cstdio>

enum class Stm32Erase {
  Ok,
  NoAnswer,          // the chip stopped answering
  Refused,           // it refuses to erase, and not because of a lock
  Locked,            // read protection is on: nothing can be erased or written until it is removed
  WriteProtected     // it said OK, but the old firmware is still there
};

struct Stm32Info {
  bool known = false;      // the chip answered the GET command
  uint8_t version = 0;     // 0x22 = 2.2
  bool cmd[256] = {};
};

static const uint8_t  STM32_ACK_BYTE = 0x79, STM32_NACK_BYTE = 0x1F;
static const uint32_t STM32_FLASH_ADDR = 0x08000000;
static const uint32_t STM32_ANSWER_MS = 2000;
static const uint32_t STM32_ERASE_MS = 60000;

// 1 = ACK, 0 = NACK, -1 = no answer
template <class Port> int stm32Ack(Port &p, uint32_t timeoutMs = STM32_ANSWER_MS) {
  for (int skipped = 0; skipped < 64; skipped++) {
    int b = p.read(timeoutMs);
    if (b < 0) return -1;
    if (b == STM32_ACK_BYTE) return 1;
    if (b == STM32_NACK_BYTE) return 0;
  }
  return -1;
}

template <class Port> int stm32Command(Port &p, uint8_t cmd) {
  const uint8_t b[2] = {cmd, (uint8_t)~cmd};
  p.write(b, 2);
  return stm32Ack(p);
}

// Which commands does this chip know? A locked chip answers this too.
template <class Port> Stm32Info stm32Get(Port &p) {
  Stm32Info info;
  if (stm32Command(p, 0x00) != 1) return info;
  int n = p.read(STM32_ANSWER_MS);                 // number of commands; the version comes first
  int v = n < 0 ? -1 : p.read(STM32_ANSWER_MS);
  if (v < 0) return info;
  for (int i = 0; i < n; i++) {
    int c = p.read(STM32_ANSWER_MS);
    if (c < 0) return Stm32Info();
    info.cmd[c] = true;
  }
  if (stm32Ack(p) != 1) return Stm32Info();
  info.version = (uint8_t)v;
  info.known = true;
  return info;
}

// 1 = read, 0 = the chip refuses the read command itself (locked), -1 = anything else
template <class Port> int stm32Read(Port &p, uint32_t addr, uint8_t *data, uint16_t length) {
  int r = stm32Command(p, 0x11);
  if (r != 1) return r;
  uint8_t a[5] = {(uint8_t)(addr >> 24), (uint8_t)(addr >> 16), (uint8_t)(addr >> 8), (uint8_t)addr, 0};
  a[4] = a[0] ^ a[1] ^ a[2] ^ a[3];
  p.write(a, 5);
  if (stm32Ack(p) != 1) return -1;
  const uint8_t n[2] = {(uint8_t)(length - 1), (uint8_t)~(length - 1)};
  p.write(n, 2);
  if (stm32Ack(p) != 1) return -1;
  for (uint16_t i = 0; i < length; i++) {
    int b = p.read(STM32_ANSWER_MS);
    if (b < 0) return -1;
    data[i] = (uint8_t)b;
  }
  return 1;
}

// Whole chip. Older bootloaders know 0x43 (Erase), newer ones 0x44 (Extended Erase), never both.
template <class Port> int stm32EraseWith(Port &p, uint8_t cmd) {
  int r = stm32Command(p, cmd);
  if (r != 1) return r;
  if (cmd == 0x43) { const uint8_t all[2] = {0xFF, 0x00};       p.write(all, 2); }
  else             { const uint8_t all[3] = {0xFF, 0xFF, 0x00}; p.write(all, 3); }
  return stm32Ack(p, STM32_ERASE_MS);
}

// Write-protected pages keep their content while the chip says OK: look at the start of every 4 KB.
// A chip that cannot be read back counts as empty, the write tells the rest.
template <class Port> bool stm32LooksEmpty(Port &p) {
  uint8_t b[16];
  for (uint32_t off = 0; off < 64 * 1024; off += 4096) {
    if (stm32Read(p, STM32_FLASH_ADDR + off, b, sizeof(b)) != 1) return true;
    for (uint8_t x : b) if (x != 0xFF) return false;
  }
  return true;
}

template <class Port> Stm32Erase stm32EraseOnce(Port &p) {
  Stm32Info info = stm32Get(p);
  char line[80];
  int r;
  if (info.known && (info.cmd[0x43] || info.cmd[0x44])) {
    uint8_t cmd = info.cmd[0x44] ? 0x44 : 0x43;
    snprintf(line, sizeof(line), "Bootloader %d.%d, erase command 0x%02X", info.version >> 4, info.version & 15, cmd);
    p.log(line);
    r = stm32EraseWith(p, cmd);
  } else {
    p.log("Bootloader does not list its commands, trying both erase commands");
    r = stm32EraseWith(p, 0x44);
    if (r == 0) r = stm32EraseWith(p, 0x43);
  }
  if (r == 1) return stm32LooksEmpty(p) ? Stm32Erase::Ok : Stm32Erase::WriteProtected;
  if (r < 0) return Stm32Erase::NoAnswer;
  uint8_t b;
  return stm32Read(p, STM32_FLASH_ADDR, &b, 1) == 0 ? Stm32Erase::Locked : Stm32Erase::Refused;
}

// Erase the modem. unlock = also remove a lock that is in the way. Removing the read protection (0x92)
// wipes the chip, that is how ST made it; removing the write protection is 0x73. The chip resets after both.
template <class Port> Stm32Erase stm32EraseChip(Port &p, bool unlock) {
  bool readDone = false, writeDone = false;
  for (;;) {
    Stm32Erase r = stm32EraseOnce(p);
    bool read = r == Stm32Erase::Locked, write = r == Stm32Erase::WriteProtected;
    if (!unlock || !(read || write) || (read ? readDone : writeDone)) return r;
    (read ? readDone : writeDone) = true;
    p.log(read ? "Removing the read protection (this wipes the modem)" : "Removing the write protection");
    if (stm32Command(p, read ? 0x92 : 0x73) != 1) return r;
    int done = stm32Ack(p, STM32_ERASE_MS);        // some chips reset before this second answer
    if (done == 0) return r;
    if (!p.restart()) return Stm32Erase::NoAnswer;
  }
}

// Is this a firmware file for the modem? The first two words of every STM32 program are the stack
// (in RAM) and the start address (in flash, odd). Catches an error page or another kind of file.
inline bool stm32LooksLikeFirmware(const uint8_t *d, size_t length) {
  if (!d || length < 1024) return false;
  uint32_t sp    = d[0] | d[1] << 8 | d[2] << 16 | (uint32_t)d[3] << 24;
  uint32_t start = d[4] | d[5] << 8 | d[6] << 16 | (uint32_t)d[7] << 24;
  return (sp >> 20) == 0x200 && (start >> 20) == 0x080 && (start & 1);
}

#endif // STM32_BOOT_H
