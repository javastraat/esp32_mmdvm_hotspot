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
 * web_handlers_bootlogos.cpp — Bootlogos Package Installer
 *
 * Downloads the boot logo ZIP from GitHub via HTTPS and extracts each .bin file to
 * either LittleFS or SD card — bootlogos.zip → /bootlogos on OLED boards,
 * bootlogo_tft.zip → /bootlogos_tft on TFT boards (BOARD_HAS_TFT, compile-time).
 *
 * ZIP local file headers are parsed in-memory; DEFLATE entries are
 * decompressed with tinfl_decompress_mem_to_mem() from the ESP32 ROM
 * (via esp_rom/include/miniz.h — available without any extra library).
 *
 * Routes:
 *   POST /api/bootlogos/install?target=littlefs|sdcard
 *   GET  /api/bootlogos/status
 */

#include "src/web/handlers/web_handlers_bootlogos.h"
#include "src/system/system_webserver.h"
#include "src/system/system_logger.h"
#include "src/system/system_sdcard.h"
#include <LittleFS.h>
#include <SD.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>

#include "src/system/system_heapdebug.h"
extern "C" {
#include "miniz.h"   // ESP-IDF ROM miniz (esp_rom/include/miniz.h)
                     // Provides tinfl_decompress() for raw DEFLATE
}

// Direct raw URL (avoids github.com redirect). TFT boards get the colour logo pack
// (/bootlogo_tft.bin format) from images/bootlogos_tft/, OLED boards the monochrome
// pack (/bootlogo.bin format) from images/bootlogos/ — same ZIP layout (flat .bin files),
// same extraction code below, only the source/destination differ.
#if BOARD_HAS_TFT
#define BOOTLOGOS_ZIP_URL \
  "https://raw.githubusercontent.com/javastraat/esp32_mmdvm_hotspot/main/images/bootlogos_tft/bootlogo_tft.zip"
#define BOOTLOGOS_DEST_DIR "/bootlogos_tft"
#else
#define BOOTLOGOS_ZIP_URL \
  "https://raw.githubusercontent.com/javastraat/esp32_mmdvm_hotspot/main/images/bootlogos/bootlogos.zip"
#define BOOTLOGOS_DEST_DIR "/bootlogos"
#endif

// ── Status globals (read by status endpoint) ─────────────────────────────────
volatile bool   bootlogosInstallRequested = false;
String          bootlogosInstallTarget    = "";   // "littlefs" or "sdcard"
volatile bool   bootlogosInstallActive    = false;
volatile int    bootlogosInstallProgress  = 0;    // 0-100
volatile int    bootlogosFilesInstalled   = 0;
String          bootlogosInstallStatus    = "Idle";

// ── Externals ─────────────────────────────────────────────────────────────────
extern bool               sdCardMounted;
extern SemaphoreHandle_t  sdCardMutex;

// ── ZIP helper macros ─────────────────────────────────────────────────────────
#define ZIP_SIG_LOCAL  0x04034b50UL
#define ZIP_SIG_CDIR   0x02014b50UL
#define LE16(p) ((uint16_t)((p)[0] | ((p)[1] << 8)))
#define LE32(p) ((uint32_t)((p)[0] | ((p)[1]<<8) | ((p)[2]<<16) | ((p)[3]<<24)))

