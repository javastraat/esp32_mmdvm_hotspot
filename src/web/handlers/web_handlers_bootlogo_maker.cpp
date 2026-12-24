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
 * web_handlers_bootlogo_maker.cpp - Boot screen maker (see the .h for the routes)
 *
 * The logo is made in the browser (canvas) and arrives finished. The firmware checks it while it
 * streams in (TFT: "TL01" header, 320x170, run lengths that cover the screen exactly; OLED: exactly
 * 1024 bytes), writes a temp file and renames it over the live logo, so a bad upload never leaves a
 * broken boot screen behind.
 *
 * TFT version from fernandofatech's CE fork; OLED version added here.
 */

#include "src/web/handlers/web_handlers_bootlogo_maker.h"
#include "include/config.h"
#include "src/system/system_webserver.h"
#include "src/system/system_logger.h"
#include <LittleFS.h>

#if BOARD_HAS_TFT
#include "src/display/tft_display.h"           // tftReloadBootLogo()
static const char  *LOGO_PATH = "/bootlogo_tft.bin";
static const char  *LOGO_TMP  = "/bootlogo_tft.tmp";
static const int    LOGO_W = 320, LOGO_H = 170;
static const size_t LOGO_MAX = 120000;         // same limit as loadTftLogo()
#else
static const char  *LOGO_PATH = "/bootlogo.bin";
static const char  *LOGO_TMP  = "/bootlogo.tmp";
static const size_t LOGO_MAX = 1024;           // 128x64, 1 bit per pixel
#endif

// Upload state (one upload at a time: the web server handles one request at a time)
static File     logoFile;
static bool     logoError = false;
static String   logoErrorText;
static size_t   logoBytes = 0;
#if BOARD_HAS_TFT
static uint8_t  logoHdr[8];
static uint32_t logoPixels = 0;                // sum of the run lengths seen so far
#endif

static void logoFail(const String &why) {
  if (!logoError) logoErrorText = why;
  logoError = true;
  if (logoFile) logoFile.close();
  LittleFS.remove(LOGO_TMP);
}

// TFT: header "TL01" + width + height (little-endian), then runs of [count 1..255][lo][hi]
static void logoConsume(const uint8_t *buf, size_t len) {
#if BOARD_HAS_TFT
  for (size_t i = 0; i < len && !logoError; i++, logoBytes++) {
    uint8_t b = buf[i];
    if (logoBytes < 8) {
      logoHdr[logoBytes] = b;
      if (logoBytes == 7) {
        if (memcmp(logoHdr, "TL01", 4) != 0) logoFail("not a TL01 colour logo");
        else if ((logoHdr[4] | (logoHdr[5] << 8)) != LOGO_W || (logoHdr[6] | (logoHdr[7] << 8)) != LOGO_H)
          logoFail("the logo must be 320x170");
      }
    } else if ((logoBytes - 8) % 3 == 0) {
      if (b == 0) logoFail("bad run length");
      logoPixels += b;
    }
  }
#else
  logoBytes += len;
#endif
  if (!logoError && logoBytes > LOGO_MAX) logoFail("file too large (max " + String(LOGO_MAX) + " bytes)");
}

static void handleLogoUpload() {
  HTTPUpload &up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    logoError = false;
    logoErrorText = "";
    logoBytes = 0;
#if BOARD_HAS_TFT
    logoPixels = 0;
#endif
    LittleFS.remove(LOGO_TMP);
    logoFile = LittleFS.open(LOGO_TMP, "w");
    if (!logoFile) logoFail("cannot write to flash (LittleFS full?)");
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (logoError) return;
    logoConsume(up.buf, up.currentSize);
    if (!logoError && logoFile.write(up.buf, up.currentSize) != up.currentSize)
      logoFail("write error (LittleFS full?)");
  } else if (up.status == UPLOAD_FILE_END) {
    if (logoFile) logoFile.close();
  } else if (up.status == UPLOAD_FILE_ABORTED) {
    logoFail("upload aborted");
  }
}

static void handleLogoUploadDone() {
  if (!logoError) {
#if BOARD_HAS_TFT
    if (logoBytes < 8 || (logoBytes - 8) % 3 != 0 || logoPixels != (uint32_t)LOGO_W * LOGO_H)
      logoFail("the logo does not cover 320x170 exactly");
#else
    if (logoBytes != LOGO_MAX) logoFail("the logo must be exactly 1024 bytes (got " + String(logoBytes) + ")");
#endif
  }
  if (logoError) {
    server.send(400, "text/plain", "ERROR: " + logoErrorText);
    return;
  }
  LittleFS.remove(LOGO_PATH);
  if (!LittleFS.rename(LOGO_TMP, LOGO_PATH)) {
    LittleFS.remove(LOGO_TMP);
    server.send(500, "text/plain", "ERROR: could not save the logo");
    return;
  }
#if BOARD_HAS_TFT
  tftReloadBootLogo(true);                     // read again and shown on the screen for 3 s
  addLogMessage("[Web] Boot screen maker: new colour boot logo (" + String(logoBytes) + " bytes)");
  server.send(200, "text/plain", "OK: saved, shown now for 3 seconds and at every boot");
#else
  addLogMessage("[Web] Boot screen maker: new boot logo");
  server.send(200, "text/plain", "OK: saved, shown at the next boot");
#endif
}

static void handleLogoReset() {
  LittleFS.remove(LOGO_PATH);
#if BOARD_HAS_TFT
  tftReloadBootLogo(true);
#endif
  addLogMessage("[Web] Boot screen maker: back to the default boot screen");
  server.send(200, "text/plain", "OK: default boot screen restored");
}

void registerBootlogoMakerRoutes() {
  server.on("/api/bootlogo-maker",       HTTP_POST, handleLogoUploadDone, handleLogoUpload);
  server.on("/api/bootlogo-maker/reset", HTTP_POST, handleLogoReset);
}
