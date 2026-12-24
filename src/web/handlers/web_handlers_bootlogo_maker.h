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
 * web_handlers_bootlogo_maker.h - Boot screen maker routes (System Extras page, "Boot Screen Maker" card)
 *
 * The browser draws the logo (callsign text or a picture) and uploads the finished file:
 *   TFT boards:  TL01 colour logo, 320x170 RLE RGB565 -> /bootlogo_tft.bin
 *   OLED boards: 128x64 1-bit logo, 1024 bytes       -> /bootlogo.bin
 *
 * Routes:
 *   POST /api/bootlogo-maker?name=x  multipart upload of the logo file; a copy is kept as
 *                                    /bootlogos_tft/bootlogo_tft_x.bin (OLED: /bootlogos/bootlogo_x.bin)
 *   POST /api/bootlogo-maker/reset   back to the built-in boot screen (removes the file)
 *
 * TFT version from fernandofatech's CE fork (custom boot screen from the web page); OLED version added here.
 */

#ifndef WEB_HANDLERS_BOOTLOGO_MAKER_H
#define WEB_HANDLERS_BOOTLOGO_MAKER_H

void registerBootlogoMakerRoutes();

#endif // WEB_HANDLERS_BOOTLOGO_MAKER_H
