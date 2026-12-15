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
 * The hotspot never turns voice into sound: it hands the coded frames (Codec 2, later AMBE/IMBE) to the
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
};

// One coded voice frame (any task). len <= 32.
void voiceTapFrame(VoiceCodec codec, const uint8_t *data, uint8_t len);

// M17: the 16 byte payload of a stream frame; lsd = the LSD/LSF of that stream (its TYPE gives the codec)
void voiceTapM17(const uint8_t *lsd, const uint8_t *payload);

// /api/voice?since=N: {"seq":<last>,"f":[[seq,codec,"hex"],...]}. since=0: only the current seq.
String voiceTapJson(uint32_t since);
