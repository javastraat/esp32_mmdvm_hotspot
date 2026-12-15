/*
 * ESP32 MMDVM Hotspot - glue for the web player's IMBE decoder (tools/voice-wasm/build.sh)
 * Copyright (c) 2025-2026 PD2EMC and PD8JO, MIT license (like the RadioFoundry code it calls)
 *
 * One decoder for the browser: the 11 bytes (88 bits) of a P25 voice frame in, 160 samples at 8 kHz out.
 * The decoder itself is RadioFoundry's core/mbe (MIT, with parts from mbelib, ISC), see dist/NOTICE.md.
 */
#include <string.h>
#include "imbe.h"

static imbe_dec_state_t ds;
static mbe_params_t dp;
static mbe_state_t ms;
static mbe_frame_t prev, cur;
static int32_t dbuf[MBE_BUF_WORDS];
static imbe_mem_t dm = {&ds, &dp, {&ms, &prev, &cur, dbuf}};
static uint8_t inb[IMBE_BYTES];
static int16_t outb[MBE_FRAME_LEN];

void imbe_reset(void) { imbe_dec_init(&dm); }           // a new call
uint8_t *imbe_in(void) { return inb; }                  // write the 11 bytes here
int16_t *imbe_out(void) { return outb; }                // 160 samples come out here
int imbe_samples(void) { return MBE_FRAME_LEN; }
// errs: what the frame's FEC corrected (IMBE_ERRS), 0 when unknown (the network carries no count)
int imbe_decode(int errs) { return imbe_dec_frame(&dm, inb, (uint8_t)errs, outb); }
