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
 * pocsag_codec.h - builds the POCSAG codewords and batches of one page (ITU-R M.584-2).
 * No Arduino code, tested on the computer: test/test_pocsag.cpp
 */

#pragma once
#include <stdint.h>
#include <string.h>
#include <vector>

// POCSAG protocol constants (ITU-R M.584-2)
#define POCSAG_SYNC_WORD        0x7CD215D8U
#define POCSAG_IDLE_WORD        0x7A89C197U
#define POCSAG_FRAME_WORDS      17U   // 1 sync + 16 data words
#define POCSAG_FRAME_BYTES      68U   // 17 * 4
#define POCSAG_RIC_MAX          2097151U   // 21 bits; above it the address word turns into a text word
#define POCSAG_FRAME_ADDRESSES  8U    // 8 address slots per batch

// --- POCSAG codeword check bits (ITU-R M.584-2, Annex 1) ---
// A codeword is 32 bits: bits 31..11 carry the 21 message bits (flag + 20),
// bits 10..1 are BCH(31,21) check bits, bit 0 makes the total parity even.
// BCH generator: g(x) = x^10 + x^9 + x^8 + x^6 + x^5 + x^3 + 1
static constexpr uint32_t POCSAG_BCH_GENERATOR = 0x769U;

inline void addBCHAndParity(uint32_t &word)
{
  // Remainder of (message · x^10) / g(x), computed on the 31-bit polynomial.
  uint32_t poly = word >> 1;                     // message in bits 30..10, zeros below
  poly &= ~0x3FFU;
  for (int bit = 30; bit >= 10; --bit) {
    if (poly & (1UL << bit))
      poly ^= POCSAG_BCH_GENERATOR << (bit - 10);
  }

  word = (word & 0xFFFFF800U) | (poly << 1);   // insert 10 check bits at 10..1
  word |= (uint32_t)__builtin_parity(word);    // even parity over all 32 bits
}

// --- Address codeword (ITU-R M.584-2) ---
// bit 31 = 0 (address flag), bits 30..13 = RIC without its lowest 3 bits
// (those select the frame in the batch), bits 12..11 = function bits:
// 0 = numeric, 1 = alert 1, 2 = alert 2, 3 = alphanumeric.
inline uint32_t makeAddressWord(uint32_t ric, uint8_t functional)
{
  uint32_t functionBits = (functional <= 3U) ? functional : 0U;
  uint32_t word = ((ric >> 3) << 13) | (functionBits << 11);
  addBCHAndParity(word);
  return word;
}

// --- Numeric message ---
// 4 bits per character, least significant bit first, 5 characters per codeword. The rest of the last
// codeword is filled with spaces: left at 0 it showed up on the pager as extra zeros.
inline std::vector<uint32_t> packNumeric(const char *message)
{
  static const char CHARS[] = "0123456789*U -)(";   // code 0..15
  std::vector<uint32_t> words;
  size_t len = strlen(message);
  if (len > 40U) len = 40U;
  for (size_t start = 0; start < len; start += 5U) {
    uint32_t word = 0x80000000U;                      // bit 31 = 1 marks a data codeword
    for (size_t i = 0; i < 5U; i++) {
      char c = start + i < len ? message[start + i] : ' ';
      const char *p = strchr(CHARS, c);
      uint32_t code = p && *p ? (uint32_t)(p - CHARS) : 12U;   // unknown = space
      for (int b = 0; b < 4; b++)
        if ((code >> b) & 1U) word |= 1UL << (30U - (i * 4U + b));
    }
    addBCHAndParity(word);
    words.push_back(word);
  }
  return words;
}

// --- Alphanumeric message (ITU-R M.584-2) ---
// Characters are 7-bit, sent least significant bit first, as one continuous
// bit stream spread over the 20 message bits (30..11) of data codewords
// (bit 31 = 1 marks a data codeword).
inline std::vector<uint32_t> packASCII(const char *message)
{
  size_t chars = strlen(message);
  if (chars > 80U) chars = 80U;
  const size_t totalBits = chars * 7U;

  std::vector<uint32_t> words;
  for (size_t start = 0; start < totalBits; start += 20U) {
    uint32_t word = 0x80000000U;
    for (size_t k = 0; k < 20U && start + k < totalBits; k++) {
      size_t bit = start + k;
      uint8_t ch = (uint8_t)message[bit / 7U];
      if ((ch >> (bit % 7U)) & 0x01U)
        word |= (1UL << (30U - k));
    }
    addBCHAndParity(word);
    words.push_back(word);
  }
  return words;
}

// --- The batches of one page ---
// A batch is a sync word and 8 frames of 2 codewords. The address goes in the frame the lowest 3 bits of the
// RIC choose, the text follows and runs on into the next batches (with one batch only, a RIC ending in
// frame 7 had room for 2 characters). At least one idle word after the text marks its end.
inline std::vector<uint32_t> pocsagBuildBatches(uint32_t ric, uint8_t functional, const std::vector<uint32_t> &text)
{
  std::vector<uint32_t> out;
  size_t pos = 1U + (ric % POCSAG_FRAME_ADDRESSES) * 2U, next = 0;
  bool addressed = false, ended = false;
  while (!ended) {
    size_t base = out.size();
    out.resize(base + POCSAG_FRAME_WORDS, POCSAG_IDLE_WORD);
    out[base] = POCSAG_SYNC_WORD;
    for (; pos < POCSAG_FRAME_WORDS; pos++) {
      if (!addressed) { out[base + pos] = makeAddressWord(ric, functional); addressed = true; }
      else if (next < text.size()) out[base + pos] = text[next++];
      else { ended = true; break; }
    }
    pos = 1;
  }
  return out;
}
