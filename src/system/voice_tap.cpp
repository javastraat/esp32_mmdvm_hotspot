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
 *
 * The frames are taken out with the mode codecs: P25, NXDN (nxdnAmbeEncode) and YSF (ysf_codec, ysf2dmr_codec for
 * DN) are fernandofatech's, from his Community Edition fork; the decoding is in the browser (player.h).
 */

#include "src/system/voice_tap.h"
#include "src/mmdvm/m17_codec.h"
#include "src/mmdvm/p25_codec.h"
#include "src/mmdvm/ysf_codec.h"
#include "src/mmdvm/ysf2dmr_codec.h"   // YSF DN: the AMBE+2 frames re-packed as DMR frames (fernandofatech)
#include "src/mmdvm/dmr_lc.h"
#include "src/mmdvm/nxdn_codec.h"
#include <esp_heap_caps.h>
#include "src/system/time_mark.h"

// Frames kept: with PSRAM 512 (10 s of P25 at 20 ms a frame, 20 s of M17; 20 KB), without 128 (5 KB internal
// RAM). The player asks 4x a second, so it only needs the last few; the rest is room for a slow answer.
static const int VT_SLOTS_PSRAM = 512, VT_SLOTS_SMALL = 128;
static const int VT_MAX_ANSWER = 100;       // frames per /api/voice answer (2 s of P25)
static const int VT_DATA  = 32;
static int VT_SLOTS = VT_SLOTS_SMALL;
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

// P25: whether a call is encrypted is only known from its first LDU2 (record 0x70 on the network, the
// encryption sync of the radio's LDU2): 14 voice frames come before that. They are held until then, and
// passed on (clear) or dropped (encrypted), so an encrypted call gives no burst of noise. A new call (after
// 0x80, or 1 s without P25 voice) starts unknown again.
static const int P25_HOLD = 18;             // LDU1 + the start of the LDU2
typedef uint8_t P25HoldBuf[P25_HOLD][P25_IMBE_BYTES];
static P25HoldBuf *p25Hold = nullptr;       // taken with the ring (PSRAM when there is), 198 B
static int p25HoldN = 0;
static int8_t p25Clear = -1;                // -1 not known yet, 1 clear, 0 encrypted
static unsigned long p25LastMs = 0;
static const uint8_t P25_REC_IMBE_AT[9] = {10, 1, 5, 5, 5, 5, 5, 5, 4};   // offset of the IMBE in record 0..8

static void p25NewCallCheck() {
  unsigned long now = millis();
  if (now - p25LastMs > 1000) { p25Clear = -1; p25HoldN = 0; }
  p25LastMs = now;
}
static void p25Known(bool clear) {
  if (p25Clear < 0 && clear)
    for (int k = 0; k < p25HoldN; k++) voiceTapFrame(VOICE_IMBE, (*p25Hold)[k], P25_IMBE_BYTES);
  p25HoldN = 0;
  p25Clear = clear ? 1 : 0;
}
static void p25Voice(const uint8_t *imbe) {
  if (p25Clear > 0) voiceTapFrame(VOICE_IMBE, imbe, P25_IMBE_BYTES);
  else if (p25Clear < 0 && p25Hold && p25HoldN < P25_HOLD) memcpy((*p25Hold)[p25HoldN++], imbe, P25_IMBE_BYTES);
}