// ─────────────────────────────────────────────────────────────────────────────
// Step 1: download the ZIP. Runs in the web server task (its existing stack): an HTTPS connection
// needs ~45 KB of internal RAM, which together with a separate task stack did not fit (HTTP -1).
// Returns the buffer (malloc'd, > 4 KB → PSRAM) or nullptr on error (status already set).
// ─────────────────────────────────────────────────────────────────────────────
static uint8_t *downloadBootlogosZip(size_t &zipSizeOut)
{
  zipSizeOut = 0;
  HTTPClient http;
  http.setConnectTimeout(5000);
  http.setTimeout(30000);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.begin(BOOTLOGOS_ZIP_URL);

  int httpCode = http.GET();
  HEAP_MARK("after GET bootlogos #1");
  if (httpCode != HTTP_CODE_OK) {
    bootlogosInstallStatus = "ERROR: HTTP " + String(httpCode);
    addLogMessage("[Bootlogos] HTTP error: " + String(httpCode));
    bootlogosInstallActive = false;
    http.end();
    return nullptr;
  }

  int zipContentLen = http.getSize();  // -1 if unknown
  // Allocate the exact known size (PSRAM, > 4 KB), capped at 4 MB as a sane upper bound; falls
  // back to the cap itself only if Content-Length is unknown. Was capped at 512 KB regardless of
  // the real size, silently truncating any ZIP bigger than that (found 2026-12-07: the TFT colour
  // pack is 833 KB, truncation meant the EOCD record at the end of the file never got downloaded).
  int bufLen = (zipContentLen > 0 && zipContentLen <= 4 * 1024 * 1024)
               ? zipContentLen : 4 * 1024 * 1024;

  uint8_t *zipBuf = (uint8_t *)malloc(bufLen);
  if (!zipBuf) {
    bootlogosInstallStatus = "ERROR: Out of memory (" + String(bufLen) + " B)";
    addLogMessage("[Bootlogos] ERROR: malloc failed for " + String(bufLen) + " bytes");
    bootlogosInstallActive = false;
    http.end();
    return nullptr;
  }

  // ── 2. Stream into buffer ────────────────────────────────────────────────
  bootlogosInstallStatus = "Downloading...";
  WiFiClient *stream   = http.getStreamPtr();
  size_t      totalRead = 0;
  unsigned long lastDataMs = millis();

  while (totalRead < (size_t)bufLen) {


    size_t avail = stream->available();
    if (avail) {
      lastDataMs = millis();
      size_t chunk = min(avail, (size_t)(bufLen - totalRead));
      chunk = min(chunk, (size_t)2048);
      int n = stream->readBytes(zipBuf + totalRead, chunk);
      if (n > 0) {
        totalRead += n;
        if (zipContentLen > 0)
          bootlogosInstallProgress = (int)((totalRead * 50UL) / zipContentLen);
      }
    } else {
      if (millis() - lastDataMs > 15000) {
        bootlogosInstallStatus = "ERROR: Stream timeout";
        addLogMessage("[Bootlogos] ERROR: stream timeout after 15 s");
        free(zipBuf);
        bootlogosInstallActive = false;
        http.end();
        return nullptr;
      }
      vTaskDelay(10 / portTICK_PERIOD_MS);
    }
    if (!http.connected() && stream->available() == 0) break;
  }
  http.end();

  size_t zipSize = totalRead;
  addLogMessage("[Bootlogos] Downloaded " + String(zipSize) + " bytes");

  if (zipSize < 30) {
    bootlogosInstallStatus = "ERROR: ZIP too small";
    addLogMessage("[Bootlogos] ERROR: downloaded data too small to be a ZIP");
    free(zipBuf);
    bootlogosInstallActive = false;
    return nullptr;
  }
  zipSizeOut = zipSize;
  return zipBuf;
}

