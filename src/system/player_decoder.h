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
 * player_decoder.h - the web player's voice decoder (Codec 2, tools/codec2-wasm/) kept in LittleFS
 *
 * The player (/player) first asks the hotspot for /player/codec2.js. When the hotspot has no copy yet (or
 * one of another version), it answers 404, the player takes the file from GitHub (jsDelivr) so the sound
 * starts at once, and the hotspot downloads its own copy in the background: through the list download
 * gate (system_dirgate.h: only while the radio is quiet), gzipped (~156 KB), and only when LittleFS has
 * room for it with a margin. No room or no internet: the player keeps using GitHub.
 * The copy is served gzipped (the browser unpacks it), so it costs no RAM.
 *
 * Third-party: Codec 2 (David Rowe and contributors, LGPL-2.1), Kiss FFT (Mark Borgerding, BSD-3-Clause),
 * Emscripten runtime - see tools/codec2-wasm/dist/NOTICE.md and THIRD_PARTY_NOTICES.md.
 */
#pragma once
#include <Arduino.h>

// The decoder that belongs to this firmware. Raise it when tools/codec2-wasm/dist/ is rebuilt: every
// hotspot then fetches the new file the next time someone opens the player.
#define PLAYER_DECODER_VERSION "c2-1.3.0-1"

bool     playerDecoderReady();          // the right version is in LittleFS
void     playerDecoderRequest();        // the player asked: download when missing or outdated
void     playerDecoderRefresh();        // Server Lists "Refresh": download again
void     processPlayerDecoder();        // web server task
bool     playerDecoderServe();          // /player/codec2.js: sends the file, false = not here (caller sends 404)
int      playerDecoderState();          // 0 none, 1 downloading, 2 ready, 3 failed
uint32_t playerDecoderSavedEpoch();     // when the copy was downloaded (0 = unknown)
int      playerDecoderHttpCode();
