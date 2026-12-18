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
 * voice_tap.h - copies the voice frames of the current call for the web player (/player)
 *
 * The hotspot never turns voice into sound: it hands the coded frames (Codec 2, IMBE, D-Star, AMBE+2) to the
 * browser, which decodes and plays them. A mode calls voiceTap...() for every voice frame it passes on
 * (network -> radio and radio -> network). Nothing is stored and no memory is taken until a player asks
 * (/api/voice); a player that stops asking for 10 s turns the tap off again.
 */
#pragma once

#include <Arduino.h>

enum VoiceCodec : uint8_t {
  VOICE_NONE     = 0,
  VOICE_C2_3200  = 1,    // Codec 2 3200: 8 bytes = 20 ms (M17 voice: two per 40 ms frame)
  VOICE_C2_1600  = 2,    // Codec 2 1600: 8 bytes = 40 ms (M17 voice+data: one per frame)
  VOICE_IMBE     = 3,    // IMBE 7200x4400: 11 bytes (88 bits after FEC) = 20 ms (P25: nine per LDU)
  VOICE_DSTAR    = 4,    // D-Star 3600x2400: 9 bytes (72 bits with FEC, as on air) = 20 ms
  VOICE_AMBE2    = 5,    // DMR AMBE+2 3600x2450: 9 bytes a frame (72 bits with FEC, MSB first, 20 ms); DMR 27 bytes
                         // = the 3 frames of a voice burst, YSF DN 27 + 18 bytes = the 5 frames of a YSF frame, NXDN 18 bytes = half a frame
};

// One coded voice frame (any task). len <= 32.
void voiceTapFrame(VoiceCodec codec, const uint8_t *data, uint8_t len);

// M17: the 16 byte payload of a stream frame; lsd = the LSD/LSF of that stream (its TYPE gives the codec)
void voiceTapM17(const uint8_t *lsd, const uint8_t *payload);

// P25 from the network: one record as it arrived (0x62..0x73 carry one IMBE each, 0x80 ends the call).
// Encrypted calls (LDU2 algorithm other than clear) are left out, from their first frame on.
void voiceTapP25Record(const uint8_t *rec, int len);
// P25 from the radio: the nine IMBE frames of an LDU (as the modem gave it); for an LDU2, algId is its
// algorithm (0x80 clear), which decides the frames held since the call started
void voiceTapP25Ldu(const uint8_t *frame, bool ldu2, uint8_t algId);

// D-Star (network and radio): a 12 byte voice frame; its first 9 bytes are the voice, the slow data is left out
void voiceTapDstar(const uint8_t *frame);

// DMR (network and radio): every burst of a call on `slot` (1 or 2). Voice bursts give their three AMBE+2 frames;
// a voice LC header tells whether the call is encrypted (privacy bit in the service options): those are left out.
// One slot at a time: the first one with voice, until it has been quiet for a second.
void voiceTapDmr(uint8_t slot, bool voice, bool lcHeader, const uint8_t *burst);

// YSF (network and radio): a 120-byte frame. Voice FR ("wide", VW): IMBE, as P25. V/D mode 2 (DN): its 5 AMBE+2
// frames, re-packed as DMR frames (VOICE_AMBE2, 27 + 18 bytes) with fernandofatech's ysf2dmr_codec. V/D mode 1 is
// left out.
void voiceTapYsf(const uint8_t *frame);

// NXDN (network and radio): the 33 bytes of the network form of every frame of a call. Voice gives its AMBE+2
// frames, re-coded into the 72-bit air (= DMR) layout (VOICE_AMBE2, 18 bytes = 2 frames); calls whose VCALL header
// says encrypted are left out.
void voiceTapNxdn(const uint8_t *net33);

// /api/voice?since=N: {"seq":<last>,"f":[[seq,codec,"hex"],...]}. since=0: only the current seq.
String voiceTapJson(uint32_t since);