// ─────────────────────────────────────────────────────────────────────────────
// Step 2: extract the ZIP (separate task, no HTTPS connection open any more). Frees zipBuf.
// ─────────────────────────────────────────────────────────────────────────────
static void extractBootlogosZip(uint8_t *zipBuf, size_t zipSize, bool toLittleFS)
{
  // ── 3. Create the destination directory ─────────────────────────────────
  bootlogosInstallStatus = "Extracting...";

  if (toLittleFS) {
    if (!LittleFS.exists(BOOTLOGOS_DEST_DIR))
      LittleFS.mkdir(BOOTLOGOS_DEST_DIR);
  } else {
    if (xSemaphoreTake(sdCardMutex, pdMS_TO_TICKS(5000)) == pdTRUE) {
      if (!SD.exists(BOOTLOGOS_DEST_DIR))
        SD.mkdir(BOOTLOGOS_DEST_DIR);
      xSemaphoreGive(sdCardMutex);
    }
  }

  // ── 4. Parse ZIP via central directory (reliable even when local headers ──
  //       have compSize=0/uncompSize=0 due to flag bit 3 / data descriptors)
  #define ZIP_SIG_CDIR_END  0x06054b50UL

  int fileCount = 0;

  // Find EOCD by scanning backward from end of buffer
  int32_t eocdPos = -1;
  for (int32_t i = (int32_t)zipSize - 22; i >= 0; i--) {
    if (LE32(zipBuf + i) == ZIP_SIG_CDIR_END) { eocdPos = i; break; }
  }
  if (eocdPos < 0) {
    bootlogosInstallStatus = "ERROR: No EOCD in ZIP";
    addLogMessage("[Bootlogos] ERROR: EOCD signature not found");
    free(zipBuf); bootlogosInstallActive = false; return;
  }

  uint16_t numEntries = LE16(zipBuf + eocdPos + 10);
  uint32_t cdOffset   = LE32(zipBuf + eocdPos + 16);
  addLogMessage("[Bootlogos] ZIP: " + String(numEntries) + " entries, CD @ " + String(cdOffset));

  if (cdOffset + 46 > zipSize) {
    bootlogosInstallStatus = "ERROR: CD out of range";
    addLogMessage("[Bootlogos] ERROR: central directory offset out of bounds");
    free(zipBuf); bootlogosInstallActive = false; return;
  }

  // Enough room on LittleFS? Sum of the unpacked files (a file already there is overwritten, so its
  // size counts as free) plus one 4 KB block per file and 64 KB to spare. Checked before writing, so a
  // full flash never ends with half a logo pack and no room for the lists and settings.
  if (toLittleFS) {
    size_t need = 64 * 1024, freeB = LittleFS.totalBytes() - LittleFS.usedBytes();
    uint32_t p = cdOffset;
    for (uint16_t e = 0; e < numEntries && p + 46 <= zipSize && LE32(zipBuf + p) == ZIP_SIG_CDIR; e++) {
      uint32_t usz = LE32(zipBuf + p + 24);
      uint16_t fl = LE16(zipBuf + p + 28), xl = LE16(zipBuf + p + 30), cl = LE16(zipBuf + p + 32);
      char fn[128] = {};
      memcpy(fn, zipBuf + p + 46, min<size_t>(fl, sizeof(fn) - 1));
      p += 46 + fl + xl + cl;
      size_t n = strlen(fn);
      const char *b = strrchr(fn, '/');
      b = b ? b + 1 : fn;
      if (!n || fn[n - 1] == '/' || !b[0] || b[0] == '.') continue;
      need += usz + 4096;
      File old = LittleFS.open(String(BOOTLOGOS_DEST_DIR) + "/" + b, "r");
      if (old) { freeB += old.size(); old.close(); }
    }
    if (need > freeB) {
      bootlogosInstallStatus = "ERROR: not enough space on flash: needs " + String(need / 1024) + " KB, " +
                               String(freeB / 1024) + " KB free";
      addLogMessage("[Bootlogos] " + bootlogosInstallStatus);
      free(zipBuf); bootlogosInstallActive = false; return;
    }
  }

  // Walk central directory entries — they always carry correct compSize/uncompSize
  uint32_t cdPos = cdOffset;
  for (uint16_t entry = 0; entry < numEntries && cdPos + 46 <= zipSize; entry++) {
    if (LE32(zipBuf + cdPos) != ZIP_SIG_CDIR) break;

    uint16_t method      = LE16(zipBuf + cdPos + 10);
    uint32_t compSize    = LE32(zipBuf + cdPos + 20);
    uint32_t uncompSize  = LE32(zipBuf + cdPos + 24);
    uint16_t fnLen       = LE16(zipBuf + cdPos + 28);
    uint16_t extLen      = LE16(zipBuf + cdPos + 30);
    uint16_t commentLen  = LE16(zipBuf + cdPos + 32);
    uint32_t localOffset = LE32(zipBuf + cdPos + 42);

    // Read filename from CD entry
    char fname[256] = {};
    uint16_t copyLen = (fnLen < 255) ? fnLen : 254;
    if (cdPos + 46 + copyLen <= zipSize)
      memcpy(fname, zipBuf + cdPos + 46, copyLen);

    // Advance past this CD entry
    cdPos += 46 + fnLen + extLen + commentLen;

    // Skip directories
    size_t fnameLen = strlen(fname);
    if (fnameLen == 0 || fname[fnameLen - 1] == '/') continue;

    // Get basename
    const char *base = strrchr(fname, '/');
    base = base ? base + 1 : fname;
    if (strlen(base) == 0) continue;

    // Skip macOS resource fork files (._filename)
    if (base[0] == '.') continue;

    // Locate compressed data via local file header
    if (localOffset + 30 > zipSize) continue;
    uint16_t lhFnLen  = LE16(zipBuf + localOffset + 26);
    uint16_t lhExtLen = LE16(zipBuf + localOffset + 28);
    uint32_t dataOff  = localOffset + 30 + lhFnLen + lhExtLen;
    if (dataOff + compSize > zipSize) {
      addLogMessage("[Bootlogos] WARNING: data for " + String(base) + " out of bounds");
      continue;
    }

    uint8_t *dataPtr  = zipBuf + dataOff;
    String   destPath = String(BOOTLOGOS_DEST_DIR) + "/" + String(base);
    bool     writeOk  = false;

    // ── Decompress if needed ──────────────────────────────────────────────
    uint8_t *writeData = dataPtr;
    size_t   writeLen  = compSize;
    uint8_t *inflated  = nullptr;

    if (method == 8 && uncompSize > 0) {          // raw DEFLATE
      inflated = (uint8_t *)malloc(uncompSize);
      // Decompressor state (~11 KB) on the heap (> 4 KB → PSRAM), not on the task stack
      tinfl_decompressor *decomp = inflated ? (tinfl_decompressor *)malloc(sizeof(tinfl_decompressor)) : nullptr;
      if (inflated && decomp) {
        tinfl_init(decomp);
        size_t inBytes = compSize, outBytes = uncompSize;
        tinfl_status st = tinfl_decompress(decomp, dataPtr, &inBytes, inflated, inflated, &outBytes,
                                           TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF);
        free(decomp);
        if (st == TINFL_STATUS_DONE) {
          writeData = inflated;
          writeLen  = outBytes;
        } else {
          free(inflated); inflated = nullptr;
          addLogMessage("[Bootlogos] WARNING: decompress failed for " + String(base));
        }
      } else {
        if (decomp) free(decomp);
        if (inflated) { free(inflated); inflated = nullptr; }
        addLogMessage("[Bootlogos] WARNING: malloc failed for " + String(base));
      }
    } else if (method != 0) {
      addLogMessage("[Bootlogos] WARNING: unsupported method " +
                    String(method) + " for " + String(base));
    }

    if (toLittleFS) {
      File f = LittleFS.open(destPath, "w");
      if (f) { f.write(writeData, writeLen); f.close(); writeOk = true; }
    } else {
      if (xSemaphoreTake(sdCardMutex, pdMS_TO_TICKS(3000)) == pdTRUE) {
        File f = SD.open(destPath, FILE_WRITE);
        if (f) { f.write(writeData, writeLen); f.close(); writeOk = true; }
        xSemaphoreGive(sdCardMutex);
      }
    }

    if (inflated) free(inflated);

    if (writeOk) {
      fileCount++;
      addLogMessage("[Bootlogos] Extracted: " + String(base));
    } else {
      addLogMessage("[Bootlogos] WARNING: failed to write " + String(base));
    }

    bootlogosFilesInstalled  = fileCount;
    bootlogosInstallProgress = 50 + (int)(((uint32_t)(entry + 1) * 49UL) / numEntries);

  }

  free(zipBuf);

  bootlogosInstallProgress = 100;
  bootlogosInstallStatus   = "Done: " + String(fileCount) + " files installed";
  addLogMessage("[Bootlogos] Install complete: " + String(fileCount) +
                " files → " + String(BOOTLOGOS_DEST_DIR) + " (" +
                String(toLittleFS ? "LittleFS" : "SD card") + ")");
  bootlogosInstallActive = false;
}

