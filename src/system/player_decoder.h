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
 * player_decoder.h - the web player's voice decoders (voice.js: Codec 2, IMBE, D-Star, AMBE+2, tools/voice-wasm/) kept in LittleFS
 *
 * The player (/player) first asks the hotspot for /player/voice.js. When the hotspot has no copy yet (or
 * one of another version), it answers 404, the player takes the file from GitHub (jsDelivr) so the sound
 * starts at once, and then sends that file to the hotspot (a LAN upload, fine during a call). At every
 * Play the player also asks /api/player/decoder-status and hands over the copy it has (often from its own
 * cache) when the hotspot has none, e.g. after /player was deleted. As a backup
 * the hotspot also downloads its own copy in the background: through the list download
 * gate (system_dirgate.h: only while the radio is quiet), gzipped (~200 KB), and only when LittleFS has
 * room for it with a margin. No room or no internet: the player keeps using GitHub.
 * The copy is served gzipped (the browser unpacks it), so it costs no RAM.
 *
 * Third-party: Codec 2 (David Rowe and contributors, LGPL-2.1), Kiss FFT (Mark Borgerding, BSD-3-Clause),
 * RadioFoundry's IMBE and D-Star decoders (The RadioFoundry Authors, MIT; parts from mbelib, ISC), VA3BPF's AMBE+2
 * decoder for DMR (dmr-vocoder, Junqiang Shi VA3BPF / BG8AM, BSD + non-commercial clause, with his written permission
 * for amateur radio: https://github.com/va3bpf/OpenDMR/issues/572), Emscripten runtime -
 * see tools/voice-wasm/dist/NOTICE.md and THIRD_PARTY_NOTICES.md.
 */
#pragma once
#include <Arduino.h>

// The decoder that belongs to this firmware. Raise it when tools/voice-wasm/dist/ is rebuilt: every
// hotspot then fetches the new file the next time someone opens the player.
#define PLAYER_DECODER_VERSION "voice-3"

bool     playerDecoderReady();          // the right version is in LittleFS
void     playerDecoderRequest();        // the player asked: download when missing or outdated
void     playerDecoderRefresh();        // Server Lists "Refresh": download again
void     processPlayerDecoder();        // web server task
bool     playerDecoderServe();          // /player/voice.js: sends the file, false = not here (caller sends 404)
int      playerDecoderState();          // 0 none, 1 downloading, 2 ready, 3 failed
uint32_t playerDecoderSavedEpoch();     // when the copy was downloaded (0 = unknown)
int      playerDecoderHttpCode();
// POST /api/player/decoder?v=<version> (form upload): the player hands over the copy it loaded from GitHub
void     playerDecoderUpload();         // upload chunks
void     playerDecoderUploadDone();     // the answer
void     playerDecoderStatus();         // GET /api/player/decoder-status: {"ready":..,"room":..,"v":".."}
