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
 * voice_tap.cpp - ring of the last voice frames for the web player (see voice_tap.h)
 */

#include "src/system/voice_tap.h"
#include "src/mmdvm/m17_codec.h"
#include <esp_heap_caps.h>

static const int VT_SLOTS = 128;            // 128 frames: 5 s of M17 (40 ms each), the player asks 4x a second
static const int VT_DATA  = 32;
static const unsigned long VT_IDLE_MS = 10000;   // no player asked this long: stop copying

struct VtSlot {
  uint32_t seq;
  uint8_t  codec;
  uint8_t  len;
  uint8_t  data[VT_DATA];
};

static VtSlot *vtRing = nullptr;             // PSRAM when the board has it, taken at the first /api/voice
static uint32_t vtSeq = 0;                   // seq of the newest frame (0 = none yet)
static volatile unsigned long vtLastAskMs = 0;
static portMUX_TYPE vtMux = portMUX_INITIALIZER_UNLOCKED;

static bool vtWanted() { return vtRing && vtLastAskMs && millis() - vtLastAskMs < VT_IDLE_MS; }

void voiceTapFrame(VoiceCodec codec, const uint8_t *data, uint8_t len) {
  if (!vtWanted() || codec == VOICE_NONE) return;
  if (len > VT_DATA) len = VT_DATA;
  portENTER_CRITICAL(&vtMux);
  uint32_t s = ++vtSeq;
  if (s == 0) s = vtSeq = 1;                  // 0 means "nothing yet"
  VtSlot &slot = vtRing[s % VT_SLOTS];
  slot.seq = s;
  slot.codec = codec;
  slot.len = len;
  memcpy(slot.data, data, len);
  portEXIT_CRITICAL(&vtMux);
}

void voiceTapM17(const uint8_t *lsd, const uint8_t *payload) {
  if (!vtWanted()) return;
  uint16_t type = m17LsfType(lsd);
  if (!(type & 0x0001)) return;               // packet mode: no voice
  if ((type >> 3) & 0x0003) return;           // encrypted: nothing we could play
  switch ((type >> 1) & 0x0003) {             // data type
    case 2: voiceTapFrame(VOICE_C2_3200, payload, 16); break;   // voice: 2 x 8 bytes Codec 2 3200
    case 3: voiceTapFrame(VOICE_C2_1600, payload, 8);  break;   // voice + data: 8 bytes Codec 2 1600
    default: break;
  }
}

String voiceTapJson(uint32_t since) {
  if (!vtRing) {
    void *p = heap_caps_malloc(sizeof(VtSlot) * VT_SLOTS, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!p) p = heap_caps_malloc(sizeof(VtSlot) * VT_SLOTS, MALLOC_CAP_8BIT);
    if (!p) return "{\"seq\":0,\"f\":[],\"err\":\"no memory\"}";
    memset(p, 0, sizeof(VtSlot) * VT_SLOTS);
    vtRing = (VtSlot *)p;
  }
  vtLastAskMs = millis() | 1;

  uint32_t last;
  portENTER_CRITICAL(&vtMux);
  last = vtSeq;
  portEXIT_CRITICAL(&vtMux);

  // since = 0 (a new player): only the current seq, it starts with the next frame. A since ahead of us
  // (the hotspot restarted): the same, the player takes the new seq.
  String frames;
  if (since && since < last) {
    frames.reserve(50 * 48);
    uint32_t from = since + 1;
    if (last - since > (uint32_t)(VT_SLOTS - 8)) from = last - (VT_SLOTS - 8) + 1;   // player fell behind
    if (last - from >= 50) last = from + 49;                                      // at most 50 per answer
    static const char hex[] = "0123456789abcdef";
    bool first = true;
    for (uint32_t s = from; s <= last; s++) {
      VtSlot copy;
      portENTER_CRITICAL(&vtMux);
      copy = vtRing[s % VT_SLOTS];
      portEXIT_CRITICAL(&vtMux);
      if (copy.seq != s) continue;            // overwritten meanwhile
      char buf[2 * VT_DATA + 1];
      for (int i = 0; i < copy.len; i++) { buf[2 * i] = hex[copy.data[i] >> 4]; buf[2 * i + 1] = hex[copy.data[i] & 15]; }
      buf[2 * copy.len] = 0;
      if (!first) frames += ',';
      first = false;
      frames += "[" + String(s) + "," + String(copy.codec) + ",\"" + buf + "\"]";
    }
  }
  return "{\"seq\":" + String(last) + ",\"f\":[" + frames + "]}";
}