// ─────────────────────────────────────────────────────────────────────────────
// POST /api/bootlogos/install?target=littlefs|sdcard
// ─────────────────────────────────────────────────────────────────────────────
static void handleBootlogosInstall()
{
  String target = server.arg("target");
  if (target != "littlefs" && target != "sdcard") {
    server.send(400, "text/plain", "ERROR: target must be 'littlefs' or 'sdcard'");
    return;
  }
  if (bootlogosInstallActive) {
    server.send(200, "application/json",
                "{\"status\":\"busy\",\"message\":\"Install already in progress\"}");
    return;
  }
  if (target == "sdcard" && !sdCardMounted) {
    server.send(200, "application/json",
                "{\"status\":\"error\",\"message\":\"SD card not mounted\"}");
    return;
  }
  bootlogosInstallTarget    = target;
  bootlogosInstallRequested = true;
  server.send(200, "application/json", "{\"status\":\"started\"}");
}

// ─────────────────────────────────────────────────────────────────────────────
// GET /api/bootlogos/status
// ─────────────────────────────────────────────────────────────────────────────
static void handleBootlogosStatus()
{
  String json = "{";
  json += "\"active\":"    + String(bootlogosInstallActive   ? "true" : "false") + ",";
  json += "\"progress\":"  + String(bootlogosInstallProgress) + ",";
  json += "\"files\":"     + String(bootlogosFilesInstalled)  + ",";
  json += "\"status\":\""  + bootlogosInstallStatus + "\"";
  json += "}";
  server.send(200, "application/json", json);
}