void voiceTapYsf(const uint8_t *frame) {
  if (!vtWanted()) return;                        // no player: not even the FICH is decoded
  YsfFich f;
  if (!ysfFichDecode(frame, f) || f.fi() != YSF_FI_COMMS) return;
  if (f.dt() == YSF_DT_VD2) {                     // DN: 5 AMBE+2 frames, given to the player as DMR frames
    uint8_t vch[YSF_DN_VOICE_PER_FRAME][YSF_VCH_BYTES], out[YSF_DN_VOICE_PER_FRAME * DMR_AMBE_BYTES];
    ysfDnGetVoice(frame, vch);
    for (int j = 0; j < YSF_DN_VOICE_PER_FRAME; j++) {
      Ambe49 a;
      ysfVchDecode(vch[j], a);
      dmrAmbeEncode(a, out + j * DMR_AMBE_BYTES);
    }
    voiceTapFrame(VOICE_AMBE2, out, 3 * DMR_AMBE_BYTES);                        // a ring slot holds 32 bytes:
    voiceTapFrame(VOICE_AMBE2, out + 3 * DMR_AMBE_BYTES, 2 * DMR_AMBE_BYTES);   // 3 frames, then 2
    return;
  }
  if (f.dt() != YSF_DT_VOICE_FR) return;
  int at[5];
  int n = ysfVoiceFrSlots(f, at);
  for (int i = 0; i < n; i++) {
    uint8_t imbe[P25_IMBE_BYTES];
    p25ImbeRawDecode(frame + at[i], imbe);
    voiceTapFrame(VOICE_IMBE, imbe, P25_IMBE_BYTES);
  }
}

// NXDN: the 33-byte network form (LICH, SACCH, two halves of 14 bytes). A voice half holds two 49-bit AMBE+2 frames;
// re-coded into the 72-bit air form, which is the DMR frame layout, they play with the DMR decoder. The header's
// VCALL tells whether the call is encrypted (cipher type, top 2 bits of byte 7): those calls are left out.
static bool nxdnEncrypted = false;
static unsigned long nxdnHeaderMs = 0, nxdnVoiceMs = 0;

void voiceTapNxdn(const uint8_t *net) {
  if (!vtWanted()) return;
  uint8_t usc = nxdnLichUsc(net[0]), option = nxdnLichOption(net[0]);
  if (usc == NXDN_USC_SACCH_NS) {                 // header or trailer: a FACCH1 with the layer 3 message
    if ((net[5] & 0x3F) == NXDN_MSG_VCALL) {
      nxdnEncrypted = (net[5 + 7] >> 6) != 0;
      nxdnHeaderMs = millis();
    }
    return;
  }
  if (usc != NXDN_USC_SACCH_SS) return;          // data, idle
  unsigned long now = millis();
  // a call that starts without a header (late entry) is taken as clear: an earlier call's flag does not stay
  if (now - nxdnVoiceMs > 1000 && now - nxdnHeaderMs > 1000) nxdnEncrypted = false;
  nxdnVoiceMs = now;
  if (nxdnEncrypted) return;
  uint8_t air[18];
  if (option == NXDN_STEAL_NONE || option == NXDN_STEAL_FACCH1_2) {    // first half is voice
    nxdnAmbeEncode(net + 5, air);
    voiceTapFrame(VOICE_AMBE2, air, sizeof air);
  }
  if (option == NXDN_STEAL_NONE || option == NXDN_STEAL_FACCH1_1) {    // second half is voice
    nxdnAmbeEncode(net + 19, air);
    voiceTapFrame(VOICE_AMBE2, air, sizeof air);
  }
}

void voiceTapDstar(const uint8_t *frame) { voiceTapFrame(VOICE_DSTAR, frame, 9); }

// DMR: the 216 voice bits of a burst are bits 0-107 and 156-263 (sync / EMB in between); frame f is voice bits
// f*72 .. f*72+71, which the decoder takes as they are (it de-interleaves and corrects them itself)
static uint8_t dmrTapSlot = 0;              // the slot being played (0: none)
static unsigned long dmrTapLastMs = 0;
static bool dmrEncrypted[3] = {false, false, false};   // per slot, from the call's voice LC header
static unsigned long dmrHeaderMs[3] = {0, 0, 0}, dmrVoiceMs[3] = {0, 0, 0};

