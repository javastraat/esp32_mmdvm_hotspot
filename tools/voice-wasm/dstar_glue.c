/*
 * ESP32 MMDVM Hotspot - glue for the web player's D-Star decoder (tools/voice-wasm/build.sh)
 * Copyright (c) 2025-2026 PD2EMC and PD8JO, MIT license (like the RadioFoundry code it calls)
 *
 * The 9 voice bytes (72 bits with FEC) of a D-Star voice frame in, as D-Star carries them, 160 samples at 8 kHz out.
 * The decoder is RadioFoundry's 2400 bit/s MBE codec, core/mbe/mbe2400.* (MIT, codebooks from mbelib, ISC), with
 * its Golay FEC (core/fec/golay.c), see dist/NOTICE.md. Checked: D-Star's silence frame 9E 8D 32 88 26 1A 3F 61 E8
 * decodes with no bit errors to silence.
 */
#include <string.h>
#include "mbe2400.h"

static mbe2400_state_t ds;
static mbe_params_t dp;
static mbe_state_t ms;
static mbe_frame_t prev, cur;
static int32_t dbuf[MBE_BUF_WORDS];
static mbe2400_mem_t dm = {&ds, &dp, {&ms, &prev, &cur, dbuf}};
static uint8_t inb[MBE2400_BYTES];
static int16_t outb[MBE_FRAME_LEN];

void dstar_reset(void) { mbe2400_dec_init(&dm); }       // a new call
uint8_t *dstar_in(void) { return inb; }                 // write the 9 bytes here
int16_t *dstar_out(void) { return outb; }               // 160 samples come out here
// Returns the number of bad frames in a row (0 = good); a bad frame repeats the last good one, then goes silent
int dstar_decode(void) { return mbe2400_dec_frame(&dm, inb, 0, outb); }