// ─────────────────────────────────────────────────────────────────────────────
// Called from the web-server loop. Downloads here (web server stack, no extra task during the
// HTTPS connection), then extracts in a small task (8 KB stack; decompressor state in PSRAM).
// ─────────────────────────────────────────────────────────────────────────────
struct BootlogosExtractJob { uint8_t *zipBuf; size_t zipSize; bool toLittleFS; };

static void bootlogosExtractTask(void *param)
{
  BootlogosExtractJob *job = (BootlogosExtractJob *)param;
  extractBootlogosZip(job->zipBuf, job->zipSize, job->toLittleFS);
  delete job;
  vTaskDelete(NULL);
}

void performBootlogosInstall()
{
  if (!bootlogosInstallRequested) return;
  bootlogosInstallRequested = false;
  bool toLittleFS = (bootlogosInstallTarget == "littlefs");

  bootlogosInstallActive   = true;
  bootlogosInstallProgress = 0;
  bootlogosFilesInstalled  = 0;
  bootlogosInstallStatus   = "Connecting...";
  addLogMessage("[Bootlogos] Install started → target: " +
                String(toLittleFS ? "LittleFS" : "SD card"));

  size_t zipSize = 0;
  uint8_t *zipBuf = downloadBootlogosZip(zipSize);
  if (!zipBuf) return;                       // status/log already set

  BootlogosExtractJob *job = new BootlogosExtractJob{zipBuf, zipSize, toLittleFS};
  // The task's 8 KB stack must come from internal RAM (never PSRAM, unlike zipBuf itself) - right
  // after closing the HTTPS connection, mbedTLS/lwIP's internal buffers may not have been fully
  // released back to the heap yet. One short settle-and-retry before giving up, with the actual
  // free-heap numbers logged either way instead of a bare "failed".
  if (xTaskCreate(bootlogosExtractTask, "BL Install", 8192, job, 1, NULL) != pdPASS) {
    addLogMessage("[Bootlogos] Extract task creation failed first try (internal free: " +
                  String(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)) + " B) - retrying in 200 ms");
    vTaskDelay(pdMS_TO_TICKS(200));
    if (xTaskCreate(bootlogosExtractTask, "BL Install", 8192, job, 1, NULL) != pdPASS) {
      delete job;
      free(zipBuf);
      bootlogosInstallStatus = "ERROR: could not start extract task (low internal RAM)";
      addLogMessage("[Bootlogos] ERROR: extract task creation failed again (internal free: " +
                    String(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)) + " B, total free: " +
                    String(ESP.getFreeHeap()) + " B) - close other heavy features (SD transfer, "
                    "firmware check, DMR call) and retry");
      bootlogosInstallActive = false;
    }
  }
}

// ─────────────────────────────────────────────────────────────────────────────
// Route registration
// ─────────────────────────────────────────────────────────────────────────────
void registerBootlogosRoutes()
{
  server.on("/api/bootlogos/install", HTTP_POST, handleBootlogosInstall);
  server.on("/api/bootlogos/status",  HTTP_GET,  handleBootlogosStatus);
}