void voiceTapDmr(uint8_t slot, bool voice, bool lcHeader, const uint8_t *burst) {
  if (!vtWanted() || slot < 1 || slot > 2) return;
  if (lcHeader) {                            // a (new) call: encrypted or not
    DmrFullLc lc;
    if (dmrDecodeFullLc(burst, DMR_DT_VOICE_LC_HEADER, lc)) {
      dmrEncrypted[slot] = (lc.options & 0x40) != 0;
      dmrHeaderMs[slot] = millis();
    }
    return;
  }
  if (!voice) return;
  unsigned long now = millis();
  // a call that starts without a header (late entry) is taken as clear: an earlier call's flag does not stay
  if (now - dmrVoiceMs[slot] > 1000 && now - dmrHeaderMs[slot] > 1000) dmrEncrypted[slot] = false;
  dmrVoiceMs[slot] = now;
  if (dmrTapSlot && dmrTapSlot != slot && now - dmrTapLastMs < 1000) return;   // the other slot is playing
  dmrTapSlot = slot;
  dmrTapLastMs = now;
  if (dmrEncrypted[slot]) return;            // privacy bit set: nothing we could play
  uint8_t out[27];
  memset(out, 0, sizeof out);
  for (int k = 0; k < 216; k++) {
    int b = k < 108 ? k : k + 48;
    if ((burst[b >> 3] >> (7 - (b & 7))) & 1) out[k >> 3] |= (uint8_t)(0x80 >> (k & 7));
  }
  voiceTapFrame(VOICE_AMBE2, out, sizeof out);
}

void voiceTapP25Record(const uint8_t *rec, int len) {
  if (!vtWanted() || len < 1) return;
  uint8_t t = rec[0];
  if (t == 0x80) { p25Clear = -1; p25HoldN = 0; return; }
  p25NewCallCheck();
  if (t == 0x70 && len > 1) p25Known(rec[1] == P25_ALGO_CLEAR);
  int i = (t >= 0x62 && t <= 0x6A) ? t - 0x62 : (t >= 0x6B && t <= 0x73) ? t - 0x6B : -1;
  if (i < 0 || len < P25_REC_IMBE_AT[i] + P25_IMBE_BYTES) return;
  p25Voice(rec + P25_REC_IMBE_AT[i]);
}

void voiceTapP25Ldu(const uint8_t *frame, bool ldu2, uint8_t algId) {
  if (!vtWanted()) return;
  p25NewCallCheck();
  if (ldu2) p25Known(algId == P25_ALGO_CLEAR);
  uint8_t imbe[P25_IMBE_BYTES];
  for (int i = 0; i < 9; i++) {
    p25ImbeDecode(frame, i, imbe);
    p25Voice(imbe);
  }
}

String voiceTapJson(uint32_t since) {
  if (!vtRing) {
    int n = VT_SLOTS_PSRAM;
    void *p = heap_caps_malloc(sizeof(VtSlot) * n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!p) { n = VT_SLOTS_SMALL; p = heap_caps_malloc(sizeof(VtSlot) * n, MALLOC_CAP_8BIT); }
    if (!p) return "{\"seq\":0,\"f\":[],\"err\":\"no memory\"}";
    memset(p, 0, sizeof(VtSlot) * n);
    p25Hold = (P25HoldBuf *)heap_caps_malloc(sizeof(P25HoldBuf), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!p25Hold) p25Hold = (P25HoldBuf *)heap_caps_malloc(sizeof(P25HoldBuf), MALLOC_CAP_8BIT);
    VT_SLOTS = n;
    vtRing = (VtSlot *)p;                     // set last: voiceTapFrame() only writes once vtRing is there
  }
  vtLastAskMs = timeMark(millis());

  uint32_t last;
  portENTER_CRITICAL(&vtMux);
  last = vtSeq;
  portEXIT_CRITICAL(&vtMux);

  // since = 0 (a new player): only the current seq, it starts with the next frame. A since ahead of us
  // (the hotspot restarted): the same, the player takes the new seq.
  String frames;
  if (since && since < last) {
    frames.reserve(VT_MAX_ANSWER * 48);
    uint32_t from = since + 1;
    if (last - since > (uint32_t)(VT_SLOTS - 8)) from = last - (VT_SLOTS - 8) + 1;   // player fell behind
    if (last - from >= (uint32_t)VT_MAX_ANSWER) last = from + VT_MAX_ANSWER - 1;  // at most 100 per answer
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
