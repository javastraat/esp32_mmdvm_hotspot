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
 * dmr_ambe.h - Bit errors in the AMBE+2 voice of a DMR burst (the BER that goes to the network)
 *
 * Same count as MMDVMHost CAMBEFEC::regenerateDMR: per AMBE frame, the bits Golay(24,12) corrects
 * in part a plus the bits Golay(23,12) corrects in part b (after removing the PRNG seeded by a);
 * part c has no protection. 3 frames per burst, so 0..141. DMRD byte 53.
 * The frame layout, PRNG and bit positions come from fernandofatech's CE fork (ysf2dmr_codec.cpp).
 */

#ifndef DMR_AMBE_H
#define DMR_AMBE_H

#include <stdint.h>

uint8_t dmrVoiceBurstErrors(const uint8_t burst[33]);

#endif
