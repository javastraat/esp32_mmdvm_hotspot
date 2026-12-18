/*
 * ESP32 MMDVM Hotspot - glue for the web player's DMR decoder (tools/voice-wasm/build.sh)
 * Copyright (c) 2025-2026 PD2EMC and PD8JO, MIT license
 *
 * One AMBE+2 frame in (9 bytes: the 72 channel bits with FEC, MSB first, as a DMR voice burst carries three of them),
 * 160 samples at 8 kHz out.
 *
 * The decoder is VA3BPF's dmr-vocoder (c/ambe, fixed point), our own AMBE+2-compatible implementation by Junqiang Shi,
 * VA3BPF / BG8AM - https://github.com/va3bpf/dmr-vocoder, part of OpenDMR (https://github.com/va3bpf/OpenDMR).
 * Its licence is BSD with a non-commercial clause (dist/licenses/DMR-VOCODER-VA3BPF.txt); the decoder and its tables
 * are ported from mbelib (ISC). Used here with his written permission for amateur radio, in this firmware and its web
 * page: https://github.com/va3bpf/OpenDMR/issues/572. Any commercial use, including hardware sold with it on, needs a
 * separate written permission from VA3BPF. No patent rights are granted: AMBE+2 is DVSI's technology.
 * Thank you, Junqiang!
 */
#include "ambe.h"

static ambe_decoder ad;
static uint8_t inb[9];
static int16_t outb[AMBE_N];

void ambe_reset(void) { ambe_dec_init(&ad); }          // a new call
uint8_t *ambe_in(void) { return inb; }                  // write the 9 bytes here
int16_t *ambe_out(void) { return outb; }                // 160 samples come out here
// Returns the frame kind: 'V' voice, 'R' repeat, 'E' erasure, 'T' tone, 'M' muted
int ambe_decode(void) { return ambe_dec_frame(&ad, inb, outb); }
