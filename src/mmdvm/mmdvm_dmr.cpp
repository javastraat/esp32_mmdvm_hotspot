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
 * MMDVM DMR Protocol Module Implementation
 *
 * Handles:
 * - BrandMeister network login (RPTL/RPTK/RPTC state machine)
 * - Keepalive (RPTPING/MSTPONG)
 * - Incoming DMR network packets (DMRD)
 * - Modem serial DMR frame processing
 */

// Arduino, ESP-IDF and libraries
#include <Arduino.h>
#include <WiFi.h>
#include <WiFiUdp.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <SD.h>
#include <esp_heap_caps.h>
#include "mbedtls/md.h"

// Board and configuration
#include "include/config.h"
#include "src/boards/board.h"
#if BOARD_HAS_SQLITE
#include "sqlite3.h"
#endif

// DMR itself
#include "src/mmdvm/mmdvm_dmr.h"
#include "src/mmdvm/dmr_backup.h"
#include "src/mmdvm/dmr_lc.h"
#include "src/mmdvm/dmr_encode.h"
#include "src/mmdvm/dmr_text.h"            // text messages to the own radio
#include "src/mmdvm/dmr_ambe.h"            // BER of the RF voice for the network (DMRD byte 53)
#include "src/mmdvm/xlx_logic.h"
#include "src/mmdvm/mmdvm_mode.h"          // multi-mode core: DMR parks while another mode is active

// Other modes
#include "src/mmdvm/mmdvm_pocsag.h"
#include "src/mmdvm/mmdvm_ysf.h"           // DMR > YSF: the reflector name for the screen
#include "src/mmdvm/mmdvm_nxdn.h"          // DMR > NXDN: the reflector and the caller's name

// Cross modes
#include "src/mmdvm/mmdvm_ysf2dmr.h"       // C4FM > DMR: uses this task's network login while DMR is parked
#include "src/mmdvm/mmdvm_dmr2ysf.h"       // DMR > YSF: this task runs the radio, the bridge is its network
#include "src/mmdvm/mmdvm_nxdn2dmr.h"      // NXDN > DMR: uses this task's network login while DMR is parked
#include "src/mmdvm/mmdvm_dmr2nxdn.h"      // DMR > NXDN: this task runs the radio, the bridge is its network

// System
#include "src/system/system_logger.h"
#include "src/system/text_logic.h"         // letters from the online lookup (\u00f3 -> ó)
#include "src/system/system_modem.h"
#include "src/system/system_eth.h"
#include "src/system/system_nethealth.h"
#include "src/system/system_firmware.h"
#include "src/system/system_heapdebug.h"
#include "src/system/system_oled.h"
#include "src/system/voice_tap.h"          // voice frames for the web player (/player)

// Lists (directories)
#include "src/system/system_xlxdir.h"
#include "src/system/system_ysfdir.h"      // DMR > YSF: name of the YSF caller
#include "src/system/system_p25nxdndir.h"

// Services
#include "src/services/service_mqtt.h"
#include "src/services/system_espnow.h"

#if BOARD_HAS_TFT
#include "src/display/tft_display.h"       // tftNotify (SMS / data calls)
#endif

// Cross modes with another radio mode whose network is this task's login (C4FM > DMR, NXDN > DMR)
static bool netBridgeActive() {
  return mmdvmActiveMode == MMDVM_MODE_YSF2DMR || mmdvmActiveMode == MMDVM_MODE_NXDN2DMR;
}
static bool bridgeRfBusy() { return ysf2dmrRfBusy() || nxdn2dmrRfBusy(); }

// SD card status from system_sdcard.h
extern bool sdCardMounted;

// Forward declarations
String lookupDmrUserInfo(uint32_t dmrId, String &source);
static void parseDmrUserInfo(const String &userInfo, String &callsign, String &name,
                              String &city, String &state, String &country);
static QueueHandle_t dmrLookupQueue = nullptr;
static String tryExtractTA(const uint8_t* frame33, bool isNewTx);

// Escape a string for safe embedding in a JSON value
static String jsonStr(const String &s) {
  String out;
  out.reserve(s.length() + 4);
  for (int i = 0; i < (int)s.length(); i++) {
    char c = s[i];
    if      (c == '"')  out += "\\\"";
    else if (c == '\\') out += "\\\\";
    else if (c == '\n') out += "\\n";
    else if (c == '\r') out += "\\r";
    else                out += c;
  }
  return out;
}

// MQTT topics
extern String mqttDmrTaskTopic;
extern String mqttModemTaskTopic;

// Settings from main .ino
extern String userCallsign;
extern uint32_t userDmrId;
extern uint8_t userDmrSsid;
extern String dmrServer;
extern uint16_t dmrPort;
extern uint16_t dmrLocalPort;
extern String dmrPassword;
extern String hotspotCallsign;
extern String hotspotLatitude;
extern String hotspotLongitude;
extern int hotspotHeight;
extern String hotspotLocation;
extern String hotspotDescription;
extern String hotspotUrl;
extern uint32_t dmrRxFreq;
extern uint32_t dmrTxFreq;
extern uint8_t dmrColorCode;
extern uint8_t dmrRfPower;
extern bool sdcardEnabled;
extern String dmrApiUrl;
extern uint16_t dmrApiTimeout;
extern bool dmrServerEspNow;

// Task handle
TaskHandle_t dmrTaskHandle = NULL;

// DMR network state (accessible by other tasks)
volatile DMR_STATE dmrState = DMR_STATE::DISCONNECTED;
volatile bool dmrLoggedIn = false;
String dmrLoginStatus = "Not Connected";

// Last NAK from the master: at which login step, and when (for dmrAuthRefused). From fernandofatech's CE fork.
enum : uint8_t { NAK_NONE, NAK_LOGIN, NAK_AUTH, NAK_CONFIG, NAK_RUNNING };
static volatile uint8_t lastNakStage = NAK_NONE;
static volatile unsigned long lastNakMs = 0;

bool dmrAuthRefused()
{
  unsigned long at = lastNakMs;
  return !dmrLoggedIn && lastNakStage == NAK_AUTH && at && millis() - at < 90000;
}

// File-scope UDP socket (only used by dmrTask)
static WiFiUDP dmrUdp;

// Connection target actually in use this session: the configured master, or an XLX reflector's
// host:62030 when one is active (see the XLX block below). Every dmrUdp.beginPacket() uses these,
// never dmrServer/dmrPort directly, so XLX can swap the destination without touching every call site.
static String dmrConnHost;
static uint16_t dmrConnPort = 0;

static DmrBackup dmrBackup;                       // the normal or the backup server, see dmr_backup.h
bool dmrOnBackup() { return dmrBackup.onBackup && dmrServer2.length() > 0; }
String dmrServerInUse() { return dmrOnBackup() ? dmrServer2 : dmrServer; }

// Login state tracking
static uint8_t dmrSalt[4];
static unsigned long lastLoginAttempt = 0;
static int loginAttempts = 0;
static unsigned long lastKeepalive = 0;
static unsigned long lastMasterRxMs = 0;   // last packet of any kind from the master (pong, data, ...)

// Network→RF transmission state
volatile bool dmrTxActive = false;       // Modem is in DMR TX mode (extern in mmdvm_dmr.h)
// (lastDMRFrameTime removed — TX start/stop is now driven by netRxActive session)

// RF→Network receive state
volatile bool dmrRfRxActive = false;     // Modem is receiving a DMR signal from RF
static unsigned long dmrRfRxLastFrameMs = 0; // Timestamp of last CMD_DMR_DATA frame from modem

extern bool mmdvmDebug;

// Diagnostics for RF → network development ("Modem debug log" on): hex dump of the frames that matter
// from the modem — data-sync frames (voice LC header, terminator, ...) and the first voice-sync frame
// after them. Payload = control byte + 33-byte DMR burst; split over two log lines (128-char limit).
// Control byte (MMDVM protocol): 0x40 = data sync (low nibble = data type), 0x20 = voice sync.
static void logRfFrameForDebug(uint8_t slot, const uint8_t *payload, uint8_t length) {
  static bool voiceLoggedSinceSync[3] = {true, true, true};
  uint8_t ctrl = length > 0 ? payload[0] : 0;
  bool dataSync = ctrl & 0x40, voiceSync = ctrl & 0x20;
  if (dataSync) {
    voiceLoggedSinceSync[slot] = false;
  } else if (voiceSync && !voiceLoggedSinceSync[slot]) {
    voiceLoggedSinceSync[slot] = true;
  } else {
    return;   // other voice frames: not logged (16 per second)
  }
  for (int part = 0; part < 2; part++) {
    int from = part * 17, to = (part == 0) ? min((int)length, 17) : (int)length;   // part 2 incl. extra bytes (RSSI)
    char line[96];
    int n = snprintf(line, sizeof(line), "[MODEM-DBG] RF TS%u ctrl=%02X %d/2:", slot, ctrl, part + 1);
    for (int i = from; i < to && n < (int)sizeof(line) - 4; i++)
      n += snprintf(line + n, sizeof(line) - n, " %02X", payload[i]);
    addLogMessage(String(line));
  }
}

String getCachedDmrUserInfo(uint32_t dmrId);

// ===== RF → network, step 1: understand what the user's radio sends (nothing is sent to the network yet)
// Control byte (MMDVM protocol): 0x40 = data sync, low nibble = data type; 0x20 = voice sync.
// Voice LC header → decode Full LC (src, dst) → show the call (displays, web) as RF/RX.
static uint32_t rfCallSrc[3] = {0, 0, 0};
static uint32_t rfCallDst[3] = {0, 0, 0};
static bool     rfCallGroup[3] = {true, true, true};

// ===== RF quality, step 4: bit error rate, as MMDVMHost DMRSlot (m_rfErrs / m_rfBits)
// The AMBE bit errors of every voice burst (dmr_ambe.cpp, 141 bits each), so RF and network calls
// are measured the same way. Headers are not counted (a garbled one is reported as a bad header).
// No RSSI: the 2 extra bytes MMDVM_HS appends are a constant (0x002F).
static bool rfEmbeddedLc(uint8_t slot, const uint8_t *frame33, uint32_t &src, uint32_t &dst, bool &group);
static bool dmrTestTxActive = false;   // the hotspot's own transmission: a test (startDmrTestTx) or a text (dmrTextTick)
static void rfEmbeddedLcReset();
static uint32_t rfQBits = 0, rfQErrs = 0, rfQBadHdr = 0;
static uint32_t rfQSrc = 0;           // caller of the measured call
static float    rfLastBer = -1.0f;    // result of the last report (for the rf_ended event), -1 = none
static volatile float    rfFinalBer = -1.0f;   // last final BER, kept (Calibrate screen)
static volatile uint32_t rfBerSeq = 0;        // +1 per final BER
volatile bool dmrCalibActive = false;         // Calibrate screen open: RF calls are not sent to the network

// Calibrate screen (from fernandofatech's CE fork)
float dmrRfBer(bool &onAir) {
  onAir = rfCallSrc[1] != 0 || rfCallSrc[2] != 0;
  uint32_t bits = rfQBits, errs = rfQErrs;
  if (onAir && bits >= 200) return 100.0f * errs / bits;   // running value once there is enough to say
  onAir = false;
  return rfFinalBer;
}
uint32_t dmrRfBerSeq() { return rfBerSeq; }
float dmrRfLastBer() { return rfFinalBer; }

static void rfQualityReset() {
  rfQBits = rfQErrs = rfQBadHdr = 0;
}

static void rfQualityReport() {
  if (rfQBits == 0) { rfLastBer = -1.0f; return; }
  rfLastBer = 100.0f * rfQErrs / rfQBits;
  rfFinalBer = rfLastBer;
  rfBerSeq++;
  if (rfQSrc) setDmrLastCallBer(String(rfQSrc), rfLastBer);   // call history / web / TFT
  char line[128];
  int n = snprintf(line, sizeof(line), "[DMR] RF quality: BER %.1f%% (%lu/%lu bits)",
                   100.0f * rfQErrs / rfQBits, (unsigned long)rfQErrs, (unsigned long)rfQBits);
  if (rfQBadHdr) snprintf(line + n, sizeof(line) - n, ", %lu bad header(s)", (unsigned long)rfQBadHdr);
  addLogMessage(String(line));
  rfQualityReset();
}

static void showRfCall(uint8_t slot) {
  uint32_t src = rfCallSrc[slot];
  String userInfo = getCachedDmrUserInfo(src);
  String callsign, name, city, state, country;
  parseDmrUserInfo(userInfo, callsign, name, city, state, country);
  setDmrCallRoute(rfCallDst[slot], slot, rfCallGroup[slot], false);   // RF → (network)
  setDmrTxUserInfo(callsign, String(src), name, city, state, country);
}

// ===== RF → network, step 2: send the user's call to BrandMeister (Homebrew DMRD packets)
// DMRD (55 bytes): "DMRD", seq, src(3), dst(3), repeater ID(4), flags, stream ID(4), burst(33), BER, RSSI.
// Flags: bit 7 = slot 2, bit 6 = private call, bits 5-4 = frame type (0 voice, 1 voice sync,
// 2 data sync), bits 3-0 = voice frame number (A-F = 0-5) or data type.
// A stream only starts on a header that passed the RS check; it ends on the terminator or when
// the modem stops delivering frames (see dmrTask).
static uint32_t getDmrIdToSend();
static bool          rfNetActive = false;
static uint8_t       rfNetSlot = 0;
static uint32_t      rfNetStream = 0;
static bool          rfNetData = false;    // the stream is a data call (SMS, GPS), not voice
static uint8_t       rfNetSeq = 0;
static uint8_t       rfNetVoiceN = 0;
static uint32_t      rfNetFrames = 0;

static RfTot rfTot;                        // TX time limit (rf_tot.h)

// DMR > YSF and DMR > NXDN cross modes: the radio side runs here as in the DMR mode, but the "network" is
// the bridge (mmdvm_dmr2ysf.cpp / mmdvm_dmr2nxdn.cpp) instead of a master: no login, packets to and from
// its queues.
static inline bool dmrLocal() {
  return mmdvmActiveMode == MMDVM_MODE_DMR2YSF || mmdvmActiveMode == MMDVM_MODE_DMR2NXDN;
}

// Callsign of the radio's caller for the bridge (looked up once per call)
static const char *rfCallsignFor(uint32_t src) {
  static uint32_t lastSrc = 0;
  static char call[11] = "";
  if (src != lastSrc) {
    lastSrc = src;
    String c, n, ci, st, co;
    parseDmrUserInfo(getCachedDmrUserInfo(src), c, n, ci, st, co);
    c.trim();
    if (!c.length() || c.length() > 10) c = (src == userDmrId || src == getDmrIdToSend()) ? userCallsign : String("");
    strlcpy(call, c.c_str(), sizeof(call));
  }
  return call;
}

static void sendRfToNet(uint8_t flags, const uint8_t *burst, uint8_t ber = 0) {
  if (!rfTotPass(rfTot, "DMR")) return;
  uint8_t slot = rfNetSlot;
  uint32_t src = rfCallSrc[slot], dst = rfCallDst[slot], rpt = getDmrIdToSend();
  uint8_t p[55];
  memcpy(p, "DMRD", 4);
  p[4]  = rfNetSeq++;
  p[5]  = src >> 16; p[6] = src >> 8; p[7] = src;
  p[8]  = dst >> 16; p[9] = dst >> 8; p[10] = dst;
  p[11] = rpt >> 24; p[12] = rpt >> 16; p[13] = rpt >> 8; p[14] = rpt;
  p[15] = (slot == 2 ? 0x80 : 0x00) | (rfCallGroup[slot] ? 0x00 : 0x40) | flags;
  p[16] = rfNetStream >> 24; p[17] = rfNetStream >> 16; p[18] = rfNetStream >> 8; p[19] = rfNetStream;
  memcpy(&p[20], burst, 33);
  dmrLastNetTxMs = millis();               // TFT data arrow (also via the ESP-NOW relay)
  p[53] = ber;   // BER: AMBE bit errors of a voice burst (0..141, as MMDVMHost), 0 for headers / data
  p[54] = 0;     // RSSI (MMDVM_HS sends no usable value)
  if (dmrLocal()) {                          // DMR > YSF / NXDN: to the bridge
    if (mmdvmActiveMode == MMDVM_MODE_DMR2NXDN) dmr2nxdnFromRf(p);
    else dmr2ysfFromRf(p, rfCallsignFor(src));
    rfNetFrames++;
    return;
  }
#if ESPNOW_SENDER
  if (dmrServerEspNow) {                     // relay node: back to the sender over ESP-NOW
    espnowSendDmrUplink(p, sizeof(p));
    rfNetFrames++;
    return;
  }
#endif
  dmrUdp.beginPacket(dmrConnHost.c_str(), dmrConnPort);
  dmrUdp.write(p, sizeof(p));
  dmrUdp.endPacket();
  rfNetFrames++;
}

// ===== Disconnect talkgroups: drop the dynamic talkgroups on the network (a call to 4000) =====
// Same as dialling 4000 on the radio, but sent by the hotspot straight to the master, so a radio
// without a 4000 contact (one channel, simplex, Kenwood style) can still drop its talkgroups.
// BrandMeister, TGIF and XLX take a private call to 4000; FreeDMR, ADN and SystemX route it as a
// group call to TG 4000. Web button (/api/dmr-unlink) or dmrRequestUnlink(); done by the DMR task.
static volatile bool dmrUnlinkRequested = false;
bool dmrSingleTg = false;                     // NVS "dmr_single": one talkgroup at a time (default off)
bool dmrTalkerAlias = false;                  // NVS "dmr_ta_on": send the looked-up callsign + name as Talker Alias (off, as MMDVMHost)
bool dmrSelfOnly = false;                     // NVS "dmr_self": only the own DMR ID goes from RF to the network
uint32_t dmrLinkedTg[3] = {0, 0, 0};          // last group called from the radio per slot (0 = none)
static uint32_t rfRelinkTg[3] = {0, 0, 0};    // one TG at a time: link this TG again when the call ends

void dmrRequestUnlink() { dmrUnlinkRequested = true; }
static volatile uint32_t dmrLinkTgRequested = 0;     // link this TG from the hotspot (a short key-up), 0 = none
void dmrRequestLinkTg(uint32_t tg) { dmrLinkTgRequested = tg; }

// New DMR network settings saved on the web: log out of the old master (RPTCL), send the new
// frequency / power / colour code to the modem and log in on the new master, without a restart.
// Idea from fernandofatech's CE fork (CE commit 155b844). Done by the DMR task.
static volatile bool dmrReconnectRequested = false;
void dmrRequestReconnect() { dmrReconnectRequested = true; }

// Talkgroups that do not stay linked on the network: local, unlink, parrot, XLX module select
static bool isLinkableTg(uint32_t tg) {
  return tg != 0 && tg != 9 && tg != 4000 && tg != 9990 && !(tg >= 4001 && tg <= 4026);
}

// ===== XLX reflector as the network (see mmdvm_dmr.h and xlx_logic.h) =====
// Idea from fernandofatech's Community Edition fork, used with credit.
String dmrXlxNum = "";                        // NVS "dmr_xlx_num", "" = XLX not active
String dmrXlxHost = "";                       // NVS "dmr_xlx_host": resolved address, kept across reboots
uint8_t dmrXlxModuleWanted = 'A';             // NVS "dmr_xlx_mod"
volatile uint8_t dmrXlxLinkedModule = 0;      // 0 = nothing linked yet this session
static unsigned long xlxLinkDueMs = 0;         // link the module at this time (after a login), 0 = no
static volatile bool xlxModuleChangeRequested = false;
extern void saveSettings();

bool dmrXlxActive() { return dmrXlxNum.length() > 0 && !dmrServerEspNow && !dmrLocal(); }

String dmrXlxLabel() {
  char m = dmrXlxLinkedModule ? (char)dmrXlxLinkedModule : (char)dmrXlxModuleWanted;
  char b[12];
  xlxLabel(dmrXlxNum.c_str(), m, b, sizeof(b));
  return b;
}

bool dmrXlxSetModule(char module, const char *from) {
  module = (char)toupper((unsigned char)module);
  if (module < 'A' || module > 'Z' || !dmrXlxActive()) return false;
  dmrXlxModuleWanted = (uint8_t)module;
  saveSettings();
  xlxModuleChangeRequested = true;             // the DMR task sends 4000 / 400x when logged in
  addLogMessage("[DMR] XLX" + dmrXlxNum + ": module " + String(module) + " (" + String(from ? from : "?") + ")");
  return true;
}

bool dmrXlxLink(const char *num, char module, const char *from) {
  char n[4];
  if (!xlxNormaliseNumber(num, n)) return false;
  const XlxReflector *r = xlxDirFind(n);
  if (!r && xlxDirState() == XLD_READY && dmrXlxNum != n) return false;   // not a known reflector
  if (!module) module = (r && r->module) ? r->module : (dmrXlxNum == n ? (char)dmrXlxModuleWanted : 'A');
  module = (char)toupper((unsigned char)module);
  if (module < 'A' || module > 'Z') return false;
  bool same = dmrXlxActive() && dmrXlxNum == n && (!r || dmrXlxHost == r->host);
  if (same) return dmrXlxSetModule(module, from);
  if (dmrXlxNum != n) dmrXlxHost = "";
  dmrXlxNum = n;
  dmrXlxModuleWanted = (uint8_t)module;
  if (r) dmrXlxHost = r->host;
  saveSettings();
  xlxDirRequest();                             // the address, when it is not known yet
  addLogMessage("[DMR] XLX" + dmrXlxNum + " module " + String(module) + " chosen (" + String(from ? from : "?") +
                "): logging in on port " + String(XLX_PORT));
  dmrLoggedIn = false;
  dmrState = DMR_STATE::DISCONNECTED;          // the task's own retry loop reconnects within a few seconds
  return true;
}

void dmrXlxOff(const char *from) {
  if (!dmrXlxNum.length()) return;
  dmrXlxNum = "";
  saveSettings();
  addLogMessage("[DMR] XLX off (" + String(from ? from : "?") + "): back to the master " + dmrServerInUse());
  dmrLoggedIn = false;
  dmrState = DMR_STATE::DISCONNECTED;
}

static bool unlinkAsGroupCall() {
  String h = dmrServer;
  h.toLowerCase();
  bool adn = h.startsWith("adn") || h.indexOf(".adn") >= 0 || h.indexOf("-adn") >= 0 || h.indexOf("adn.") >= 0;
  return adn || h.indexOf("freedmr") >= 0 || h.indexOf("systemx") >= 0 || h.indexOf("freestar") >= 0;
}

static void sendNetFrame(uint8_t slot, uint32_t dst, bool group, uint32_t stream, uint8_t &seq,
                         uint8_t flags, const uint8_t *burst) {
  uint32_t src = userDmrId, rpt = getDmrIdToSend();
  uint8_t p[55];
  memcpy(p, "DMRD", 4);
  p[4]  = seq++;
  p[5]  = src >> 16; p[6] = src >> 8; p[7] = src;
  p[8]  = dst >> 16; p[9] = dst >> 8; p[10] = dst;
  p[11] = rpt >> 24; p[12] = rpt >> 16; p[13] = rpt >> 8; p[14] = rpt;
  p[15] = (slot == 2 ? 0x80 : 0x00) | (group ? 0x00 : 0x40) | flags;
  p[16] = stream >> 24; p[17] = stream >> 16; p[18] = stream >> 8; p[19] = stream;
  memcpy(&p[20], burst, 33);
  p[53] = 0; p[54] = 0;
  dmrUdp.beginPacket(dmrConnHost.c_str(), dmrConnPort);
  dmrUdp.write(p, sizeof(p));
  dmrUdp.endPacket();
  dmrLastNetTxMs = millis();
}

// A short key-up from the hotspot itself (no audio): 3 voice LC headers, two superframes of silence
// and the terminator, with a fresh stream ID, paced at 60 ms like a radio (about one second).
// BrandMeister ignores a call that arrives as one burst. Calls wait in a small queue, so
// "unlink, then link again" goes out in order. Paused while the user's radio is on the network.
struct NetShortCall { uint8_t slot; uint32_t dst; bool group; };
static NetShortCall shortCallQueue[4];
static uint8_t shortCallCount = 0;
static bool shortCallActive = false;
static NetShortCall shortCallCur;
static uint32_t shortCallStream = 0;
static uint8_t shortCallSeq = 0, shortCallStep = 0;
static unsigned long shortCallLastMs = 0;
static bool shortCallEmb[128];

static bool netConnected() {
  return !dmrServerEspNow && dmrLoggedIn && dmrState == DMR_STATE::CONNECTED;
}

static bool sendNetShortCall(uint8_t slot, uint32_t dst, bool group) {
  if (!netConnected()) {
    addLogMessage("[DMR] Network call refused: not connected to a network" +
                  String(dmrServerEspNow ? " (via UniversalMesh)" : ""));
    return false;
  }
  if (shortCallCount >= sizeof(shortCallQueue) / sizeof(shortCallQueue[0])) return false;
  shortCallQueue[shortCallCount++] = {slot, dst, group};
  return true;
}

static void netShortCallTick() {
  if (!netConnected()) {                         // connection lost: forget what was pending
    shortCallActive = false;
    shortCallCount = 0;
    return;
  }
  if (!shortCallActive) {
    if (shortCallCount == 0) return;
    shortCallCur = shortCallQueue[0];
    for (uint8_t i = 1; i < shortCallCount; i++) shortCallQueue[i - 1] = shortCallQueue[i];
    shortCallCount--;
    shortCallActive = true;
    shortCallStream = esp_random();
    shortCallSeq = 0;
    shortCallStep = 0;
    shortCallLastMs = 0;
    dmrBuildEmbeddedLc(userDmrId, shortCallCur.dst, shortCallCur.group, shortCallEmb);
  }
  if (shortCallLastMs && millis() - shortCallLastMs < 60) return;
  shortCallLastMs = millis();
  const NetShortCall &c = shortCallCur;
  uint8_t lc[12], burst[33];
  const uint8_t HEADERS = 3, VOICE = 12;
  if (shortCallStep < HEADERS) {
    dmrBuildFullLc(DMR_DT_VOICE_LC_HEADER, userDmrId, c.dst, c.group, lc);
    dmrBuildDataBurst(DMR_DT_VOICE_LC_HEADER, dmrColorCode, lc, burst);
    sendNetFrame(c.slot, c.dst, c.group, shortCallStream, shortCallSeq, 0x20 | DMR_DT_VOICE_LC_HEADER, burst);
  } else if (shortCallStep < HEADERS + VOICE) {
    uint8_t n = (shortCallStep - HEADERS) % 6;
    dmrBuildVoiceBurst(n, dmrColorCode, shortCallEmb, burst);
    sendNetFrame(c.slot, c.dst, c.group, shortCallStream, shortCallSeq, n == 0 ? 0x10 : n, burst);
  } else {
    dmrBuildFullLc(DMR_DT_TERMINATOR_WITH_LC, userDmrId, c.dst, c.group, lc);
    dmrBuildDataBurst(DMR_DT_TERMINATOR_WITH_LC, dmrColorCode, lc, burst);
    sendNetFrame(c.slot, c.dst, c.group, shortCallStream, shortCallSeq, 0x20 | DMR_DT_TERMINATOR_WITH_LC, burst);
    shortCallActive = false;
    return;
  }
  shortCallStep++;
}

static bool sendNetUnlink(uint8_t slot) {
  bool group = unlinkAsGroupCall();
  if (!sendNetShortCall(slot, 4000, group)) return false;
  addLogMessage("[DMR] Unlink: " + String(group ? "TG " : "private call ") + "4000 on TS" + String(slot) +
                " to " + dmrConnHost +
                (dmrLinkedTg[slot] ? " (was TG " + String(dmrLinkedTg[slot]) + ")" : String("")));
  dmrLinkedTg[slot] = 0;
  if (dmrXlxActive()) dmrXlxLinkedModule = 0;      // XLX: 4000 unlinks the module
  return true;
}

// Link a talkgroup from the hotspot itself: a short key-up on TS2 (simplex hotspots use TS2). One TG
// at a time: the old one is dropped first (4000), like a call from the radio to another TG. Used by
// C4FM > DMR. After fernandofatech's CE fork (linkTalkgroup, 18ea273).
static void linkTalkgroup(uint32_t tg) {
  const uint8_t slot = 2;
  if (dmrXlxActive()) {
    addLogMessage("[DMR] XLX: talkgroups are not linked on a reflector (TG " + String(tg) + " not linked)");
    return;
  }
  if (dmrSingleTg && dmrLinkedTg[slot] && dmrLinkedTg[slot] != tg) sendNetUnlink(slot);
  if (sendNetShortCall(slot, tg, true)) {
    if (isLinkableTg(tg)) dmrLinkedTg[slot] = tg;
    addLogMessage("[DMR] Linked TG " + String(tg) + " on TS2 from the hotspot");
  }
}

// XLX: take the reflector to the chosen module (private calls on TS2, 4000 first when another is linked)
static void xlxLinkModule(const char *why) {
  uint32_t calls[2];
  char linked = (char)dmrXlxLinkedModule;
  int n = xlxModuleCalls(linked, (char)dmrXlxModuleWanted, calls);
  if (!n) return;
  for (int i = 0; i < n; i++)
    if (!sendNetShortCall(XLX_SLOT, calls[i], false)) return;
  dmrXlxLinkedModule = dmrXlxModuleWanted;
  addLogMessage("[DMR] XLX" + dmrXlxNum + ": linking module " + String((char)dmrXlxModuleWanted) + " (" +
                (linked ? "private calls 4000, " : "private call ") + String(xlxModuleTg((char)dmrXlxModuleWanted)) +
                " on TS2, " + why + ")");
}

static void startRfToNet(uint8_t slot) {
  // Remember the talkgroup the radio opened. One TG at a time: a different group than the last one
  // is forwarded as it is, and the old ones are dropped when this call ends (see endRfToNet), so the
  // user's call is never delayed or cut.
  if (rfCallGroup[slot]) {
    uint32_t tg = rfCallDst[slot];
    if (isLinkableTg(tg)) {
      if (dmrSingleTg && !dmrServerEspNow && !dmrLocal() && dmrLinkedTg[slot] && dmrLinkedTg[slot] != tg) rfRelinkTg[slot] = tg;
      dmrLinkedTg[slot] = tg;
    } else if (tg == 4000) dmrLinkedTg[slot] = 0;
  } else if (rfCallDst[slot] == 4000) {
    dmrLinkedTg[slot] = 0;                       // the user unlinked from the radio
  }
  rfNetActive = true;
  rfNetSlot = slot;
  rfNetStream = esp_random();
  rfNetSeq = 0;
  rfNetVoiceN = 0;
  rfNetFrames = 0;
  rfNetData = false;
  rfLastBer = -1.0f;
  addLogMessage("[DMR] RF→Net: " + String(rfCallSrc[slot]) + "→" + (rfCallGroup[slot] ? "TG" : "") +
                String(rfCallDst[slot]) + " slot=" + String(slot) + (dmrServerEspNow ? " (via UniversalMesh)" : ""));
  publishMqtt(mqttDmrTaskTopic.c_str(),
              ("{\"event\":\"rf2net\",\"src\":" + String(rfCallSrc[slot]) +
               ",\"dst\":" + String(rfCallDst[slot]) + ",\"slot\":" + String(slot) +
               ",\"group\":" + (rfCallGroup[slot] ? "true" : "false") + "}").c_str());
}

static void endRfToNet(const char *reason) {
  rfTotStop(rfTot);
  if (!rfNetActive) return;
  rfNetActive = false;
  rfNetData = false;
  addLogMessage("[DMR] RF→Net ended: " + String(rfCallSrc[rfNetSlot]) + "→" + String(rfCallDst[rfNetSlot]) +
                " (" + String(rfNetFrames) + " frames" + (reason ? String(", ") + reason : String("")) + ")");
  publishMqtt(mqttDmrTaskTopic.c_str(),
              ("{\"event\":\"rf_ended\",\"src\":" + String(rfCallSrc[rfNetSlot]) +
               ",\"dst\":" + String(rfCallDst[rfNetSlot]) + ",\"frames\":" + String(rfNetFrames) +
               ",\"reason\":\"" + (reason ? reason : "terminator") + "\"" +
               (rfLastBer >= 0 ? ",\"ber\":" + String(rfLastBer, 1) : String("")) + "}").c_str());
  // One TG at a time: the radio just called another TG. Drop everything (4000), then link the new
  // TG again with a short call, so only that one stays.
  uint32_t relink = rfRelinkTg[rfNetSlot];
  if (relink) {
    rfRelinkTg[rfNetSlot] = 0;
    if (sendNetUnlink(rfNetSlot) && sendNetShortCall(rfNetSlot, relink, true)) {
      dmrLinkedTg[rfNetSlot] = relink;
      addLogMessage("[DMR] One TG at a time: TG " + String(relink) + " stays, the others are dropped");
    }
  }
}

// SelfOnly, as MMDVMHost DMRAccessControl::validateSrcId: the own ID (7 digits, or the 9-digit
// ID with the ESSID that the hotspot logs in with) may use the hotspot, other radios stay local.
static bool rfSrcAllowed(uint32_t src) {
  return !dmrSelfOnly || src == userDmrId || src == getDmrIdToSend();
}

static bool rfNetCanSend() {
  if (dmrLocal()) return true;                        // DMR > YSF: the bridge takes it
#if ESPNOW_SENDER
  if (dmrServerEspNow) return espnowUplinkReady();    // relay node: via the sender
#else
  if (dmrServerEspNow) return false;
#endif
  return dmrLoggedIn && dmrState == DMR_STATE::CONNECTED;
}

// A call from the user's radio is on the air (decoded header, not yet ended): network audio waits.
static bool rfCallBusy() {
  return rfCallSrc[1] != 0 || rfCallSrc[2] != 0;
}

// ===== Data calls (SMS, GPS -> APRS): CSBK preambles, data header, rate 1/2, 3/4 and 1 blocks =====
// From fernandofatech's CE fork (e7712ce), as MMDVMHost DMRSlot: a CSBK (not BS activation) or a data
// header with a good CRC starts the data call, each of them with a new stream ID; the header says how
// many blocks follow, and the call ends with the last one (or when the modem stops delivering frames).
// DMRD frame type 2 + the data type.
static bool    rfDataOn = false;       // a data call from the radio is on the air
static uint8_t rfDataLeft = 0;         // blocks still to come after its data header

static void showDataCall(uint32_t src, uint32_t dst, bool group, const char *how) {
  char line[40];
  snprintf(line, sizeof(line), "%lu > %s%lu", (unsigned long)src, group ? "TG " : "", (unsigned long)dst);
  addLogMessage(String("[DMR] SMS/data: ") + line + " (" + how + ")");
#if BOARD_HAS_TFT
  tftNotify("SMS / data", line, how, 3000);
#endif
}

static void endRfData(uint8_t slot) {
  rfDataOn = false;
  rfDataLeft = 0;
  if (rfNetData) endRfToNet("data");
  rfCallSrc[slot] = 0;
}

static void handleRfData(uint8_t slot, uint8_t dt, const uint8_t *burst) {
  if (!dmrIsDataBlock(dt)) {                             // CSBK or data header
    DmrDataInfo d;
    if (!dmrDecodeDataInfo(burst, dt, d)) return;        // CRC bad: dropped, like MMDVMHost
    if (dt == DMR_DT_CSBK && d.kind == DMR_CSBKO_BSDWNACT) return;
    if (rfCallSrc[slot] && !rfDataOn) return;            // a voice call runs on this slot
    if (dt == DMR_DT_DATA_HEADER && rfDataLeft) return;  // header repeated inside the data call
    bool fresh = !rfDataOn || d.src != rfCallSrc[slot] || d.dst != rfCallDst[slot];
    if (rfNetActive && (fresh || slot != rfNetSlot) && rfNetData) endRfToNet("new data call");
    rfDataOn = true;
    rfCallSrc[slot] = d.src;
    rfCallDst[slot] = d.dst;
    rfCallGroup[slot] = d.group;
    bool allowed = rfSrcAllowed(d.src);
    if (!rfNetActive && !dmrCalibActive && rfNetCanSend() && allowed) {
      rfNetActive = rfNetData = true;
      rfNetSlot = slot;
      rfNetSeq = 0;
      rfNetFrames = 0;
    }
    bool sending = rfNetActive && rfNetData && slot == rfNetSlot;
    if (fresh) {
      if (getCachedDmrUserInfo(d.src).isEmpty() && dmrLookupQueue != nullptr) xQueueSend(dmrLookupQueue, &d.src, 0);
      showRfCall(slot);
      showDataCall(d.src, d.dst, d.group, sending ? "to the DMR network" : allowed ? "Not sent to the network" : "Rejected (self only)");
    }
    if (sending) rfNetStream = esp_random();             // MMDVMHost: a new stream per CSBK / data header
    if (dt == DMR_DT_DATA_HEADER) {
      rfDataLeft = d.blocks;
      addLogMessage("[DMR] RF data header TS" + String(slot) + ": " + String(d.src) + " -> " + (d.group ? "TG " : "ID ") +
                    String(d.dst) + ", " + String(d.blocks) + " blocks (DPF " + String(d.kind) + ")");
    }
    if (sending) sendRfToNet(0x20 | dt, burst);
    if (dt == DMR_DT_DATA_HEADER && !d.blocks) endRfData(slot);
    return;
  }
  if (!rfDataOn || !rfDataLeft || slot != rfNetSlot) return;   // a block without its header
  rfDataLeft--;
  if (rfNetActive && rfNetData) sendRfToNet(0x20 | dt, burst);
  if (!rfDataLeft) endRfData(slot);
}

static void handleRfFrame(uint8_t slot, const uint8_t *payload, uint8_t length) {
  if (length < 34) return;
  uint8_t ctrl = payload[0];
  const uint8_t *burst = payload + 1;
  if (ctrl & 0x40) {                                   // data sync
    uint8_t dataType = ctrl & 0x0F;
    if (dataType == DMR_DT_CSBK || dataType == DMR_DT_DATA_HEADER || dmrIsDataBlock(dataType)) {
      handleRfData(slot, dataType, burst);
    } else if (dataType == DMR_DT_VOICE_LC_HEADER || dataType == DMR_DT_TERMINATOR_WITH_LC) {
      DmrFullLc lc;
      bool ok = dmrDecodeFullLc(burst, dataType, lc);
      bool header = (dataType == DMR_DT_VOICE_LC_HEADER);
      if (header) voiceTapDmr(slot, false, true, burst);   // web player (/player): encrypted or not
      // quality: a new call starts a new measurement
      if (ok && header && (rfCallSrc[slot] == 0 || lc.src != rfCallSrc[slot] || lc.dst != rfCallDst[slot])) {
        if (rfCallSrc[slot] != 0) rfQualityReport();
        uint32_t badBefore = (rfCallSrc[slot] == 0) ? rfQBadHdr : 0;   // garbled first header(s) of this call
        rfQualityReset();
        rfQBadHdr = badBefore;
        rfQSrc = lc.src;
      }
      if (!ok) rfQBadHdr++;
      String status;
      if (!ok)               status = " (RS FAILED, syn " + String(lc.rawSyndromes) + ")";
      else if (lc.fecUsed)   status = " (RS ok after FEC, " + String(lc.fecFixed) + " bit(s) fixed)";
      else                   status = lc.rsReversed ? " (RS ok, reversed)" : " (RS ok)";
      addLogMessage(String("[DMR] RF ") + (header ? "start" : "end") + " TS" + String(slot) + ": " +
                    String(lc.src) + " -> " + (lc.groupCall ? "TG " : "ID ") + String(lc.dst) + status);
      if (ok && header) {
        bool newCall = (lc.src != rfCallSrc[slot] || lc.dst != rfCallDst[slot]) || rfDataOn;
        rfDataOn = false;
        rfDataLeft = 0;
        if (rfNetActive && (newCall || slot != rfNetSlot)) endRfToNet("new call");
        rfCallSrc[slot] = lc.src;
        rfCallDst[slot] = lc.dst;
        rfCallGroup[slot] = lc.groupCall;
        if (newCall && getCachedDmrUserInfo(lc.src).isEmpty() && dmrLookupQueue != nullptr)
          xQueueSend(dmrLookupQueue, &lc.src, 0);    // async lookup, like the network path
        showRfCall(slot);
        bool allowed = rfSrcAllowed(lc.src);
        if (newCall && !allowed)
          addLogMessage("[DMR] RF user " + String(lc.src) + " rejected (self only), not sent to the network");
        if (newCall && dmrCalibActive) addLogMessage("[DMR] Calibrating: RF call not sent to the network");
        if (!rfNetActive && !dmrCalibActive && rfNetCanSend() && allowed) startRfToNet(slot);
      }
      // Forward headers and the terminator of a running stream (a later header copy may have bit
      // errors: the network side checks it again; the data type itself is protected by the slot type)
      if (!header && rfCallSrc[slot] != 0) rfQualityReport();   // before rf_ended (carries the BER)
      if (rfNetActive && slot == rfNetSlot && !rfNetData) {
        sendRfToNet(0x20 | dataType, burst);
        if (!header) endRfToNet(nullptr);
      }
      if (!header) rfCallSrc[slot] = 0;              // terminator: call ends (display linger 2 s)
    }
  } else {                                            // voice frame
    if (rfCallSrc[slot] != 0) {
      showRfCall(slot);                               // keep the call on screen
    } else if (!(ctrl & 0x20)) {
      // Late entry: the header was missed (e.g. hotspot was transmitting). Voice frames B-E carry
      // the caller and destination as embedded LC: show the call. Not sent to the network: a
      // stream only starts on a checked voice LC header.
      uint32_t src, dst;
      bool group;
      if (rfEmbeddedLc(slot, burst, src, dst, group)) {
        rfCallSrc[slot] = src;
        rfCallDst[slot] = dst;
        rfCallGroup[slot] = group;
        rfQualityReset();
        rfQSrc = src;
        addLogMessage("[DMR] RF late entry TS" + String(slot) + ": " + String(src) + " -> " +
                      (group ? "TG " : "ID ") + String(dst) + " (embedded LC, not sent to network)");
        if (getCachedDmrUserInfo(src).isEmpty() && dmrLookupQueue != nullptr)
          xQueueSend(dmrLookupQueue, &src, 0);
        showRfCall(slot);
      }
    }
    uint8_t ambeErrs = dmrVoiceBurstErrors(burst);       // BER, as MMDVMHost (also DMRD byte 53)
    rfQBits += 141; rfQErrs += ambeErrs;
    voiceTapDmr(slot, true, false, burst);                 // web player (/player)
    if (rfNetActive && slot == rfNetSlot && !rfNetData) {
      uint8_t flags;
      if (ctrl & 0x20) { rfNetVoiceN = 0; flags = 0x10; }                 // voice sync = frame A
      else             { rfNetVoiceN = (rfNetVoiceN + 1) % 6; flags = rfNetVoiceN; }   // B-F
      sendRfToNet(flags, burst, ambeErrs);
    }
  }
}
static uint32_t netRxSrcId = 0;          // Current network RX source ID
static uint32_t netRxDstId = 0;          // Current network RX dest ID
static uint8_t netRxSlot = 0;            // Current slot being received

// Separate network-layer RX tracking (independent of modem TX state).
// isNewTx uses this so that POCSAG holding the modem doesn't re-trigger
// the Net→RF log/MQTT for every packet of an ongoing transmission.
static bool netRxActive = false;
static unsigned long netRxLastPktTime = 0;
static const unsigned long NET_RX_IDLE_MS = 3000; // 3s gap = new transmission
static String netRxCallsign = "";
// Network call BER, as MMDVMHost DMRSlot (m_netErrs / m_netBits): AMBE bit errors of every voice
// burst that arrived (141 bits each); filled-in bursts for lost packets are not counted.
static uint32_t netQErrs = 0, netQBits = 0;
// Packet loss, as MMDVMHost (m_netLost / m_netFrames): voice bursts missing in the A-F sequence,
// against all voice bursts of the call (arrived + missing).
static uint32_t netQLost = 0, netQFrames = 0;
static void netQualityShow(uint32_t src) {
  if (!netQBits) return;
  setDmrLastCallBer(String(src), 100.0f * netQErrs / netQBits);
  setDmrLastCallLoss(String(src), 100.0f * netQLost / netQFrames);
}

// DMR TX frame buffer for pacing (circular buffer)
#define DMR_TX_BUFFER_SIZE 64
typedef struct {
  uint8_t data[34];
  uint8_t cmd;
  bool valid;
} DmrTxFrame;
static DmrTxFrame dmrTxBuffer[DMR_TX_BUFFER_SIZE];
static volatile int dmrTxHead = 0;
static volatile int dmrTxTail = 0;


// ===== DMR test transmission (web button) =====
// ~2 s on TS2 from the user's own DMR ID to TG 9 (local, never reaches BrandMeister): 3 voice LC
// headers, 6 silent voice superframes with the embedded LC, 2 terminators. Built by dmr_encode.cpp.
// Only when nothing else uses the modem; network audio is held back while it runs.
volatile bool dmrTestTxRequested = false;
volatile unsigned long dmrLastNetTxMs = 0;
volatile unsigned long dmrLastNetRxMs = 0;
static const uint32_t DMR_TEST_TG = 9;
static const uint8_t  DMR_TEST_SLOT = 2;

static bool enqueueTxFrame(uint8_t cmd, uint8_t ctrl, const uint8_t *burst33) {
  int nextHead = (dmrTxHead + 1) % DMR_TX_BUFFER_SIZE;
  if (nextHead == dmrTxTail) return false;   // full
  DmrTxFrame &f = dmrTxBuffer[dmrTxHead];
  f.data[0] = ctrl;
  memcpy(&f.data[1], burst33, 33);
  f.cmd   = cmd;
  f.valid = true;
  dmrTxHead = nextHead;
  return true;
}

static void startDmrTestTx() {
  String cs = userCallsign;
  cs.trim();
  cs.toUpperCase();
  if (cs.length() < 3 || cs == "N0CALL" || cs == "NOCALL") {
    addLogMessage("[DMR] Test transmission refused: no callsign set");
    return;
  }
  if (userDmrId == 0 || userDmrId > 16776415) {
    addLogMessage("[DMR] Test transmission refused: no valid DMR ID set");
    return;
  }
  if (!mmdvmReady || dmrTxActive || netRxActive || dmrRfRxActive || rfCallBusy() ||
      pocsagTxInProgress || dmrTxHead != dmrTxTail) {
    addLogMessage("[DMR] Test transmission refused: modem busy (call or POCSAG active), try again");
    return;
  }
  uint8_t cmd = (DMR_TEST_SLOT == 1) ? CMD_DMR_DATA1 : CMD_DMR_DATA2;
  uint8_t lc[12], burst[33];
  bool emb[128];
  dmrBuildFullLc(DMR_DT_VOICE_LC_HEADER, userDmrId, DMR_TEST_TG, true, lc);
  dmrBuildDataBurst(DMR_DT_VOICE_LC_HEADER, dmrColorCode, lc, burst);
  for (int i = 0; i < 3; i++) enqueueTxFrame(cmd, 0x40 | DMR_DT_VOICE_LC_HEADER, burst);
  dmrBuildEmbeddedLc(userDmrId, DMR_TEST_TG, true, emb);
  for (int sf = 0; sf < 6; sf++) {
    for (uint8_t n = 0; n < 6; n++) {
      dmrBuildVoiceBurst(n, dmrColorCode, emb, burst);
      enqueueTxFrame(cmd, n == 0 ? 0x20 : n, burst);   // control: voice sync / voice frame number
    }
  }
  dmrBuildFullLc(DMR_DT_TERMINATOR_WITH_LC, userDmrId, DMR_TEST_TG, true, lc);
  dmrBuildDataBurst(DMR_DT_TERMINATOR_WITH_LC, dmrColorCode, lc, burst);
  for (int i = 0; i < 2; i++) enqueueTxFrame(cmd, 0x40 | DMR_DT_TERMINATOR_WITH_LC, burst);
  dmrTestTxActive = true;
  addLogMessage("[DMR] Test transmission: " + String(userDmrId) + "→TG" + String(DMR_TEST_TG) +
                " slot=" + String(DMR_TEST_SLOT) + " CC" + String(dmrColorCode) + " (2 s, silence)");
}

// ===== DMR text messages to the own radio =====
// As the test transmission: on TS2, only when nothing else uses the modem. They come from ID 9999, not from the
// user's own ID: that is the radio's ID too, and a radio can ignore a message from itself.
static const uint32_t DMR_TEXT_FROM = 9999;
static const int DMR_TEXT_QUEUE = 4;
static const unsigned long DMR_TEXT_QUIET_MS = 2000;            // the radio is quiet for so long first
static const unsigned long DMR_TEXT_TOO_OLD_MS = 10 * 60000UL;  // still waiting: old news
struct DmrWaitingText { char text[DMR_TEXT_MAX + 1]; unsigned long ms; };
static DmrWaitingText dmrTexts[DMR_TEXT_QUEUE];                 // the oldest first
static volatile int dmrTextCount = 0;
static portMUX_TYPE dmrTextMux = portMUX_INITIALIZER_UNLOCKED;

DmrTextState dmrTextState() {
  if (mmdvmActiveMode != MMDVM_MODE_DMR && !dmrLocal()) return DMR_TEXT_NOT_DMR;
  String cs = userCallsign;
  cs.trim();
  cs.toUpperCase();
  bool named = cs.length() >= 3 && cs != "N0CALL" && cs != "NOCALL";
  return named && userDmrId != 0 && userDmrId <= 16776415 ? DMR_TEXT_READY : DMR_TEXT_NO_ID;
}

bool dmrSendText(const String &text, const String &shorter) {
  if (dmrTextState() != DMR_TEXT_READY) return false;
  String t = screenText(text, true);                            // a radio shows ASCII
  if (t.length() > DMR_TEXT_MAX && shorter.length()) t = screenText(shorter, true);
  t.trim();
  if (!t.length()) return false;
  bool room;
  portENTER_CRITICAL(&dmrTextMux);
  room = dmrTextCount < DMR_TEXT_QUEUE;
  if (room) {
    DmrWaitingText &w = dmrTexts[dmrTextCount];
    strlcpy(w.text, t.c_str(), sizeof(w.text));
    w.ms = millis();
    dmrTextCount = dmrTextCount + 1;
  }
  portEXIT_CRITICAL(&dmrTextMux);
  if (!room) addLogMessage("[DMR] Text not sent, too many waiting: " + t);
  return room;
}

// In the DMR task: send the oldest text when the radio is quiet
static void dmrTextTick(bool modemOurs) {
  static unsigned long busyMs = 0;
  static uint8_t id = 0;
  if (!dmrTextCount) { busyMs = millis(); return; }
  const DmrTextState state = dmrTextState();
  const bool tooOld = millis() - dmrTexts[0].ms > DMR_TEXT_TOO_OLD_MS;   // only this task takes one out
  const bool drop = state != DMR_TEXT_READY || tooOld;
  if (!drop) {
    if (!modemOurs || !mmdvmReady || dmrTestTxActive || dmrTxActive || netRxActive || dmrRfRxActive || rfCallBusy() ||
        pocsagTxInProgress || dmrCalibActive || dmrTxHead != dmrTxTail) busyMs = millis();
    if (millis() - busyMs < DMR_TEXT_QUIET_MS) return;
  }
  char text[DMR_TEXT_MAX + 1];
  portENTER_CRITICAL(&dmrTextMux);
  memcpy(text, dmrTexts[0].text, sizeof(text));
  dmrTextCount = dmrTextCount - 1;
  memmove(&dmrTexts[0], &dmrTexts[1], dmrTextCount * sizeof(dmrTexts[0]));
  portEXIT_CRITICAL(&dmrTextMux);
  if (drop) {
    addLogMessage(String("[DMR] Text not sent, ") + (state == DMR_TEXT_NOT_DMR ? "not in DMR mode any more" :
                  state == DMR_TEXT_NO_ID ? "no callsign or DMR ID" : "the radio was busy for 10 minutes") + ": " + text);
    return;
  }
  DmrTextUnit units[DMR_TEXT_UNITS];
  const int n = dmrBuildText(text, DMR_TEXT_FROM, userDmrId, ++id, units);
  uint8_t burst[33];
  for (int i = 0; i < n; i++) {
    dmrBuildDataBurst(units[i].dataType, dmrColorCode, units[i].data, burst);
    enqueueTxFrame(CMD_DMR_DATA2, 0x40 | units[i].dataType, burst);
  }
  dmrTestTxActive = true;
  busyMs = millis();
  addLogMessage("[DMR] Text to your radio (" + String(userDmrId) + "): " + text);
}

// ===== Helper: get the DMR ID to send (with ESSID if set) =====
static uint32_t getDmrIdToSend()
{
  uint32_t id = userDmrId;
  // XLX looks the login ID up in the DMR ID database and ignores IDs it does not know (xlxd
  // CCallsign::IsValid): a hotspot ID with the SSID suffix would never get an answer.
  if (userDmrSsid > 0 && !dmrXlxActive())
  {
    id = userDmrId * 100 + userDmrSsid;
  }
  return id;
}

// ===== Task Init =====
void initDmrTask()
{
  BaseType_t result = xTaskCreatePinnedToCore(
      dmrTask,
      "DMR Task",
      MMDVM_DMR_STACK,
      NULL,
      MMDVM_DMR_PRIORITY,
      &dmrTaskHandle,
      1 // Run on core 1
  );
  if (result != pdPASS)
    log_e("[DMR] Task creation FAILED! Free heap: %u", ESP.getFreeHeap());
}

// ===== DMR Network: Send login packet (RPTL) =====
void connectToDMRNetwork()
{
  dmrLoginStatus = "Connecting...";
  dmrLoggedIn = false;
  dmrState = DMR_STATE::WAITING_LOGIN;
  lastLoginAttempt = millis();
  dmrXlxLinkedModule = 0;                      // a new session: nothing linked on an XLX reflector yet
  xlxLinkDueMs = 0;

  if (dmrXlxActive()) {
    xlxDirRequest();
    const XlxReflector *r = xlxDirFind(dmrXlxNum.c_str());
    if (r && dmrXlxHost != r->host) { dmrXlxHost = r->host; saveSettings(); }
    if (!dmrXlxHost.length()) {
      addLogMessage("[DMR] XLX" + dmrXlxNum + ": address not known yet, waiting for the XLX list");
      dmrLoginStatus = "Waiting for the XLX list";
      return;                                  // stays WAITING_LOGIN: the login timeout retries
    }
    dmrConnHost = dmrXlxHost;
    dmrConnPort = XLX_PORT;
  } else {
    dmrConnHost = dmrServerInUse();
    dmrConnPort = dmrPort;
  }

  uint32_t idToSend = getDmrIdToSend();

  addLogMessage("[DMR] Connecting to " + dmrConnHost + ":" + String(dmrConnPort) +
                (dmrOnBackup() && !dmrXlxActive() ? " (backup server)" : ""));
  addLogMessage("[DMR] Callsign: " + userCallsign + " ID: " + String(idToSend));
  publishMqtt(mqttDmrTaskTopic.c_str(),
              "{\"event\":\"connecting\",\"server\":\"" + jsonStr(dmrConnHost) +
              "\",\"port\":" + String(dmrConnPort) +
              ",\"callsign\":\"" + jsonStr(userCallsign) +
              "\",\"id\":" + String(idToSend) + "}");

  // RPTL packet: "RPTL" (4 bytes) + DMR_ID (4 bytes big-endian)
  uint8_t loginPacket[8];
  memcpy(loginPacket, "RPTL", 4);
  loginPacket[4] = (idToSend >> 24) & 0xFF;
  loginPacket[5] = (idToSend >> 16) & 0xFF;
  loginPacket[6] = (idToSend >> 8) & 0xFF;
  loginPacket[7] = idToSend & 0xFF;

  dmrUdp.beginPacket(dmrConnHost.c_str(), dmrConnPort);
  dmrUdp.write(loginPacket, 8);
  dmrUdp.endPacket();

  addLogMessage("[DMR] Login packet sent (RPTL)");
}

// ===== DMR Network: Send auth packet (RPTK) with SHA256(salt + password) =====
void sendDMRAuth(const uint8_t *salt)
{
  uint32_t idToSend = getDmrIdToSend();

  // Calculate SHA256(salt + password). XLX does not check it: the usual "passw0rd".
  String pass = dmrXlxActive() ? String(XLX_PASSWORD) : dmrPassword;
  size_t passLen = pass.length();
  size_t inputLen = 4 + passLen;
  uint8_t *input = new uint8_t[inputLen];

  memcpy(input, salt, 4);
  memcpy(input + 4, pass.c_str(), passLen);

  uint8_t hash[32];
  mbedtls_md_context_t ctx;
  mbedtls_md_init(&ctx);
  mbedtls_md_setup(&ctx, mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), 0);
  mbedtls_md_starts(&ctx);
  mbedtls_md_update(&ctx, input, inputLen);
  mbedtls_md_finish(&ctx, hash);
  mbedtls_md_free(&ctx);

  delete[] input;

  // RPTK packet: "RPTK" (4) + ID (4 big-endian) + SHA256 hash (32) = 40 bytes
  uint8_t authPacket[40];
  memcpy(authPacket, "RPTK", 4);
  authPacket[4] = (idToSend >> 24) & 0xFF;
  authPacket[5] = (idToSend >> 16) & 0xFF;
  authPacket[6] = (idToSend >> 8) & 0xFF;
  authPacket[7] = idToSend & 0xFF;
  memcpy(authPacket + 8, hash, 32);

  dmrUdp.beginPacket(dmrConnHost.c_str(), dmrConnPort);
  dmrUdp.write(authPacket, 40);
  dmrUdp.endPacket();

  addLogMessage("[DMR] Auth packet sent (RPTK, 40 bytes)");
}

// ===== DMR Network: Send config packet (RPTC) =====
void sendDMRConfig()
{
  uint32_t idToSend = getDmrIdToSend();

  // Build config string (294 bytes) per the Homebrew repeater protocol (RPTC) layout:
  // %-8.8s%09u%09u%02u%02u%8.8s%9.9s%03d%-20.20s%-19.19s%c%-124.124s%-40.40s%-40.40s
  char configString[400];
  memset(configString, 0, sizeof(configString));

  char latitude[20];
  char longitude[20];
  snprintf(latitude, sizeof(latitude), "%08f", atof(hotspotLatitude.c_str()));
  snprintf(longitude, sizeof(longitude), "%09f", atof(hotspotLongitude.c_str()));

  unsigned int power = dmrRfPower;
  if (power > 99) power = 99;
  int height = hotspotHeight;
  if (height > 999) height = 999;

  snprintf(configString, sizeof(configString),
           "%-8.8s%09u%09u%02u%02u%8.8s%9.9s%03d%-20.20s%-19.19s%c%-124.124s%-40.40s%-40.40s",
           userCallsign.c_str(),       // Callsign (8 chars)
           dmrRxFreq,                  // RX Frequency (9 digits)
           dmrTxFreq,                  // TX Frequency (9 digits)
           power,                      // Power (2 digits)
           (unsigned int)dmrColorCode, // Color Code (2 digits)
           latitude,                   // Latitude (8 chars)
           longitude,                  // Longitude (9 chars)
           height,                     // Height (3 digits)
           hotspotLocation.c_str(),    // Location (20 chars)
           hotspotDescription.c_str(), // Description (19 chars)
           '4',                        // Slots ('4' = simplex)
           hotspotUrl.c_str(),         // URL (124 chars)
           firmwareVersion.c_str(),    // Version (40 chars)
           "MMDVM_ESP32_Hotspot");     // Software (40 chars). BrandMeister strips "MMDVM_" and
                                       // shows "ESP32_Hotspot (MMDVM)" in the Hardware column

  // RPTC packet: "RPTC" (4) + ID (4 big-endian) + config (294) = 302 bytes
  uint8_t configPacket[302];
  memset(configPacket, 0, sizeof(configPacket));

  memcpy(configPacket, "RPTC", 4);
  configPacket[4] = (idToSend >> 24) & 0xFF;
  configPacket[5] = (idToSend >> 16) & 0xFF;
  configPacket[6] = (idToSend >> 8) & 0xFF;
  configPacket[7] = idToSend & 0xFF;
  memcpy(configPacket + 8, configString, 294);

  dmrUdp.beginPacket(dmrConnHost.c_str(), dmrConnPort);
  dmrUdp.write(configPacket, 302);
  dmrUdp.endPacket();

  addLogMessage("[DMR] Config packet sent (RPTC, 302 bytes)");
}

// ===== DMR Network: Send keepalive (RPTPING) =====
void sendDMRKeepalive()
{
  uint32_t idToSend = getDmrIdToSend();

  // RPTPING packet: "RPTPING" (7) + ID (4 big-endian) = 11 bytes
  uint8_t keepalive[11];
  memcpy(keepalive, "RPTPING", 7);
  keepalive[7] = (idToSend >> 24) & 0xFF;
  keepalive[8] = (idToSend >> 16) & 0xFF;
  keepalive[9] = (idToSend >> 8) & 0xFF;
  keepalive[10] = idToSend & 0xFF;

  dmrUdp.beginPacket(dmrConnHost.c_str(), dmrConnPort);
  dmrUdp.write(keepalive, 11);
  dmrUdp.endPacket();
}

// ===== XLX: reflector audio (TG 9) goes to the radio as TG 6 =====
// The full LC of the header/terminator and the embedded LC of voice B-E are built again for TG 6
// with the hotspot's colour code (the reflector uses colour code 1); the sync and the voice stay
// as they came.
static inline void putBurstBit(uint8_t *out, int bit, int val) {
  uint8_t mask = 1 << (7 - (bit & 7));
  if (val) out[bit >> 3] |= mask; else out[bit >> 3] &= (uint8_t)~mask;
}

static void xlxRewriteBurst(uint8_t flags, uint32_t src, const uint8_t *in, uint8_t out[33]) {
  static uint32_t embSrc = 0;
  static uint8_t embCc = 0xFF;
  static bool emb[128];
  memcpy(out, in, 33);
  uint8_t frameType = (flags >> 4) & 0x03, low = flags & 0x0F;
  uint8_t built[33];
  if (frameType == 2 && (low == DMR_DT_VOICE_LC_HEADER || low == DMR_DT_TERMINATOR_WITH_LC)) {
    uint8_t lc[12];
    dmrBuildFullLc(low, src, XLX_RF_TG, true, lc);
    dmrBuildDataBurst(low, dmrColorCode, lc, built);
    for (int b = 0; b < 264; b++)
      if (b < 108 || b >= 156) putBurstBit(out, b, (built[b >> 3] >> (7 - (b & 7))) & 1);   // info + slot type
  } else if (frameType == 0 && low >= 1 && low <= 5) {
    if (src != embSrc || embCc != dmrColorCode) {
      dmrBuildEmbeddedLc(src, XLX_RF_TG, true, emb);
      embSrc = src;
      embCc = dmrColorCode;
    }
    dmrBuildVoiceBurst(low, dmrColorCode, emb, built);
    for (int b = 108; b < 156; b++) putBurstBit(out, b, (built[b >> 3] >> (7 - (b & 7))) & 1);   // EMB + LC fragment
  }
}

// ===== Talker Alias towards the radio =====
// A radio without the caller in its contacts only shows the DMR ID. When the lookup has the caller,
// the hotspot sends "CALLSIGN Name" as Talker Alias, the same way MMDVMHost does (see below).

// UTF-8 (database text) -> ISO-8859-1 for the alias; characters outside Latin-1 become '?'.
static String utf8ToLatin1(const String &in) {
  String out;
  for (unsigned i = 0; i < in.length(); i++) {
    uint8_t c = (uint8_t)in[i];
    if (c < 0x80) { if (c >= 0x20) out += (char)c; continue; }
    if ((c == 0xC2 || c == 0xC3) && i + 1 < in.length()) {
      out += (char)(((c & 0x03) << 6) | ((uint8_t)in[++i] & 0x3F));
      continue;
    }
    while (i + 1 < in.length() && ((uint8_t)in[i + 1] & 0xC0) == 0x80) i++;   // skip the rest
    out += '?';
  }
  return out;
}

// The caller sends a Talker Alias of their own in this call (set by tryExtractTA from the frames as
// they came from the network, before talkerAliasRewrite touches them)
static bool netCallerTaSeen = false;

// As MMDVMHost DMRSlot::nextNetTalkerAlias (7a33bc4): every second superframe carries one piece of our
// alias in frames B-E (header, block 1, ... in turn); the other superframes go out as they came. Once
// the caller's own Talker Alias shows up, ours stops for the rest of the call, so the radio never puts
// together a mix of the two. Frame F (null/RC fragment) is never touched.
static void talkerAliasRewrite(uint8_t flags, bool isNewTx, uint32_t src, uint32_t dst, bool group,
                               const String &callsign, const String &name, uint8_t burst[33]) {
  static uint8_t pieces = 0, next = 0;
  static bool turn = true, aliasNow = false;
  static uint8_t taLc[4][9];
  static bool emb[128];
  (void)src; (void)dst; (void)group;
  if (isNewTx) {
    pieces = 0;
    next = 0;
    turn = true;
    aliasNow = false;
  }
  uint8_t frameType = (flags >> 4) & 0x03, low = flags & 0x0F;

  if (frameType == 1) {                        // voice sync = frame A: a new superframe starts
    aliasNow = false;
    if (!dmrTalkerAlias || netCallerTaSeen) return;
    if (!pieces && callsign.length()) {        // the lookup result can come a little after the start
      String text = callsign;
      if (name.length()) text += " " + name;
      String latin1 = utf8ToLatin1(text);
      latin1.trim();
      if (latin1.length() > 27) latin1 = latin1.substring(0, 27);
      pieces = (uint8_t)dmrBuildTalkerAlias(latin1.c_str(), taLc);
      if (pieces && mmdvmDebug) addLogMessage("[DMR-TA] Sending Talker Alias: " + latin1);
    }
    if (!pieces) return;
    turn = !turn;
    if (!turn) return;                         // this superframe goes out as it came
    dmrBuildEmbeddedLcRaw(taLc[next], emb);
    next = (uint8_t)((next + 1) % pieces);
    aliasNow = true;
    return;
  }
  if (!aliasNow || frameType != 0 || low < 1 || low > 4) return;
  uint8_t built[33];
  dmrBuildVoiceBurst(low, dmrColorCode, emb, built);
  for (int b = 108; b < 156; b++) putBurstBit(burst, b, (built[b >> 3] >> (7 - (b & 7))) & 1);
}

// ===== Net->RF jitter handling, as MMDVMHost DMRSlot ([DMR Network] Jitter=360) =====
// MMDVM_HS switches its transmitter off the moment its TX buffer runs empty (IO.cpp: setRX when
// m_txBuffer is empty) - it does NOT send idle frames. Network packets come at the rate they are
// spoken, so without a cushion one late WiFi/BrandMeister packet empties the modem and the carrier
// drops: the radio loses the call and only picks it up again at the next sync (audio, gap, audio...).
// MMDVMHost keeps the transmitter up the same way as here:
//   1. a new network call starts with 360 ms (6 bursts) in front of it - MMDVMHost queues idle
//      bursts, here voice LC headers of the call (also a header for radios that missed BM's own);
//   2. lost packets (voice position jumps) are filled with silent voice bursts (insertSilence);
//   3. no packet for 360 ms in the middle of a call: 6 silent bursts (MMDVMHost's packet timer),
//      at most 4 times in a row (1.4 s), so a call that ended without terminator does not hang on.
static const uint8_t      NET_JITTER_BURSTS = 6;        // 360 ms
static const unsigned long NET_JITTER_MS = 360;
static bool     netVoiceOn = false;                     // voice bursts of a network call are going out
static uint8_t  netLastN = 0;                           // voice position of the last burst (0 = A .. 5 = F)
static uint32_t netVoiceSrc = 0, netVoiceDst = 0;
static bool     netVoiceGroup = true;
static uint8_t  netVoiceSlot = 2;
static unsigned long netLastFillMs = 0;
static uint8_t  netStallFills = 0;
uint32_t dmrNetFilledBursts = 0;                        // silent bursts put in since boot (lost / late)

static void netEnqueueSilence(uint8_t count) {
  uint8_t cmd = netVoiceSlot == 1 ? CMD_DMR_DATA1 : CMD_DMR_DATA2;
  bool emb[128];
  dmrBuildEmbeddedLc(netVoiceSrc, netVoiceDst, netVoiceGroup, emb);
  uint8_t burst[33];
  for (uint8_t i = 0; i < count; i++) {
    uint8_t n = (uint8_t)((netLastN + 1) % 6);
    dmrBuildVoiceBurst(n, dmrColorCode, emb, burst);
    if (!enqueueTxFrame(cmd, 0x00, burst)) return;
    netLastN = n;
    dmrNetFilledBursts++;
  }
}

static void netJitterPrefill(uint8_t slot, uint32_t src, uint32_t dst, bool group) {
  uint8_t cmd = slot == 1 ? CMD_DMR_DATA1 : CMD_DMR_DATA2;
  uint8_t lc[12], burst[33];
  dmrBuildFullLc(DMR_DT_VOICE_LC_HEADER, src, dst, group, lc);
  dmrBuildDataBurst(DMR_DT_VOICE_LC_HEADER, dmrColorCode, lc, burst);
  for (uint8_t i = 0; i < NET_JITTER_BURSTS; i++) enqueueTxFrame(cmd, 0x00, burst);
}

// Called by the DMR task every pass: a network call went quiet without its terminator
static void netStallCheck() {
  if (!netVoiceOn || !netRxActive || netStallFills >= 4) return;
  unsigned long now = millis();
  unsigned long since = netLastFillMs > netRxLastPktTime ? netLastFillMs : netRxLastPktTime;
  if (now - since < NET_JITTER_MS) return;
  netEnqueueSilence(NET_JITTER_BURSTS);                  // a whole superframe: netLastN stays the same
  netLastFillMs = now;
  netStallFills++;
  if (mmdvmDebug) addLogMessage("[DMR] Net→RF: no packet for " + String(now - netRxLastPktTime) + " ms, filling in");
}

// Data call from the network (SMS to the radio): shown, and its end found from the header's block
// count (from fernandofatech's CE fork, e7712ce)
static bool    netDataOn = false;
static uint8_t netDataLeft = 0;
static uint32_t netDataSrc = 0, netDataDst = 0;

static void netDataFrame(uint8_t dt, const uint8_t *burst, uint32_t src, uint32_t dst, bool group) {
  if (dmrIsDataBlock(dt)) {
    if (netDataLeft && !--netDataLeft) netDataOn = false;
    return;
  }
  DmrDataInfo d;
  bool ok = dmrDecodeDataInfo(burst, dt, d);
  if (!netDataOn || src != netDataSrc || dst != netDataDst) showDataCall(src, dst, group, "From the network");
  netDataOn = true;
  netDataSrc = src;
  netDataDst = dst;
  if (ok && dt == DMR_DT_DATA_HEADER) {
    netDataLeft = d.blocks;
    if (!d.blocks) netDataOn = false;
  }
}

// ===== DMR Network: Process a validated DMRD packet =====
// Called from both the UDP receive path and the ESP-NOW receiver inject path.
// Does NOT forward over ESP-NOW (only the UDP path does that, to avoid loops).
static uint32_t netStreamsSkippedFrames = 0;      // frames of other streams dropped during this call (stream lock)

static void processDMRDPacket(const uint8_t* packet, int len)
{
  dmrLastNetRxMs = millis();                   // TFT data arrow (counts also while RF holds it back)
  uint8_t seqNo = packet[4];
  uint32_t srcId = (packet[5] << 16) | (packet[6] << 8) | packet[7];
  uint32_t dstId = (packet[8] << 16) | (packet[9] << 8) | packet[10];
  uint8_t slotBits = packet[15];
  uint8_t slotNo = (slotBits & 0x80) ? 2 : 1;
  bool isGroup = (slotBits & 0x40) == 0;   // Homebrew protocol: bit 6 = call type, 0 = group, 1 = private
  uint8_t xlxBurst[33];
  const uint8_t *burstOut = &packet[20];
  if (dmrXlxActive() && isGroup && slotNo == XLX_SLOT && dstId == XLX_NET_TG) {
    dstId = XLX_RF_TG;                         // XLX: the radio hears the reflector on TG 6
    xlxRewriteBurst(slotBits, srcId, &packet[20], xlxBurst);
    burstOut = xlxBurst;
  }

  // C4FM > DMR: the modem belongs to the cross mode. Only group calls to its talkgroup go there (the
  // cross mode holds them back itself while the C4FM radio talks); nothing else is shown or played.
  // From fernandofatech's CE fork (5637ebf).
  // NXDN > DMR the same way, with its own talkgroup.
  bool bridge = netBridgeActive();
  bool local = dmrLocal();                     // DMR > YSF / NXDN: from the reflector, via the bridge
  if (!bridge && !local && mmdvmActiveMode != MMDVM_MODE_DMR) return;   // a mode switch is running
  if (bridge) {
    bool nx = mmdvmActiveMode == MMDVM_MODE_NXDN2DMR;
    if (!isGroup || dstId != (nx ? nxdn2dmrTg : ysf2dmrTg)) {
      if (nx) nxdn2dmrStats.otherTg++;
      else ysf2dmrStats.otherTg++;
      return;
    }
  }

  // RF has priority: while the user's radio is transmitting, a simplex hotspot must not key up.
  // The network call is dropped meanwhile; after the user releases it is picked up as a new call.
  if (dmrTestTxActive) return;                 // test transmission owns the modem (a few seconds)
  static uint32_t heldSrc = 0;                 // log "held" once per call
  if (!rfCallBusy()) heldSrc = 0;
  if (rfCallBusy()) {
    if (srcId != heldSrc) {
      addLogMessage("[DMR] Net→RF held (RF busy): " + String(srcId) + "→" + String(dstId));
      heldSrc = srcId;
    }
    return;
  }

  // Stream lock: one network call at a time, as a repeater. On a busy talkgroup (TG 91) BrandMeister
  // sends several streams at once on the same slot; passed through, the radio got the voice of two or
  // three callers interleaved in one transmission (2552 frames, three callers) and muted parts of it.
  // The stream that was first keeps the hotspot until its terminator, or until it sends nothing for
  // 500 ms (lost terminator / caller gone); frames of other streams meanwhile are dropped.
  {
    static uint32_t lockStream = 0, lockSrc = 0, skippedStream = 0;
    static unsigned long lockLastMs = 0;
    uint32_t streamId = ((uint32_t)packet[16] << 24) | ((uint32_t)packet[17] << 16) | ((uint32_t)packet[18] << 8) | packet[19];
    unsigned long nowLock = millis();
    bool locked = lockStream && nowLock - lockLastMs <= 500;
    if (locked && streamId != lockStream) {
      netStreamsSkippedFrames++;
      if (streamId != skippedStream) {               // one line per skipped stream
        skippedStream = streamId;
        addLogMessage("[DMR] Net→RF skipped: " + String(srcId) + "→" + String(dstId) + " (" + String(lockSrc) + " is on the air)");
      }
      return;
    }
    lockStream = streamId;
    lockSrc = srcId;
    lockLastMs = nowLock;
    if (((slotBits >> 4) & 0x03) == 2 && (slotBits & 0x0F) == 2) lockStream = 0;   // terminator: free now
  }

  // New transmission = different station, OR no network packet for 3s.
  // Using netRxActive/netRxLastPktTime (network layer) instead of dmrTxActive
  // (modem layer) avoids re-triggering the log/MQTT every time POCSAG holds
  // the modem and the 500ms modem-idle timeout fires mid-conversation.
  unsigned long nowPkt = millis();
  bool isNewTx = !netRxActive ||
                 (nowPkt - netRxLastPktTime > NET_RX_IDLE_MS) ||
                 netRxSrcId != srcId ||
                 netRxDstId != dstId;

  // Always update network RX tracking
  netRxActive = true;
  netRxLastPktTime = nowPkt;
  if (isNewTx) {
    netRxSrcId = srcId;
    netRxDstId = dstId;
    netRxSlot  = slotNo;
  }

  // Homebrew/DMRD packets carry a sequence number specifically so a receiver can tell when the
  // network dropped or reordered one - nothing upstream of this reports it on its own, so this is
  // the only place real BrandMeister/UDP packet loss (as opposed to a local TX issue) becomes visible.
  {
    static uint8_t expectedSeqNo = 0;
    static unsigned long seqGapLogMs = 0;
    // A large jump (esp. one that lands back near 0) is BrandMeister restarting the seq counter for
    // a new stream within the same srcId/dstId/slot (e.g. a brief re-key), not real loss that size -
    // genuine UDP loss on a working link only ever drops a handful of frames at a time.
    uint8_t gap = (uint8_t)(seqNo - expectedSeqNo);
    // Debug only: a missing packet now and then is normal (WiFi/BrandMeister) and the modem's buffer
    // covers it without an audible drop, so the line only worried users (#22).
    if (mmdvmDebug && !isNewTx && seqNo != expectedSeqNo && gap <= 20) {
      unsigned long nowSeq = millis();
      if (nowSeq - seqGapLogMs > 500) {
        addLogMessage("[DMR] Net RX sequence gap: expected " + String(expectedSeqNo) + ", got " +
                      String(seqNo) + " - packet(s) lost or reordered (network/WiFi, or dropped in this hotspot)");
        seqGapLogMs = nowSeq;
      }
    }
    expectedSeqNo = seqNo + 1;
  }

  // Get user info — cache only (fast). If not cached, queue an async lookup.
  // The lookup task will update the OLED when it completes without blocking
  // the DMR task, which would otherwise delay keepalives and cause disconnects.
  String userInfo = getCachedDmrUserInfo(srcId);
  if (isNewTx) {
    if (!userInfo.isEmpty()) {
      addLogMessage("[DMR-LOOKUP] Found in cache: " + userInfo);
    } else if (dmrLookupQueue != nullptr) {
      // Skip if this ID was already queued recently (avoids duplicate lookups when
      // the same station calls back while the first async lookup is still running)
      static uint32_t lastQueuedId = 0;
      if (srcId != lastQueuedId) {
        xQueueSend(dmrLookupQueue, &srcId, 0);  // non-blocking, drop if queue full
        lastQueuedId = srcId;
      }
    }
  }
  String callsign, name, city, state, country;
  parseDmrUserInfo(userInfo, callsign, name, city, state, country);
  if (local && mmdvmActiveMode == MMDVM_MODE_DMR2NXDN) {   // DMR > NXDN: the NXDN caller (radioid.net)
    char nc[11];
    uint16_t nid = dmr2nxdnNetCaller(nc);
    if (nid) {
      String c, n, ci, co;
      if (nxdnNameLookup(nid, c, n, ci, co)) { callsign = c; name = n; city = ci; state = ""; country = co; }
      else { callsign = nc[0] ? String(nc) : String("NXDN ") + String(nid); name = city = state = country = ""; }
    }
    uint16_t tg = nxdnLinkedTg();
    setModeCallRoute(MMDVM_MODE_DMR2NXDN, tg ? "NXDN TG " + String(tg) : String("NXDN"), true);
  }
  else if (local) {                              // DMR > YSF: the YSF caller, its name from radioid.net
    char yc[11];
    dmr2ysfNetCaller(yc);
    if (yc[0] && strcmp(yc, "?")) {
      callsign = yc;
      name = city = state = country = "";
      ysfNameLookup(yc, name, city, country);
    }
    setModeCallRoute(MMDVM_MODE_DMR2YSF, ysfSettings.reflName[0] ? String(ysfSettings.reflName) : String("YSF"), true);
  }
  else if (bridge) setModeCallRoute(mmdvmActiveMode, "TG " + String(dstId), true);   // DMR → the C4FM / NXDN radio
  else setDmrCallRoute(dstId, slotNo, isGroup, true);   // network → RF (for the displays)
  setDmrTxUserInfo(callsign, String(srcId), name, city, state, country);

  // Talker Alias: extract from embedded LC and show while DB lookup is pending.
  // tryExtractTA() maintains its own state machine across frames; it returns
  // non-empty text only when a new TA block completes (roughly once per 4 frames).
  {
      static String lastTa;
      if (isNewTx) lastTa = "";
      uint8_t ftTa = (slotBits >> 4) & 0x03, dtTa = slotBits & 0x0F;   // SMS / GPS bursts carry no alias
      bool dataTa = ftTa == 2 && (dtTa == DMR_DT_CSBK || dtTa == DMR_DT_DATA_HEADER || dmrIsDataBlock(dtTa));
      String ta = dataTa ? String() : tryExtractTA(&packet[20], isNewTx);
      if (ta.length() > 0 && userInfo.isEmpty() && ta != lastTa) {
          setDmrTxUserInfo(ta, String(srcId), "", "", "", "");
          addLogMessage("[DMR-TA] Talker Alias: " + ta);
          lastTa = ta;
      }
  }

  // Log and publish once per new transmission (after user info is parsed)
  if (isNewTx) {
    addLogMessage("[DMR] Net→RF: " + String(srcId) + "→" +
                  (isGroup ? "TG" : "") + String(dstId) +
                  " slot=" + String(slotNo));
    if (userInfo.length() > 0)
      addLogMessage("[DMR] SRC UserInfo: " + userInfo);

    // Store callsign for the "ended" event
    netRxCallsign = callsign;

    // Publish full user info as JSON.
    // source=cache means data is complete; source=pending means user_info event follows.
    String json = "{\"event\":\"net2rf\""
                  ",\"src\":" + String(srcId) +
                  ",\"dst\":" + String(dstId) +
                  ",\"slot\":" + String(slotNo) +
                  ",\"group\":" + (isGroup ? "true" : "false") +
                  ",\"source\":\"" + (userInfo.isEmpty() ? "pending" : "cache") + "\"" +
                  ",\"callsign\":\"" + jsonStr(callsign) + "\"" +
                  ",\"name\":\"" + jsonStr(name) + "\"" +
                  ",\"city\":\"" + jsonStr(city) + "\"" +
                  ",\"state\":\"" + jsonStr(state) + "\"" +
                  ",\"country\":\"" + jsonStr(country) + "\"}";
    publishMqtt(mqttDmrTaskTopic.c_str(), json.c_str());
  }

  // Helper: enqueue one frame into the TX circular buffer
  uint8_t txCmd = (slotNo == 1) ? CMD_DMR_DATA1 : CMD_DMR_DATA2;
  auto enqueue = [&](const uint8_t* frameData33) -> bool {
    int nextHead = (dmrTxHead + 1) % DMR_TX_BUFFER_SIZE;
    if (nextHead == dmrTxTail) {
      // TX ring buffer full: the modem isn't draining frames as fast as the network delivers
      // them (jitter burst, or the pacer falling behind). This is the actual audio-drop path -
      // silent before, so summarize instead of dropping one line per 60 ms frame.
      static unsigned long lastTxDropLogMs = 0;
      static uint32_t txDropCount = 0;
      txDropCount++;
      unsigned long now = millis();
      if (now - lastTxDropLogMs > 1000) {
        addLogMessage("[DMR] Net→RF TX buffer full - dropped " + String(txDropCount) + " frame(s)");
        txDropCount = 0;
        lastTxDropLogMs = now;
      }
      return false; // full
    }
    DmrTxFrame &f = dmrTxBuffer[dmrTxHead];
    f.data[0] = 0x00;
    memcpy(&f.data[1], frameData33, 33);
    f.cmd   = txCmd;
    f.valid = true;
    dmrTxHead = nextHead;
    return true;
  };

  if (bridge) {                                  // C4FM / NXDN > DMR: converted in the mode core
    uint8_t ftB = (slotBits >> 4) & 0x03, dtB = slotBits & 0x0F;
    if (ftB == 0 || ftB == 1) voiceTapDmr(slotNo, true, false, burstOut);       // web player (/player)
    else if (dtB == DMR_DT_VOICE_LC_HEADER) voiceTapDmr(slotNo, false, true, burstOut);
    if (mmdvmActiveMode == MMDVM_MODE_NXDN2DMR) nxdn2dmrFromNetwork(packet, callsign.c_str());
    else ysf2dmrFromNetwork(packet, callsign.c_str());
    return;
  }

  if (mmdvmReady)
  {
    // Queue every frame exactly once — LC header, voice, terminator.
    // The modem firmware's DMRTX state machine handles the protocol timing
    // and LC embedding on-air. Extra host-side injections add non-voice
    // frames that the radio hears as data bursts / audio glitches.
    // The sync pattern is rewritten like MMDVMHost does (CSync::addDMR*Sync): network bursts keep
    // whatever sync their source sent, often BS (repeater) sync. A simplex hotspot must send MS sync -
    // strict radios (TYT MD380) ignore BS sync on a simplex channel, the AT-878 accepts both (#22).
    uint8_t frameType = (slotBits >> 4) & 0x03;   // 1 = voice sync (frame A), 2 = data sync
    uint8_t dtNet = slotBits & 0x0F;
    // SMS / GPS data call (CSBK, data header, data blocks): no jitter cushion, no Talker Alias
    bool data = frameType == 2 && (dtNet == DMR_DT_CSBK || dtNet == DMR_DT_DATA_HEADER || dmrIsDataBlock(dtNet));
    if (data) {
      netDataFrame(dtNet, burstOut, srcId, dstId, isGroup);
      uint8_t dataBurst[33];                     // this hotspot's colour code + MS data sync (MMDVMHost regenerates them)
      memcpy(dataBurst, burstOut, 33);
      dmrSetSlotType(dataBurst, dmrColorCode, dtNet);
      enqueue(dataBurst);
      return;
    }
    netDataOn = false;
    // Jitter handling (see netJitterPrefill): cushion in front of a new call, lost bursts filled in
    if (isNewTx) {
      netVoiceOn = false;
      netJitterPrefill(slotNo, srcId, dstId, isGroup);
    }
    netStallFills = 0;
    if (isNewTx) netQErrs = netQBits = netQLost = netQFrames = 0;
    if (frameType == 0 || frameType == 1) {
      uint8_t n = frameType == 1 ? 0 : (slotBits & 0x0F);   // voice position A..F
      if (n > 5) return;
      if (netVoiceOn) {
        if (n == netLastN) return;                           // duplicate (MMDVMHost drops it too)
        uint8_t missing = (uint8_t)((n - (netLastN + 1) + 12) % 6);
        if (missing) {
          netEnqueueSilence(missing);
          // The web player gets the same silence as the radio: without it a lost packet was a skip (60 ms of speech
          // gone, the next word too early), which sounded choppy at a few % loss. Only the voice bits are tapped,
          // so frame A (no embedded LC) will do.
          static const bool noEmb[128] = {};
          uint8_t sil[33];
          dmrBuildVoiceBurst(0, dmrColorCode, noEmb, sil);
          for (uint8_t i = 0; i < missing; i++) voiceTapDmr(slotNo, true, false, sil);
        }
        netQLost += missing;
        netQFrames += missing;
      }
      netQFrames++;
      netQErrs += dmrVoiceBurstErrors(burstOut);
      netQBits += 141;
      voiceTapDmr(slotNo, true, false, burstOut);           // web player (/player)
      if (n == 0) netQualityShow(srcId);                    // BER + loss columns, once a superframe
      netVoiceOn = true;
      netLastN = n;
      netVoiceSrc = srcId;
      netVoiceDst = dstId;
      netVoiceGroup = isGroup;
      netVoiceSlot = slotNo;
    } else if (frameType == 2 && (slotBits & 0x0F) == DMR_DT_TERMINATOR_WITH_LC) {
      netVoiceOn = false;
    } else if (frameType == 2 && (slotBits & 0x0F) == DMR_DT_VOICE_LC_HEADER) {
      voiceTapDmr(slotNo, false, true, burstOut);           // web player: encrypted or not
    }
    uint8_t rfBurst[33];
    memcpy(rfBurst, burstOut, 33);
    if (frameType == 1 || frameType == 2) dmrSetMsSync(rfBurst, frameType == 1);
    talkerAliasRewrite(slotBits, isNewTx, srcId, dstId, isGroup, callsign, name, rfBurst);
    enqueue(rfBurst);
  }
}

// ===== DMR Network: Handle incoming UDP packets + ESP-NOW injections =====
#if ESPNOW_SENDER
// Sender: RF calls from relay nodes (ESP-NOW uplink) → BrandMeister. The repeater ID is replaced by
// this hotspot's own ID: BrandMeister only accepts packets for the logged-in repeater.
static void forwardRelayUplink() {
  static uint32_t lastStream = 0, frames = 0, upSrc = 0, upDst = 0;
  EspNowDmrNetPacket ep;
  while (xQueueReceive(espnowDmrUplinkQueue, &ep, 0) == pdTRUE) {
    if (ep.type != ESPNOW_TYPE_DMR_UP || ep.len < 55 || memcmp(ep.data, "DMRD", 4) != 0) continue;
    if (!dmrLoggedIn || dmrState != DMR_STATE::CONNECTED) continue;
    uint32_t rpt = getDmrIdToSend();
    ep.data[11] = rpt >> 24; ep.data[12] = rpt >> 16; ep.data[13] = rpt >> 8; ep.data[14] = rpt;
    dmrUdp.beginPacket(dmrConnHost.c_str(), dmrConnPort);
    dmrUdp.write(ep.data, ep.len);
    dmrUdp.endPacket();
    dmrLastNetTxMs = millis();
    uint32_t stream = ((uint32_t)ep.data[16] << 24) | ((uint32_t)ep.data[17] << 16) |
                      ((uint32_t)ep.data[18] << 8) | ep.data[19];
    if (stream != lastStream) {
      lastStream = stream;
      frames = 0;
      upSrc = ((uint32_t)ep.data[5] << 16) | ((uint32_t)ep.data[6] << 8) | ep.data[7];
      upDst = ((uint32_t)ep.data[8] << 16) | ((uint32_t)ep.data[9] << 8) | ep.data[10];
      addLogMessage("[DMR] Relay→Net: " + String(upSrc) + "→" + ((ep.data[15] & 0x40) ? "" : "TG") +
                    String(upDst) + " slot=" + String((ep.data[15] & 0x80) ? 2 : 1) + " (UniversalMesh node)");
    }
    frames++;
    if ((ep.data[15] & 0x30) == 0x20 && (ep.data[15] & 0x0F) == DMR_DT_TERMINATOR_WITH_LC)
      addLogMessage("[DMR] Relay→Net ended: " + String(upSrc) + "→" + String(upDst) +
                    " (" + String(frames) + " frames)");
  }
}
#endif

static void handleDMRUdpPacket(uint8_t *packet, int len);

void handleDMRNetwork()
{
  if (dmrLocal()) {                                   // DMR > YSF / NXDN: calls from the reflector, via the bridge
    uint8_t bp[55];
    bool nx = mmdvmActiveMode == MMDVM_MODE_DMR2NXDN;
    for (int n = 0; n < 16 && (nx ? dmr2nxdnToRf(bp) : dmr2ysfToRf(bp)); n++) processDMRDPacket(bp, sizeof(bp));
    while (dmrUdp.parsePacket() > 0) dmrUdp.clear();  // nothing from an old session piles up
    return;
  }
#if ESPNOW_SENDER
  if (!dmrServerEspNow && espnowDmrUplinkQueue) forwardRelayUplink();
  // Relay mode: drain queued ESP-NOW DMRD packets each loop iteration.
  // The ESP-NOW receive callback (WiFi task context) enqueues; we process here
  // in the DMR task context — same as if the packet arrived via UDP.
  // No re-forwarding: processDMRDPacket() never calls espnowSendDmrNetPacket().
  if (dmrServerEspNow && espnowDmrNetQueue) {
    EspNowDmrNetPacket ep;
    while (xQueueReceive(espnowDmrNetQueue, &ep, 0) == pdTRUE) {
      if (ep.type == ESPNOW_TYPE_DMR_NET &&
          ep.len >= 55 && ep.len <= 60 &&
          memcmp(ep.data, "DMRD", 4) == 0) {
        processDMRDPacket(ep.data, (int)ep.len);
      }
    }
    return; // skip BrandMeister UDP
  }
#endif

  // Drain every datagram that is waiting, not just one per DMR task pass. Reading one packet per
  // pass (pass = 10 ms delay + modem work, longer when the task stalls) let lwIP's small UDP receive
  // queue overflow during a stall, and the overflow showed up as single-packet "sequence gaps" in
  // network audio (issue #22). The cap keeps a flood from starving the rest of the task.
  uint8_t packet[512];
  for (int n = 0; n < 32; n++) {
    if (!dmrUdp.parsePacket()) break;
    int len = dmrUdp.read(packet, sizeof(packet));
    if (len <= 0) continue;
    handleDMRUdpPacket(packet, len);
  }
}

// One datagram from the master (login/auth answers, pings, DMRD audio)
static void handleDMRUdpPacket(uint8_t *packet, int len)
{
  lastMasterRxMs = millis();

  // --- MSTNAK: Negative acknowledgment ---
  if (len >= 6 && memcmp(packet, "MSTNAK", 6) == 0)
  {
    dmrLoggedIn = false;
    dmrLoginStatus = "Login Failed";

    // The stage and what it usually means, as documented in DMRGateway (DMRNetwork.cpp).
    // From fernandofatech's CE fork.
    String stage, hint;
    uint8_t code;
    switch (dmrState)
    {
    case DMR_STATE::WAITING_LOGIN:
      stage = "LOGIN";  code = NAK_LOGIN;
      hint = "ID not recognised or not permitted on this network (DMR ID / ESSID)";
      break;
    case DMR_STATE::WAITING_AUTH:
      stage = "AUTH";   code = NAK_AUTH;
      hint = "wrong hotspot password (BrandMeister: the one from your SelfCare page)";
      break;
    case DMR_STATE::WAITING_CONFIG:
      stage = "CONFIG"; code = NAK_CONFIG;
      hint = "configuration refused: often this ID is already connected elsewhere (use another ESSID)";
      break;
    case DMR_STATE::CONNECTED:
      stage = "RUNNING"; code = NAK_RUNNING;
      hint = "session dropped by the master (same ID logged in elsewhere?)";
      break;
    default:
      stage = "UNKNOWN"; code = NAK_NONE;
      break;
    }
    lastNakStage = code;
    lastNakMs = millis();
    if (code == NAK_AUTH) dmrLoginStatus = "Wrong hotspot password";
    addLogMessage("[DMR] Master NAK at stage " + stage + (hint.length() ? " - " + hint : ""));
    publishMqtt(mqttDmrTaskTopic.c_str(), ("{\"event\":\"nak\",\"stage\":\"" + stage + "\"}").c_str());

    if (!dmrXlxActive() && dmrBackup.refused())
      addLogMessage("[DMR] The backup server refused the login: back to " + dmrServer);
    dmrState = DMR_STATE::DISCONNECTED;
    return;
  }

  // --- RPTACK: Positive acknowledgment (drives state machine) ---
  // The login ACK carries the salt (10 bytes). Later ones are 10 bytes on BrandMeister, but a bare
  // "RPTACK" on XLX reflectors (xlxd EncodeAckPacket, 6 bytes, no ID) - both are accepted, as
  // MMDVMHost does.
  if (len >= 6 && memcmp(packet, "RPTACK", 6) == 0)
  {
    if (dmrState == DMR_STATE::WAITING_LOGIN && len < 10) return;   // no salt: not a login answer
    switch (dmrState)
    {
    case DMR_STATE::WAITING_LOGIN:
    {
      // Save the 4-byte salt from the ACK
      memcpy(dmrSalt, packet + 6, 4);

      String saltHex = "[DMR] Login ACK, salt: ";
      for (int i = 0; i < 4; i++)
      {
        if (dmrSalt[i] < 0x10) saltHex += "0";
        saltHex += String(dmrSalt[i], HEX);
      }
      addLogMessage(saltHex);

      dmrState = DMR_STATE::WAITING_AUTH;
      sendDMRAuth(dmrSalt);
      break;
    }
    case DMR_STATE::WAITING_AUTH:
      addLogMessage("[DMR] Auth ACK received, sending config...");
      dmrState = DMR_STATE::WAITING_CONFIG;
      sendDMRConfig();
      break;

    case DMR_STATE::WAITING_CONFIG:
      dmrLoggedIn = true;
      dmrLoginStatus = "Connected";
      netHealthMasterBack();
      dmrState = DMR_STATE::CONNECTED;
      loginAttempts = 0;
      lastKeepalive = millis();
      lastMasterRxMs = millis();
      addLogMessage(dmrXlxActive() ? "[DMR] Config ACK - CONNECTED to XLX" + dmrXlxNum + "!"
                                    : dmrOnBackup() ? "[DMR] Config ACK - CONNECTED to the backup server " + dmrServer2 + "!"
                                    : String("[DMR] Config ACK - CONNECTED to BrandMeister!"));
      if (dmrXlxActive()) xlxLinkDueMs = millis() + 1500;   // link the module shortly
      publishMqtt(mqttDmrTaskTopic.c_str(), "{\"event\":\"connected\"}");
      break;

    case DMR_STATE::DISCONNECTED:
      addLogMessage("[DMR] RPTACK received but DISCONNECTED - ignoring");
      break;

    default:
      addLogMessage("[DMR] RPTACK in unexpected state: " + String((int)dmrState));
      break;
    }
    return;
  }

  // --- MSTPONG: Keepalive response ---
  if (len >= 7 && memcmp(packet, "MSTPONG", 7) == 0)
  {
    // Keepalive acknowledged - no action needed
    return;
  }

  // --- MSTCL: Master closing connection ---
  if (len >= 5 && memcmp(packet, "MSTCL", 5) == 0)
  {
    addLogMessage("[DMR] Master closed connection (MSTCL)");
    publishMqtt(mqttDmrTaskTopic.c_str(), "{\"event\":\"master_closed\"}");
    dmrLoggedIn = false;
    dmrLoginStatus = "Disconnected by server";
    dmrState = DMR_STATE::DISCONNECTED;
    return;
  }

  // --- DMRD: Incoming DMR data from BrandMeister ---
  if (len >= 55 && memcmp(packet, "DMRD", 4) == 0)
  {
    // Forward raw DMRD packet to the remote node over ESP-NOW (sender mode).
    // The remote node runs the same firmware and processes it independently —
    // full callsign lookup, OLED, web UI, and modem TX all work without internet.
#if ESPNOW_SENDER
    if (espnowDmrEnabled) espnowSendDmrNetPacket(packet, (uint8_t)len);
#endif
    processDMRDPacket(packet, len);
    return;
  }
}

// ===== Modem health (diagnostics): what the modem itself reports =====
// The 250 ms keepalive GET_STATUS replies were read and dropped. Now they are logged when the modem's
// state, enabled modes or error flags change, and every Net->RF transmission ends with a summary: frames
// handed to the modem, whether the modem ever said it was transmitting, NAKs. Hunting "TX START in the
// log but nothing on the radio" after 30-40 min, which a mode switch (full modem reconfig) cures.
static bool     mdmStSeen = false;
static uint8_t  mdmModes = 0, mdmState = 0, mdmFlags = 0;
static uint32_t mdmTxFrames = 0, mdmTxNaks = 0, mdmTxStatus = 0;
static bool     mdmTxSawTx = false;
static uint8_t  mdmTxStateSeen = 0xFF, mdmTxSpaceMin = 0xFF;
// For the end of a network call (TX STOP only when the modem has played its queue out):
// every status reply counts, the DMR queue space of the last one, and the largest space seen
// (= the size of the empty queue).
static uint32_t mdmStatusCount = 0;
static uint8_t  mdmLastSpace = 0, mdmEmptySpace = 0;
// Played out, by a fresh status reply (the keepalive asks every 250 ms); from = mdmStatusCount at the end
static bool modemQueueDone(uint32_t from) {
  return mdmStatusCount - from >= 2 && (!(mdmFlags & 0x01) || (mdmEmptySpace && mdmLastSpace >= mdmEmptySpace));
}

static const char *mdmStateName(uint8_t s) {
  switch (s) { case 0: return "idle"; case 1: return "D-Star"; case 2: return "DMR"; case 3: return "YSF";
               case 4: return "P25"; case 5: return "NXDN"; case 6: return "POCSAG"; case 7: return "M17";
               default: return "other"; }
}

static void mdmStatusReply(const uint8_t *f, int len) {
  if (len < 6) return;
  uint8_t modes = f[3], state = f[4], flags = f[5];
  // idle <-> DMR is the normal mode hang now (5c): only the first status, other modes / states are logged
  bool normal = mdmStSeen && modes == mdmModes && (state == 0 || state == 2) && (mdmState == 0 || mdmState == 2);
  if (!normal && (!mdmStSeen || modes != mdmModes || state != mdmState)) {
    addLogMessage(String("[MODEM] Status: state ") + mdmStateName(state) + " (" + String(state) + "), modes 0x" +
                  String(modes, HEX) + (modes & 0x02 ? " (DMR on)" : " (DMR OFF)"));
  }
  uint8_t errBits = flags & 0x3E, oldErr = mdmStSeen ? (mdmFlags & 0x3E) : 0;
  if (errBits & ~oldErr) {
    String e;
    if (errBits & 0x02) e += " ADC-overflow";
    if (errBits & 0x04) e += " RX-overflow";
    if (errBits & 0x08) e += " TX-overflow";
    if (errBits & 0x10) e += " lockout";
    if (errBits & 0x20) e += " DAC-overflow";
    addLogMessage("[MODEM] Status flags:" + e);
  }
  mdmStSeen = true;
  mdmModes = modes;
  mdmState = state;
  mdmFlags = flags;
  mdmStatusCount++;
  if (len > 8) {
    mdmLastSpace = f[8];
    if (f[8] > mdmEmptySpace) mdmEmptySpace = f[8];
  }
  if (dmrTxActive) {
    mdmTxStatus++;
    if (flags & 0x01) mdmTxSawTx = true;
    mdmTxStateSeen = state;
    if (len > 8 && f[8] < mdmTxSpaceMin) mdmTxSpaceMin = f[8];
  }
}

static void mdmNak(const uint8_t *f, int len) {
  mdmTxNaks++;
  static unsigned long lastLog = 0;
  if (millis() - lastLog < 5000) return;          // one line per 5 s, the count is in the TX summary
  lastLog = millis();
  addLogMessage("[MODEM] NAK for command 0x" + String(len > 3 ? f[3] : 0, HEX) + ", reason " + String(len > 4 ? f[4] : 0));
}

// ===== DMR Modem: Send DMR START/STOP command =====
void writeDMRStart(bool tx)
{
  if (tx) {
    mdmTxFrames = mdmTxNaks = mdmTxStatus = 0;
    mdmTxSawTx = false;
    mdmTxStateSeen = mdmTxSpaceMin = 0xFF;
  }
  uint8_t buffer[4];
  buffer[0] = MMDVM_FRAME_START;
  buffer[1] = 4;
  buffer[2] = CMD_DMR_START;
  buffer[3] = tx ? 0x01 : 0x00;

  MMDVM_SERIAL.write(buffer, 4);
  MMDVM_SERIAL.flush();

  if (tx) {
    addLogMessage("[DMR] Modem TX START");
  } else {
    addLogMessage("[DMR] Modem TX STOP - " + String(mdmTxFrames) + " frames to the modem, modem said TX: " +
                  (mdmTxSawTx ? "yes" : "NO") + ", state " +
                  (mdmTxStateSeen == 0xFF ? String("?") : String(mdmStateName(mdmTxStateSeen))) +
                  ", min space " + (mdmTxSpaceMin == 0xFF ? String("?") : String(mdmTxSpaceMin)) +
                  ", " + String(mdmTxStatus) + " status replies" + (mdmTxNaks ? ", NAKs " + String(mdmTxNaks) : String("")));
  }
}

// When the last GET_STATUS went to the modem: the TX pacing poll and the keepalive in dmrTask both
// set it, so the keepalive only sends when nothing else asked in the last 250 ms.
static unsigned long dmrLastStatusSentMs = 0;

#if DMR_TX_FLOW_CONTROL
// Modem-paced Net->RF: ask GET_STATUS (E0 03 01) and return the free space of the DMR slot 2 TX queue
// (byte 8 of the MMDVM_HS protocol 1 status reply; in simplex this is dmrDMOTX.getSpace()), or -1 when
// the modem does not answer within 30 ms. Same approach as the factory 20260801 firmware of the
// commercial 1.9" TFT hotspot, which sounds clean on air.
static int dmrModemTxSpace()
{
  // Never throw input away: bytes waiting here can be the start of an RF frame. The caller only asks
  // when the receive parser is idle and nothing is pending, so this is just a safety net - on a duplex
  // repeater RX on the other slot can still start right after that check, while this poll is in flight.
  if (MMDVM_SERIAL.available()) return -2;
  const uint8_t req[3] = {MMDVM_FRAME_START, 3, CMD_GET_STATUS};
  MMDVM_SERIAL.write(req, 3);
  MMDVM_SERIAL.flush();
  dmrLastStatusSentMs = millis();
  uint8_t r[40];  // big enough for a full DMR data frame (3 header + 34 payload), not just a status reply
  int n = 0;
  unsigned long t0 = millis();
  while (millis() - t0 < 30)
  {
    if (!MMDVM_SERIAL.available()) { delayMicroseconds(200); continue; }
    uint8_t b = MMDVM_SERIAL.read();
    if (n == 0 && b != MMDVM_FRAME_START) continue;
    if (n < (int)sizeof(r)) r[n++] = b;
    if (n >= 3 && (r[1] < 3 || r[1] > sizeof(r))) { n = 0; continue; }
    if (n >= 3 && n >= r[1])
    {
      if (r[2] == CMD_GET_STATUS && r[1] >= 9) return r[8];
      if ((r[2] == CMD_DMR_DATA1 || r[2] == CMD_DMR_DATA2) && r[1] >= 3)
      {
        // A real RF frame interleaved with the status poll (duplex: RX on one slot while this
        // slot's TX pacing polls). Dispatch it exactly like the main receive loop would, then give
        // RF priority by abandoning the poll - the caller's 300ms fallback keeps TX paced either way.
        uint8_t slot = (r[2] == CMD_DMR_DATA1) ? 1 : 2;
        if (!modemPresent) {
          modemPresent = true;
          addLogMessage("[MODEM Task] Modem responding (frame seen) - clearing NO MODEM");
        }
        if (mmdvmDebug) logRfFrameForDebug(slot, &r[3], r[1] - 3);
        handleRfFrame(slot, &r[3], r[1] - 3);
        dmrRfRxActive = true;
        dmrRfRxLastFrameMs = millis();
        return -1;
      }
      n = 0;  // some other frame (ACK, etc): skip it and keep waiting for the status
    }
  }
  return -1;
}
#endif

/*
 * TASK: DMR Protocol Handler
 * Priority: High - Real-time digital voice protocol
 *
 * Handles:
 * - BrandMeister network login state machine
 * - Keepalive packets
 * - Incoming network DMR data
 * - Incoming modem DMR frames
 */
// ===== Multi-mode: DMR stands aside while another mode is active (src/mmdvm/MODES.md) =====
// Only one mode runs at a time. When the active mode is not DMR, this task closes its network
// session (RPTCL), stops any call, empties the TX queue and leaves the modem serial port to the
// mode core. When DMR becomes active again it logs in at once.
// The same pause is used while a server list downloads ("Pause DMR during list downloads" on the
// Server Lists page, system_dirgate.cpp): logout, download, login again.
volatile bool dmrParked = false;
volatile bool dmrPauseForLists = false;
static bool dmrResumeNow = false;
static bool dmrParkedForLists = false;

// Close the session on the master we are logged in on (dmrConnHost: still the old one after a settings change)
static void sendRptcl()
{
  uint32_t id = getDmrIdToSend();
  uint8_t pkt[9] = {'R', 'P', 'T', 'C', 'L', (uint8_t)(id >> 24), (uint8_t)(id >> 16), (uint8_t)(id >> 8), (uint8_t)id};
  dmrUdp.beginPacket(dmrConnHost.c_str(), dmrConnPort);
  dmrUdp.write(pkt, sizeof(pkt));
  dmrUdp.endPacket();
}

// The work behind dmrRequestReconnect(), in the DMR task
static void dmrReconnectStep(bool netOnly)
{
  endRfToNet("network settings changed");
  netRxActive = false;
  if (dmrTxActive) { writeDMRStart(false); dmrTxActive = false; }
  dmrTestTxActive = false;
  dmrRfRxActive = false;
  dmrTxHead = 0;
  dmrTxTail = 0;
  String from = dmrConnHost.length() ? dmrConnHost + ":" + String(dmrConnPort) : String("-");
  if (!dmrServerEspNow && dmrLoggedIn) sendRptcl();
  dmrLoggedIn = false;
  dmrBackup.settingsChanged();                     // start with the normal server
  // new frequency / power / colour code to the modem (C4FM > DMR: the mode core owns it and does that)
  bool ok = netOnly ? true : mmdvmModemReinit();
  addLogMessage("[DMR] Network settings saved: logged out of " + from + ", logging in on " + dmrServer + ":" +
                String(dmrPort) + (ok ? "" : " (modem config not sent: busy)"));
  dmrState = DMR_STATE::DISCONNECTED;
  dmrResumeNow = true;                             // log in now, not after the 30 s reconnect wait
}

// Full: DMR is the active mode. NetOnly: another mode owns the modem but the network login stays up
// (C4FM > DMR uses it, see mmdvmDmrNetworkWanted). Parked: nothing to do. From fernandofatech's CE fork.
enum DmrRun : uint8_t { DMR_RUN_FULL, DMR_RUN_NET_ONLY, DMR_RUN_PARKED };
static bool dmrStandby = false;                   // parked and logged out

static DmrRun dmrParkStep()
{
  bool listPause = dmrPauseForLists && !dmrServerEspNow;
  if (dmrLocal()) {                               // DMR > YSF / NXDN: the radio side, no network login
    if (dmrParked || !dmrStandby) {               // just switched here, or booted in that mode
      // Coming from a logged in DMR: close that session, so the master drops it at once instead of after its
      // timeout (and stops sending talkgroup traffic here). From fernandofatech's (PU2TQF) CE fork.
      if (!dmrServerEspNow && dmrLoggedIn) {
        sendRptcl();
        addLogMessage("[DMR] Network session closed (RPTCL): " + String(mmdvmModeName(mmdvmActiveMode)) + " is active");
      }
      dmrParked = false;
      dmrParkedForLists = false;
      dmrLoggedIn = false;
      dmrState = DMR_STATE::DISCONNECTED;
      bool nx = mmdvmActiveMode == MMDVM_MODE_DMR2NXDN;
      dmrLoginStatus = String(mmdvmModeName(mmdvmActiveMode)) + " (no DMR network)";
      addLogMessage(String("[DMR] Radio side of ") + mmdvmModeName(mmdvmActiveMode) + ": the network is the " +
                    (nx ? "NXDN" : "YSF") + " reflector");
    }
    dmrStandby = true;                            // logged out: a switch to DMR logs in again
    return DMR_RUN_FULL;
  }
  if (mmdvmActiveMode == MMDVM_MODE_DMR && !listPause) {
    if (dmrParked) {
      dmrParked = false;
      if (!dmrLoggedIn) {
        dmrResumeNow = true;
        dmrLoginStatus = "Connecting";
        addLogMessage(dmrParkedForLists ? "[DMR] List download done - logging in again" : "[DMR] Active mode again - logging in");
      } else {
        addLogMessage("[DMR] Active mode again (still logged in)");   // back from C4FM > DMR
      }
      dmrParkedForLists = false;
    }
    dmrStandby = false;
    return DMR_RUN_FULL;
  }
  bool keepNet = mmdvmDmrNetworkWanted() && !dmrServerEspNow && !listPause;
  if (!dmrParked) {
    endRfToNet("mode change");
    netRxActive = false;
    if (dmrTxActive) { writeDMRStart(false); dmrTxActive = false; }
    dmrTestTxActive = false;
    dmrRfRxActive = false;
    dmrTxHead = 0;
    dmrTxTail = 0;
    rfCallSrc[1] = rfCallSrc[2] = 0;
    dmrParked = true;
    if (keepNet) addLogMessage("[DMR] Modem handed to " + String(mmdvmModeName(mmdvmActiveMode)) +
                               ": the DMR network login stays up");
  }
  if (keepNet) {
    if (dmrStandby) {                             // e.g. YSF -> C4FM > DMR: log in again at once
      dmrStandby = false;
      dmrResumeNow = true;
      dmrLoginStatus = "Connecting";
    }
    return DMR_RUN_NET_ONLY;
  }
  if (!dmrStandby) {
    if (!dmrServerEspNow && dmrLoggedIn) {
      sendRptcl();
      addLogMessage(mmdvmActiveMode == MMDVM_MODE_DMR ? "[DMR] Network session closed (RPTCL): paused for a list download"
                                                     : "[DMR] Network session closed (RPTCL): another mode is active");
    }
    dmrLoggedIn = false;
    dmrState = DMR_STATE::DISCONNECTED;
    dmrLoginStatus = mmdvmActiveMode == MMDVM_MODE_DMR ? "Paused (list download)" : "Standby";
    dmrParkedForLists = mmdvmActiveMode == MMDVM_MODE_DMR;
    dmrStandby = true;
  }
  if (mmdvmActiveMode != MMDVM_MODE_DMR) dmrParkedForLists = false;   // the mode core owns the modem now
  // Paused for a list download, DMR still the active mode: keep the modem's 2 s watchdog fed so it
  // stays in DMR (see 5b. in the task loop); the status reply is read and dropped here.
  if (dmrParkedForLists && !pocsagTxInProgress && millis() - dmrLastStatusSentMs >= 250) {
    const uint8_t req[3] = {MMDVM_FRAME_START, 3, CMD_GET_STATUS};
    MMDVM_SERIAL.write(req, 3);
    dmrLastStatusSentMs = millis();
  }
  if (dmrParkedForLists) while (MMDVM_SERIAL.available()) MMDVM_SERIAL.read();
  while (dmrUdp.parsePacket() > 0) dmrUdp.clear();    // nothing from an old session piles up
  return DMR_RUN_PARKED;
}

void dmrTask(void *parameter)
{
  // Buffer for incoming modem serial frames
  uint8_t modemRxBuffer[512];
  int modemRxPtr = 0;
  addLogMessage("[DMR Task] Started - waiting for modem and network...");
  publishMqtt(mqttDmrTaskTopic.c_str(), "{\"event\":\"started\"}");

  // Wait for modem to be ready; keep waiting (instead of giving up for good) if the init is slow
  int modemWaitCount = 0;
  while (!mmdvmReady)
  {
    vTaskDelay(100 / portTICK_PERIOD_MS);
    if (++modemWaitCount == 100)
    {
      addLogMessage("[DMR Task] WARNING: modem not ready after 10 s, still waiting");
      publishMqtt(mqttDmrTaskTopic.c_str(), "{\"event\":\"error\",\"reason\":\"modem_not_ready\"}");
    }
  }

  addLogMessage("[DMR Task] Modem firmware: " + modemFirmwareVersion);

  if (dmrServerEspNow)
  {
    // ESP-NOW relay mode: BrandMeister is not used.
    // Frames arrive via the ESP-NOW receive queue and are processed by
    // handleDMRNetwork() → processDMRDPacket() on every loop iteration.
    // WiFi driver must be up for ESP-NOW (handled by initEspNow()), but we
    // do not need a routed internet connection.
    addLogMessage("[DMR Task] UniversalMesh mode — BrandMeister disabled, receiving DMR from the mesh");
    publishMqtt(mqttDmrTaskTopic.c_str(), "{\"event\":\"espnow_relay_ready\"}");
    dmrLoginStatus = "UniversalMesh";
  }
  else
  {
    // Wait for any network connection (WiFi OR Ethernet)
    while (WiFi.status() != WL_CONNECTED && !ethConnected)
    {
      vTaskDelay(1000 / portTICK_PERIOD_MS);
    }
    addLogMessage("[DMR Task] Network connected - starting DMR network login...");
    publishMqtt(mqttDmrTaskTopic.c_str(), "{\"event\":\"network_ready\"}");
  }

  while (true)
  {
    DmrRun run = dmrParkStep();
    if (run == DMR_RUN_PARKED) {
      // Another mode active: the mode core sends the new radio settings, the next DMR login reads the new
      // master anyway. Paused for a list download (DMR still active): keep it for after the pause.
      if (mmdvmActiveMode != MMDVM_MODE_DMR) dmrReconnectRequested = false;
      vTaskDelay(50 / portTICK_PERIOD_MS);
      continue;
    }
    bool netOnly = run == DMR_RUN_NET_ONLY;       // C4FM / NXDN > DMR owns the modem: network only here
    if (dmrReconnectRequested && !(netOnly && bridgeRfBusy())) {
      dmrReconnectRequested = false;
      dmrReconnectStep(netOnly);
    }
    unsigned long now = millis();

    // ===== 1. Handle incoming DMR network packets (UDP or ESP-NOW queue) =====
    handleDMRNetwork();
    if (netOnly) {                                // C4FM / NXDN > DMR: its bursts to the master (already paced)
      uint8_t bp[55];
      while (ysf2dmrToNetwork(bp) || nxdn2dmrToNetwork(bp)) {
        if (!dmrLoggedIn || dmrState != DMR_STATE::CONNECTED) continue;
        uint32_t rpt = getDmrIdToSend();
        bp[11] = rpt >> 24; bp[12] = rpt >> 16; bp[13] = rpt >> 8; bp[14] = rpt;
        dmrUdp.beginPacket(dmrConnHost.c_str(), dmrConnPort);
        dmrUdp.write(bp, sizeof(bp));
        dmrUdp.endPacket();
        dmrLastNetTxMs = millis();
      }
    }

    // ===== 2. Login timeout and retry logic (BrandMeister only) =====
    if (!dmrServerEspNow && !dmrLoggedIn && !dmrLocal())
    {
      if (dmrState == DMR_STATE::WAITING_LOGIN ||
          dmrState == DMR_STATE::WAITING_AUTH ||
          dmrState == DMR_STATE::WAITING_CONFIG)
      {
        // Check for login timeout
        if (now - lastLoginAttempt >= DMR_LOGIN_TIMEOUT)
        {
          if (loginAttempts < DMR_LOGIN_MAX_RETRIES)
          {
            loginAttempts++;
            addLogMessage("[DMR] Login timeout - retrying (" + String(loginAttempts) + "/" + String(DMR_LOGIN_MAX_RETRIES) + ")");
            dmrLoginStatus = "Retrying (" + String(loginAttempts) + "/" + String(DMR_LOGIN_MAX_RETRIES) + ")";
            publishMqtt(mqttDmrTaskTopic.c_str(),
                        ("{\"event\":\"login_retry\",\"attempt\":" + String(loginAttempts) +
                         ",\"max\":" + String(DMR_LOGIN_MAX_RETRIES) + "}").c_str());
            connectToDMRNetwork();
          }
          else
          {
            addLogMessage("[DMR] Login failed after " + String(DMR_LOGIN_MAX_RETRIES) + " attempts");
            publishMqtt(mqttDmrTaskTopic.c_str(), "{\"event\":\"login_failed\",\"reason\":\"max_retries\"}");
            dmrLoginStatus = "Login Failed";
            dmrState = DMR_STATE::DISCONNECTED;
            bool networkWorks = netHealthLoginRoundFailed();   // zombie Wi-Fi check (system_nethealth.h)
            if (!dmrXlxActive() && dmrBackup.noAnswer(dmrServer2.length() > 0, networkWorks))
              addLogMessage("[DMR] No answer from " + dmrConnHost + ", next: " + dmrServerInUse() +
                            (dmrOnBackup() ? " (backup server)" : ""));
          }
        }
      }
      else if (dmrState == DMR_STATE::DISCONNECTED)
      {
        // Auto-reconnect: immediate on first boot, 30s delay after a disconnect
        static unsigned long lastReconnectAttempt = 0;
        static bool firstConnect = true;
        if (firstConnect || dmrResumeNow || (now - lastReconnectAttempt >= 30000))
        {
          if (firstConnect)
            addLogMessage("[DMR] Connecting to BrandMeister...");
          else
            addLogMessage("[DMR] Auto-reconnecting to BrandMeister...");
          firstConnect = false;
          dmrResumeNow = false;
          publishMqtt(mqttDmrTaskTopic.c_str(), "{\"event\":\"reconnecting\"}");
          loginAttempts = 0;
          connectToDMRNetwork();
          lastReconnectAttempt = now;
        }
      }
    }

    // ===== 3. Keepalive (BrandMeister only) =====
    if (!dmrServerEspNow && dmrLoggedIn && dmrState == DMR_STATE::CONNECTED)
    {
      if (now - lastKeepalive >= DMR_KEEPALIVE_INTERVAL)
      {
        sendDMRKeepalive();
        lastKeepalive = now;
      }
      // The master answers every ping; silence means the connection is dead (master restarted without
      // MSTCL, network gone). Drop to DISCONNECTED: the reconnect logic above logs in again.
      // (signed: a packet handled earlier in this loop pass can be a few ms newer than `now`)
      if ((int32_t)(now - lastMasterRxMs) >= (int32_t)DMR_MASTER_TIMEOUT)
      {
        addLogMessage("[DMR] No answer from the master for " + String(DMR_MASTER_TIMEOUT / 1000) + " s - connection lost, reconnecting");
        publishMqtt(mqttDmrTaskTopic.c_str(), "{\"event\":\"connection_lost\",\"reason\":\"master_timeout\"}");
        dmrLoggedIn = false;
        dmrLoginStatus = "Connection lost";
        dmrState = DMR_STATE::DISCONNECTED;
        netHealthMasterLost();
      }
    }

    // ===== 4. TX / RX timeouts =====
    // RF RX: clear if no DMR data frame received from modem for 500ms (the busy flags belong to the
    // mode core while another mode owns the modem)
    if (!netOnly && dmrRfRxActive && (millis() - dmrRfRxLastFrameMs > 500))
    {
      dmrRfRxActive = false;
      // terminator lost: end the RF call and its network stream here
      if (rfCallSrc[1] != 0 || rfCallSrc[2] != 0) rfQualityReport();
      else rfQualityReset();                          // RF without a decoded call: start clean next time
      endRfToNet(rfDataOn ? "data, last block missing" : "no terminator");
      rfDataOn = false;
      rfDataLeft = 0;
      rfCallSrc[1] = rfCallSrc[2] = 0;
      rfEmbeddedLcReset();                            // late entry: start fresh next time
    }
    // Network call quiet without terminator: keep the transmitter up for a while (netStallCheck)
    if (!netOnly) netStallCheck();
    // Network layer: end session after 3s silence — stop modem TX here (once per call),
    // NOT on a per-frame timer. Calling writeDMRStart(false/true) mid-call resets the modem's
    // m_frameCount and causes a 1.2s startup silence every time. MMDVM_HS does NOT fill gaps by
    // itself: an empty TX buffer switches its transmitter off, hence the jitter handling above.
    // The TX STOP waits until the modem has played its queue out (below): a STOP while its queue is
    // still full (a backlog after "TX buffer full" drops) left the modem silent with that full queue,
    // and the next call stalled ("space 1, TX not started") until the stall reset 3 s later.
    // MMDVMHost never sends DMR START / STOP to a simplex modem: it keys up and drops by itself.
    static bool txStopPending = false;
    static unsigned long txStopSinceMs = 0;
    static uint32_t txStopStatusFrom = 0;
    if (txStopPending) {
      unsigned long waited = millis() - txStopSinceMs;
      if (!dmrTxActive || netRxActive || dmrTxTail != dmrTxHead) {
        txStopPending = false;                     // stopped elsewhere, or the next call goes on in this TX
      } else if (modemQueueDone(txStopStatusFrom) || waited > 5000) {
        txStopPending = false;
        if (waited > 5000) addLogMessage("[DMR] Modem queue not empty after 5 s (space " + String(mdmLastSpace) +
                                         " of " + String(mdmEmptySpace) + ") - TX STOP anyway");
        writeDMRStart(false);
        dmrTxActive = false;
      }
    }
    if (netRxActive && (millis() - netRxLastPktTime > NET_RX_IDLE_MS))
    {
      netRxActive = false;
      netVoiceOn = false;
      netDataOn = false;
      netDataLeft = 0;
      if (dmrTxActive && !netOnly) {
        txStopPending = true;
        txStopSinceMs = millis();
        txStopStatusFrom = mdmStatusCount;
      }
#if DMR_TX_FLOW_CONTROL
      // drop leftovers so a late frame of this call never leaks into the next one
      dmrTxHead = 0;
      dmrTxTail = 0;
#endif
      addLogMessage("[DMR] Net→RF ended: " + String(netRxSrcId) + "→" + String(netRxDstId) +
                    (netQBits ? ", " + String(100.0f * netQLost / netQFrames, 1) + "% packet loss, BER " +
                                String(100.0f * netQErrs / netQBits, 1) + "%" : String("")) +
                    (netStreamsSkippedFrames ? ", " + String(netStreamsSkippedFrames) + " frames of other callers skipped" : String("")));
      netStreamsSkippedFrames = 0;
      netQualityShow(netRxSrcId);
      String json = "{\"event\":\"ended\""
                    ",\"src\":" + String(netRxSrcId) +
                    ",\"dst\":" + String(netRxDstId) +
                    ",\"callsign\":\"" + jsonStr(netRxCallsign) + "\"}";
      publishMqtt(mqttDmrTaskTopic.c_str(), json.c_str());
    }

    // ===== 4a. Disconnect talkgroups (web button or dmrRequestUnlink()) =====
    if (dmrUnlinkRequested) {
      dmrUnlinkRequested = false;
      if (rfCallBusy() || rfNetActive || bridgeRfBusy()) {
        addLogMessage("[DMR] Unlink refused: your radio is transmitting");
      } else if (sendNetUnlink(2) && dmrLinkedTg[1]) {
        sendNetUnlink(1);
      }
    }
    if (!rfNetActive && !bridgeRfBusy()) netShortCallTick();   // the hotspot's own short calls (link / unlink)
    if (dmrLinkTgRequested) {
      uint32_t tg = dmrLinkTgRequested;
      dmrLinkTgRequested = 0;
      if (rfCallBusy() || rfNetActive || bridgeRfBusy()) addLogMessage("[DMR] Link refused: your radio is transmitting");
      else linkTalkgroup(tg);
    }

    // ===== 4a2. XLX: link the module after each login, and when another module was chosen =====
    if (dmrXlxActive() && dmrLoggedIn && dmrState == DMR_STATE::CONNECTED && !rfCallBusy() && !rfNetActive &&
        !shortCallActive && shortCallCount == 0) {
      if (xlxLinkDueMs && (long)(millis() - xlxLinkDueMs) >= 0) {
        xlxLinkDueMs = 0;
        xlxModuleChangeRequested = false;
        xlxLinkModule("after the login");
      } else if (xlxModuleChangeRequested && !xlxLinkDueMs) {
        xlxModuleChangeRequested = false;
        xlxLinkModule("module changed");
      }
    }

    // ===== 4b. DMR test transmission (requested from the web interface) =====
    if (dmrTestTxRequested) {
      dmrTestTxRequested = false;
      if (netOnly) addLogMessage(String("[DMR] Test transmission refused: the modem is in ") + mmdvmModeName(mmdvmActiveMode) + " mode");
      else startDmrTestTx();
    }
    dmrTextTick(!netOnly);
    if (netOnly) { vTaskDelay(10 / portTICK_PERIOD_MS); continue; }   // the modem belongs to the mode core

    // ===== 5. DMR TX to modem (skip if POCSAG owns modem) =====
    static unsigned long lastTxPaced = 0;
#if DMR_TX_FLOW_CONTROL
    // Modem-paced: every 10 ms ask the modem for its DMR queue space and send one frame only when it
    // has room for two. The modem plays out exactly one frame per 60 ms on its own clock, so its queue
    // stays full and absorbs Wi-Fi bursts. A fixed 55 ms timer on the ESP side drifts against the modem
    // clock and lets its queue run dry mid-call (choppy, robotic audio on the radio).
    // Fallback: no status reply for 300 ms -> one frame per 60 ms, so speech never stalls.
    static unsigned long lastStatusMs = 0, lastStatusReplyMs = 0, lastFallbackMs = 0;
    static int lastSpace = -1;   // last DMR queue space the modem reported (for the stall log)
    // RF has priority: no status poll while a radio call is in progress (dmrRfRxActive, rfCallBusy())
    // or while the receive parser holds part of a frame (modemRxPtr) or bytes are waiting. A DMR frame
    // takes ~38 ms at 9600 baud, longer than this 10 ms poll, so the poll waits for the parser to finish
    // instead of resetting it. The status reply is read only from an idle line.
    bool rfBusy = dmrRfRxActive || rfCallBusy() || modemRxPtr != 0 || MMDVM_SERIAL.available();
    if (dmrTxTail != dmrTxHead && !pocsagTxInProgress && !rfBusy && millis() - lastStatusMs >= 10)
    {
      lastStatusMs = millis();
      int space = dmrModemTxSpace();
      if (space >= 0) { lastStatusReplyMs = millis(); lastSpace = space; }
      bool fallback = space == -1 && millis() - lastStatusReplyMs > 300 && millis() - lastFallbackMs >= 60;
      if (space >= 2 || fallback)
      {
        if (fallback) lastFallbackMs = millis();
        DmrTxFrame &frame = dmrTxBuffer[dmrTxTail];
        if (frame.valid)
        {
          if (!dmrTxActive)
          {
            writeDMRStart(true);
            dmrTxActive = true;
          }
          sendMMDVMCommand(frame.cmd, frame.data, 34);
          mdmTxFrames++;
          frame.valid = false;
          lastTxPaced = millis();
        }
        dmrTxTail = (dmrTxTail + 1) % DMR_TX_BUFFER_SIZE;
      }
    }

    // Modem TX stall: still answering, still "transmitting", but its DMR queue stopped draining (the
    // radio hears a carrier without audio or name, until a mode switch). Healthy, it takes one frame
    // per 60 ms (~50 per 3 s) while frames wait here. Fewer than 15 in 3 s with frames waiting the
    // whole time = stalled: reset the radio chip like a mode switch (SET_CONFIG + SET_MODE) and drop
    // the backlog, which is seconds old by then. At most once per 10 s.
    // Not tied to dmrTxActive: the modem can also stall at the start of a call, answering every poll with
    // "no room" so not one frame (and no DMR START) ever goes out (seen 2026-12-13 on TG 204, 3 minutes
    // of dropped calls without a reset). A healthy modem with a full queue from the call before plays it
    // out in under 2 s and then takes frames again, well over 15 in the window.
    {
      static unsigned long winStartMs = 0, lastReinitMs = 0;
      static uint32_t winStartFrames = 0;
      static bool winQueueEmptied = true;
      static uint16_t reinitCount = 0;
      unsigned long nowSt = millis();
      bool waiting = dmrTxTail != dmrTxHead;
      bool watch = waiting && !pocsagTxInProgress && !rfBusy && nowSt - lastStatusReplyMs < 500;
      if (!watch || !waiting) winQueueEmptied = true;
      if (winQueueEmptied || nowSt - winStartMs >= 3000) {
        uint32_t sent = mdmTxFrames - winStartFrames;
        bool stalled = !winQueueEmptied && nowSt - winStartMs >= 3000 && sent < 15 &&
                       (lastReinitMs == 0 || nowSt - lastReinitMs >= 10000);
        if (stalled) {
          reinitCount++;
          addLogMessage("[MODEM] TX stalled - " + String(sent) + " frames taken in 3 s, " +
                        String((dmrTxHead - dmrTxTail + DMR_TX_BUFFER_SIZE) % DMR_TX_BUFFER_SIZE) +
                        " waiting, modem reports space " + String(lastSpace) +
                        (dmrTxActive ? "" : ", TX not started") +
                        " - resetting the modem (" + String(reinitCount) + " since boot)");
          dmrTxHead = 0;
          dmrTxTail = 0;
          for (int i = 0; i < DMR_TX_BUFFER_SIZE; i++) dmrTxBuffer[i].valid = false;
          bool ok = mmdvmModemReinit();
          lastReinitMs = millis();
          if (!ok) addLogMessage("[MODEM] Reset after the TX stall did not complete");
        }
        winStartMs = nowSt;
        winStartFrames = mdmTxFrames;
        winQueueEmptied = !watch;
      }
    }
#else
    if (dmrTxTail != dmrTxHead && !pocsagTxInProgress)
    {
      unsigned long nowPaced = millis();
      if (nowPaced - lastTxPaced >= 55) // ~55ms between frames = 34 bytes at 9600bps with some margin
      {
        DmrTxFrame &frame = dmrTxBuffer[dmrTxTail];
        if (frame.valid)
        {
          // Send DMR START once at beginning of transmission
          if (!dmrTxActive)
          {
            writeDMRStart(true);
            dmrTxActive = true;
          }
          sendMMDVMCommand(frame.cmd, frame.data, 34);
          mdmTxFrames++;
          frame.valid = false;
          dmrTxTail = (dmrTxTail + 1) % DMR_TX_BUFFER_SIZE;
          lastTxPaced = nowPaced;
        }
      }
    }
#endif
    // Test transmission or text: all frames handed to the modem → let it finish on air, then stop TX.
    // A STOP too early cuts off the end, and a radio drops a text that is not complete.
    static bool ownTxEnding = false;
    static uint32_t ownTxStatusFrom = 0;
    if (!dmrTestTxActive || dmrTxTail != dmrTxHead) ownTxEnding = false;
    else if (!ownTxEnding) { ownTxEnding = true; ownTxStatusFrom = mdmStatusCount; }
    else if (millis() - lastTxPaced > 5000 || (millis() - lastTxPaced > 500 && modemQueueDone(ownTxStatusFrom))) {
      ownTxEnding = false;
      dmrTestTxActive = false;
      if (dmrTxActive) {
        writeDMRStart(false);
        dmrTxActive = false;
      }
      addLogMessage("[DMR] Own transmission done");
    }

    // ===== 5b. Modem watchdog keepalive =====
    // MMDVM_HS drops from DMR to IDLE when it gets no GET_STATUS for 2 s (IO.cpp: m_watchdog, reset
    // only by getStatus). The pacing poll above runs only while network audio is queued, so during a
    // radio call longer than 2 s, and when idle, the modem fell out of DMR mid-call: DMR LED
    // flickering, frames lost until the next sync. MMDVMHost asks every 250 ms all the time; do the
    // same. Fire and forget: writing does not disturb bytes coming in, and the parser below drops the
    // status reply (it only handles DMR data). Not while POCSAG or the mode core owns the UART.
    if (!pocsagTxInProgress && millis() - dmrLastStatusSentMs >= 250)
    {
      const uint8_t req[3] = {MMDVM_FRAME_START, 3, CMD_GET_STATUS};
      MMDVM_SERIAL.write(req, 3);
      dmrLastStatusSentMs = millis();
    }

    // ===== 5c. Mode hang, as MMDVMHost: the modem goes to IDLE between calls =====
    // MMDVMHost puts the modem back in IDLE 3 s after a network call (NetModeHang) and 10 s after a
    // call from the radio (RFModeHang); the next call puts it in DMR again, and MMDVM_HS sets the
    // ADF7021 up again on every mode change. Kept in DMR for good, the radio chip went without a new
    // setup for the whole session: after 30-40 min of a busy talkgroup the modem still said "TX" but
    // the radio heard nothing, until a mode switch (a full setup) brought the voice back.
    // In IDLE the modem still listens for DMR (the only mode enabled) and switches to DMR by itself
    // on a call from the radio or on the first frame from the network (seen at boot).
    {
      static unsigned long lastIdleSentMs = 0, dmrSetSentMs = 0;
      unsigned long nowIdle = millis();
      bool quiet = !dmrTxActive && !dmrRfRxActive && !rfCallBusy() && !netRxActive && !dmrTestTxActive &&
                   dmrTxTail == dmrTxHead && !pocsagTxInProgress &&
                   (mmdvmActiveMode == MMDVM_MODE_DMR || dmrLocal());
      bool netHangOver = !netRxLastPktTime || nowIdle - netRxLastPktTime >= 3000;
      bool rfHangOver = !dmrRfRxLastFrameMs || nowIdle - dmrRfRxLastFrameMs >= 10000;
      if (quiet && netHangOver && rfHangOver && mdmStSeen && mdmState == 2 && nowIdle - lastIdleSentMs >= 30000) {
        uint8_t st = MODE_IDLE;
        sendMMDVMCommand(CMD_SET_MODE, &st, 1);
        lastIdleSentMs = nowIdle;                     // the status reply says when it is idle
      }
      // Backup: a network call is on the air but the modem stays IDLE -> ask for DMR (once per call)
      if (dmrTxActive && mdmStSeen && mdmState == 0 && mdmTxStatus >= 3 && nowIdle - lastTxPaced < 2000 &&
          nowIdle - dmrSetSentMs >= 2000 && !pocsagTxInProgress) {
        uint8_t st = MMDVM_MODE_DMR;
        sendMMDVMCommand(CMD_SET_MODE, &st, 1);
        dmrSetSentMs = nowIdle;
        addLogMessage("[MODEM] Still idle while transmitting - SET_MODE DMR");
      }
    }

    // ===== 6. Process incoming modem serial frames =====
    // Skip reading while POCSAG owns the UART — consuming bytes here would
    // steal the ACK responses that waitForModemAck() is expecting.
    if (pocsagTxInProgress) {
      // Don't wipe a frame that's mid-reception for an active RF call - only reset once RF is
      // actually idle, otherwise a DMR call keying up right as POCSAG grabs the UART loses its frame.
      if (!dmrRfRxActive && !rfCallBusy()) modemRxPtr = 0;
    } else {
      while (MMDVM_SERIAL.available())
      {
        uint8_t byte = MMDVM_SERIAL.read();
        if (modemRxPtr == 0 && byte != MMDVM_FRAME_START)
        {
          continue;
        }
        modemRxBuffer[modemRxPtr++] = byte;
        if (modemRxPtr >= 2)
        {
          uint8_t frameLength = modemRxBuffer[1];
          if (modemRxPtr >= frameLength && frameLength >= 3)
          {
            uint8_t cmd = modemRxBuffer[2];
            // Any valid framed response proves the modem is there, even if the init
            // handshake missed it (late power-up, slow UART settle). No need to redo
            // the config sequence - it's clearly already running with a good config.
            if (!modemPresent) {
              modemPresent = true;
              addLogMessage("[MODEM Task] Modem responding (frame seen) - clearing NO MODEM");
            }
            switch (cmd)
            {
              case CMD_DMR_DATA1:
              case CMD_DMR_DATA2:
              {
                uint8_t slot = (cmd == CMD_DMR_DATA1) ? 1 : 2;
                // normal log: only the "[DMR] RF start/end" lines from handleRfFrame (not every frame)
                if (mmdvmDebug) logRfFrameForDebug(slot, &modemRxBuffer[3], frameLength - 3);
                handleRfFrame(slot, &modemRxBuffer[3], frameLength - 3);
                dmrRfRxActive = true;
                dmrRfRxLastFrameMs = millis();
                break;
              }
              case CMD_GET_STATUS:                    // the 250 ms keepalive reply (diagnostics)
                mdmStatusReply(modemRxBuffer, frameLength);
                break;
              case CMD_NAK:
                mdmNak(modemRxBuffer, frameLength);
                break;
            }
            modemRxPtr = 0;
          }
        }
        if (modemRxPtr >= sizeof(modemRxBuffer))
          modemRxPtr = 0;
      }
    }

    vTaskDelay(10 / portTICK_PERIOD_MS);
  }

}

// ===== DMR User Info Lookup (callsign, name, location, etc.) =====
// Sequence: Cache -> SQLite -> RadioID.net API -> Cache

// Caller cache. With PSRAM it holds DMR_USER_CACHE_PSRAM callers (about 270 KB), so on a busy
// talkgroup every regular talker is looked up (SQLite / RadioID.net over HTTPS) only once per uptime.
// Plain char arrays, never Strings: short Strings live in internal RAM, which the WiFi driver and
// lwIP need. Without PSRAM: DMR_USER_CACHE_SIZE entries in internal RAM. When full, the caller
// that was heard longest ago makes room.
#ifndef DMR_USER_CACHE_PSRAM
#define DMR_USER_CACHE_PSRAM 2000
#endif
static const size_t DMR_USER_INFO_MAX = 128;
struct DmrUserCacheEntry {
    uint32_t lastUse;                  // millis() of the last hit / store
    char userInfo[DMR_USER_INFO_MAX];
};
static uint32_t *dmrUserCacheIds = nullptr;          // separate, so the search walks 4 bytes per entry
static DmrUserCacheEntry *dmrUserCache = nullptr;
static int dmrUserCacheCap = 0;

// Written by the lookup task (core 0), read by the DMR and P25 tasks (core 1): one lock.
static portMUX_TYPE dmrUserCacheMux = portMUX_INITIALIZER_UNLOCKED;
static SemaphoreHandle_t dmrUserCacheLock()
{
    static SemaphoreHandle_t m = nullptr;
    if (!m) {
        taskENTER_CRITICAL(&dmrUserCacheMux);
        if (!m) m = xSemaphoreCreateMutex();
        taskEXIT_CRITICAL(&dmrUserCacheMux);
    }
    return m;
}

static bool dmrUserCacheReady()        // caller holds the lock
{
    if (dmrUserCache) return true;
    static bool failed = false;
    if (failed) return false;
    int cap = DMR_USER_CACHE_PSRAM;
    bool inPsram = psramFound();
    if (inPsram) {
        dmrUserCacheIds = (uint32_t *)heap_caps_calloc(cap, sizeof(uint32_t), MALLOC_CAP_SPIRAM);
        dmrUserCache = (DmrUserCacheEntry *)heap_caps_calloc(cap, sizeof(DmrUserCacheEntry), MALLOC_CAP_SPIRAM);
    }
    if (!dmrUserCacheIds || !dmrUserCache) {
        free(dmrUserCacheIds); free(dmrUserCache);
        inPsram = false;
        cap = DMR_USER_CACHE_SIZE;
        dmrUserCacheIds = (uint32_t *)calloc(cap, sizeof(uint32_t));
        dmrUserCache = (DmrUserCacheEntry *)calloc(cap, sizeof(DmrUserCacheEntry));
    }
    if (!dmrUserCacheIds || !dmrUserCache) {
        free(dmrUserCacheIds); free(dmrUserCache);
        dmrUserCacheIds = nullptr; dmrUserCache = nullptr;
        failed = true;
        addLogMessage("[DMR-LOOKUP] No memory for the caller cache");
        return false;
    }
    dmrUserCacheCap = cap;
    addLogMessage("[DMR-LOOKUP] Caller cache: " + String(cap) + " callers in " + (inPsram ? "PSRAM" : "internal RAM"));
    return true;
}

static int dmrUserCacheFind(uint32_t dmrId)   // caller holds the lock
{
    for (int i = 0; i < dmrUserCacheCap; i++)
        if (dmrUserCacheIds[i] == dmrId) return i;
    return -1;
}

String getCachedDmrUserInfo(uint32_t dmrId) {
    String out;
    if (dmrId == 0) return out;
    if (xSemaphoreTake(dmrUserCacheLock(), pdMS_TO_TICKS(50)) != pdTRUE) return out;
    if (dmrUserCacheReady()) {
        int i = dmrUserCacheFind(dmrId);
        if (i >= 0) {
            dmrUserCache[i].lastUse = millis();
            out = dmrUserCache[i].userInfo;
        }
    }
    xSemaphoreGive(dmrUserCacheLock());
    return out;
}

void cacheDmrUserInfo(uint32_t dmrId, String userInfo) {
    if (dmrId == 0 || userInfo.length() == 0) return;
    if (xSemaphoreTake(dmrUserCacheLock(), pdMS_TO_TICKS(200)) != pdTRUE) return;
    if (dmrUserCacheReady()) {
        int i = dmrUserCacheFind(dmrId);
        if (i < 0) {                                  // a free slot, else the one heard longest ago
            uint32_t now = millis();
            uint32_t oldestAge = 0;
            i = 0;
            for (int j = 0; j < dmrUserCacheCap; j++) {
                if (dmrUserCacheIds[j] == 0) { i = j; break; }
                uint32_t age = now - dmrUserCache[j].lastUse;
                if (age > oldestAge) { oldestAge = age; i = j; }
            }
        }
        dmrUserCacheIds[i] = dmrId;
        dmrUserCache[i].lastUse = millis();
        strlcpy(dmrUserCache[i].userInfo, userInfo.c_str(), DMR_USER_INFO_MAX);
    }
    xSemaphoreGive(dmrUserCacheLock());
}

String lookupDmrUserInfo(uint32_t dmrId, String &source) {
    source = "not_found";
    if (dmrId == 0) return "";

    // Service IDs (Parrot, talkgroup/repeater numbers): personal DMR IDs have 7 digits, so
    // anything below 1000000 is never in the SQLite DB or at RadioID.net - no SD/internet lookup.
    if (dmrId < 1000000) {
      source = "service";
      if (dmrId == 9990) {
        // cached, so later calls find it without a lookup (the network path only queues a
        // lookup once per ID in a row)
        String parrot = "PARROT|BrandMeister Parrot|||";
        cacheDmrUserInfo(dmrId, parrot);
        return parrot;
      }
      return "";
    }

    addLogMessage("[DMR-LOOKUP] Lookup for DMR ID: " + String(dmrId));

    // Step 1: Check cache
    String cached = getCachedDmrUserInfo(dmrId);
    if (cached.length() > 0) {
      addLogMessage("[DMR-LOOKUP] Found in cache: " + cached);
      source = "cache";
      return cached;
    }

    // Step 2: Try local SQLite database (if enabled)
    String userInfo = "";
#if BOARD_HAS_SQLITE
    if (sdcardEnabled) {
        addLogMessage("[DMR-LOOKUP] Trying SQLite DB for DMR ID: " + String(dmrId));
        if (sdCardMounted && SD.exists(SDCARD_SQLITE_FILE)) {
            sqlite3 *db = NULL;
            String dbPath = "/sd" + String(SDCARD_SQLITE_FILE);
            int rc = sqlite3_open(dbPath.c_str(), &db);
            if (rc == SQLITE_OK) {
                // Use correct table (radioid), indexed field (RADIO_ID), and FIRST_NAME
                // The table radioid columns: RADIO_ID, CALLSIGN, FIRST_NAME, CITY, STATE, COUNTRY
                String sql = "SELECT CALLSIGN, FIRST_NAME, CITY, STATE, COUNTRY FROM radioid WHERE RADIO_ID = ? LIMIT 1;";
                #ifdef DEBUG_DMR_LOOKUP
                addLogMessage("[DMR-LOOKUP] SQLite query: " + sql);
                #endif
                sqlite3_stmt *stmt = nullptr;
                rc = sqlite3_prepare_v2(db, sql.c_str(), -1, &stmt, NULL);
                if (rc == SQLITE_OK) {
                    sqlite3_bind_int(stmt, 1, dmrId);
                    if (sqlite3_step(stmt) == SQLITE_ROW) {
                        String callsign = sqlite3_column_text(stmt, 0) ? String((const char*)sqlite3_column_text(stmt, 0)) : "";
                        String firstName = sqlite3_column_text(stmt, 1) ? String((const char*)sqlite3_column_text(stmt, 1)) : "";
                        String city = sqlite3_column_text(stmt, 2) ? String((const char*)sqlite3_column_text(stmt, 2)) : "";
                        String state = sqlite3_column_text(stmt, 3) ? String((const char*)sqlite3_column_text(stmt, 3)) : "";
                        String country = sqlite3_column_text(stmt, 4) ? String((const char*)sqlite3_column_text(stmt, 4)) : "";
                        addLogMessage("[DMR-LOOKUP] SQLite result: callsign=" + callsign + ", firstName=" + firstName + ", city=" + city + ", state=" + state + ", country=" + country);
                        if (callsign.length() > 0) {
                            userInfo = callsign;
                            if (firstName.length() > 0 || city.length() > 0 || state.length() > 0 || country.length() > 0) {
                                userInfo += "|" + firstName + "|" + city + "|" + state + "|" + country;
                            }
                            addLogMessage("[DMR-LOOKUP] Found in SQLite: " + userInfo);
                        }
                    } else {
                        addLogMessage("[DMR-LOOKUP] Not found in SQLite for DMR ID: " + String(dmrId));
                    }
                } else {
                    addLogMessage("[DMR-LOOKUP] SQLite prepare error for DMR ID: " + String(dmrId) + ", rc=" + String(rc));
                }
                sqlite3_finalize(stmt);
                sqlite3_close(db);
            } else {
                addLogMessage("[DMR-LOOKUP] SQLite open error for DMR ID: " + String(dmrId));
            }
        } else {
            addLogMessage("[DMR-LOOKUP] SQLite not available for DMR ID: " + String(dmrId));
        }
    }
#endif
    if (userInfo.length() > 0) {
      cacheDmrUserInfo(dmrId, userInfo);
      source = "database";
      return userInfo;
    }

    // Step 3: Fallback to RadioID.net API
    addLogMessage("[DMR-LOOKUP] Querying RadioID.net API for DMR ID: " + String(dmrId));
    // #define DMR_API_URL "https://radioid.net/api/dmr/user/?id="
    // #define DMR_API_TIMEOUT 3000
    if (WiFi.status() == WL_CONNECTED) {
      WiFiClientSecure secureClient;
      secureClient.setInsecure(); // Skip cert verification — radioid.net HTTPS
      HTTPClient http;
      http.begin(secureClient, dmrApiUrl + String(dmrId));
      http.setTimeout(dmrApiTimeout);
      int httpCode = http.GET();
      HEAP_MARK("after GET dmr id lookup #1");
      if (httpCode == 200) {
        String payload = http.getString();
        String callsign = "";
        String name = "";
        String city = "";
        String state = "";
        String country = "";
        int csIndex = payload.indexOf("\"callsign\":\"");
        if (csIndex > 0) {
          csIndex += 12;
          int endIndex = payload.indexOf("\"", csIndex);
          if (endIndex > csIndex) {
            callsign = payload.substring(csIndex, endIndex);
          }
        }
        int nameIndex = payload.indexOf("\"name\":\"");
        if (nameIndex > 0) {
          nameIndex += 8;
          int endIndex = payload.indexOf("\"", nameIndex);
          if (endIndex > nameIndex) {
            name = payload.substring(nameIndex, endIndex);
            if (name == "null" || name.length() == 0) {
              int fnameIndex = payload.indexOf("\"fname\":\"");
              if (fnameIndex > 0) {
                fnameIndex += 9;
                int fendIndex = payload.indexOf("\"", fnameIndex);
                if (fendIndex > fnameIndex) {
                  name = payload.substring(fnameIndex, fendIndex);
                }
              }
            }
          }
        }
        int cityIndex = payload.indexOf("\"city\":\"");
        if (cityIndex > 0) {
          cityIndex += 8;
          int endIndex = payload.indexOf("\"", cityIndex);
          if (endIndex > cityIndex) {
            city = payload.substring(cityIndex, endIndex);
            if (city == "null") city = "";
          }
        }
        int stateIndex = payload.indexOf("\"state\":\"");
        if (stateIndex > 0) {
          stateIndex += 9;
          int endIndex = payload.indexOf("\"", stateIndex);
          if (endIndex > stateIndex) {
            state = payload.substring(stateIndex, endIndex);
            if (state == "null") state = "";
          }
        }
        int countryIndex = payload.indexOf("\"country\":\"");
        if (countryIndex > 0) {
          countryIndex += 11;
          int endIndex = payload.indexOf("\"", countryIndex);
          if (endIndex > countryIndex) {
            country = payload.substring(countryIndex, endIndex);
            if (country == "null") country = "";
          }
        }
        if (callsign.length() > 0) {
          userInfo = callsign;
          if (name.length() > 0 || city.length() > 0 || state.length() > 0 || country.length() > 0) {
            userInfo += "|" + name + "|" + city + "|" + state + "|" + country;
          }
          userInfo = jsonUnescaped(userInfo);
          addLogMessage("[DMR-LOOKUP] Found in RadioID.net: " + userInfo);
        } else {
          addLogMessage("[DMR-LOOKUP] No result from RadioID.net for DMR ID: " + String(dmrId));
        }
      } else {
        addLogMessage("[DMR-LOOKUP] RadioID.net HTTP error: " + String(httpCode));
      }
      http.end();
    } else {
      addLogMessage("[DMR-LOOKUP] WiFi not connected, cannot query RadioID.net");
    }
    if (userInfo.length() > 0) {
      cacheDmrUserInfo(dmrId, userInfo);
      source = "online";
      return userInfo;
    }
    addLogMessage("[DMR-LOOKUP] No user info found for DMR ID: " + String(dmrId));
    return "";
}

// Usage example:
// String userInfo = lookupDmrUserInfo(dmrId);
// Format: "callsign|name|city|state|country"

// ===== Async DMR User Lookup Task =====
// Performs blocking SQLite / HTTP lookups off the DMR task so keepalives are not delayed.

static void parseDmrUserInfo(const String &userInfo,
                              String &callsign, String &name,
                              String &city, String &state, String &country) {
    callsign = name = city = state = country = "";
    int pipe1 = userInfo.indexOf('|');
    int pipe2 = (pipe1 >= 0) ? userInfo.indexOf('|', pipe1 + 1) : -1;
    int pipe3 = (pipe2 >= 0) ? userInfo.indexOf('|', pipe2 + 1) : -1;
    int pipe4 = (pipe3 >= 0) ? userInfo.indexOf('|', pipe3 + 1) : -1;
    if (pipe1 > 0) {
        callsign = userInfo.substring(0, pipe1);
        if (pipe2 > pipe1) name = userInfo.substring(pipe1 + 1, pipe2);
        else                name = userInfo.substring(pipe1 + 1);
        if (pipe3 > pipe2) city  = userInfo.substring(pipe2 + 1, pipe3);
        if (pipe4 > pipe3) state = userInfo.substring(pipe3 + 1, pipe4);
        if (pipe4 > 0)     country = userInfo.substring(pipe4 + 1);
    } else {
        callsign = userInfo;
    }
}

bool dmrQueueUserLookup(uint32_t dmrId) {   // P25 / NXDN (from fernandofatech's CE fork)
    if (dmrLookupQueue == nullptr || dmrId == 0) return false;
    return xQueueSend(dmrLookupQueue, &dmrId, 0) == pdTRUE;
}

void dmrLookupTask(void *parameter) {
    uint32_t dmrId;
    while (true) {
        if (xQueueReceive(dmrLookupQueue, &dmrId, portMAX_DELAY)) {
            String source;
            String userInfo = lookupDmrUserInfo(dmrId, source);
            String callsign, name, city, state, country;
            if (userInfo.length() > 0) {
                parseDmrUserInfo(userInfo, callsign, name, city, state, country);
                // Update OLED display with resolved info
                setDmrTxUserInfo(callsign, String(dmrId), name, city, state, country);
                // Update stored callsign for the "ended" event
                if (dmrId == netRxSrcId) {
                    netRxCallsign = callsign;
                }
            }
            // Always publish user_info for the active transmission so subscribers
            // know the lookup is complete. found:false means ID is not in any database.
            if (dmrId == netRxSrcId) {
                String json = "{\"event\":\"user_info\""
                              ",\"src\":" + String(dmrId) +
                              ",\"found\":" + (userInfo.length() > 0 ? "true" : "false") +
                              ",\"source\":\"" + source + "\"" +
                              ",\"callsign\":\"" + jsonStr(callsign) + "\"" +
                              ",\"name\":\"" + jsonStr(name) + "\"" +
                              ",\"city\":\"" + jsonStr(city) + "\"" +
                              ",\"state\":\"" + jsonStr(state) + "\"" +
                              ",\"country\":\"" + jsonStr(country) + "\"}";
                publishMqtt(mqttDmrTaskTopic.c_str(), json.c_str());
            }
        }
    }
}

// ===== Talker Alias (TA) from Embedded LC =====
// Written from the published standards, not from other implementations:
//   ETSI TS 102 361-1  Annex B  — EMB field FEC (QR 16,7,6) and the embedded LC
//                                 BPTC (Hamming(16,11,4) rows, column parity,
//                                 5-bit checksum, interleaving).
//   ETSI TS 102 361-2  7.1.1    — Talker Alias header / block FLCOs (4..7).
//
// Flow per voice frame: EMB → LCSS → collect 4 fragments of 32 bits →
// de-interleave into an 8×16 matrix → check/correct rows → check columns →
// verify checksum → 9 LC bytes → FLCO 4..7 → Talker Alias text.

// ---------------------------------------------------------------------------
// EMB: 16 bits = 7 data bits (CC[3:0], PI, LCSS[1:0]) protected by QR(16,7,6).
// QR(16,7,6) is the cyclic (15,7,5) code with generator
//   g(x) = x^8 + x^5 + x^4 + x^3 + 1
// plus one overall parity bit. We decode the 15-bit cyclic part, which corrects
// up to two bit errors. Correction patterns are generated at first use.
// ---------------------------------------------------------------------------
static constexpr uint32_t EMB_GENERATOR = 0x139U;  // x^8 + x^5 + x^4 + x^3 + 1

// Remainder of a 15-bit word divided by g(x) (polynomial long division in GF(2)).
static uint8_t embSyndrome(uint32_t word15) {
    for (int bit = 14; bit >= 8; --bit) {
        if (word15 & (1UL << bit))
            word15 ^= EMB_GENERATOR << (bit - 8);
    }
    return (uint8_t)(word15 & 0xFFU);
}

// syndrome → error pattern, for every error of weight 0, 1 or 2.
// Syndromes of heavier (uncorrectable) errors map to 0, i.e. no correction.
static uint16_t embErrorPattern[256];
static bool     embTableReady = false;

static void embBuildTable() {
    memset(embErrorPattern, 0, sizeof(embErrorPattern));
    for (int i = 0; i < 15; ++i) {
        uint16_t single = (uint16_t)(1U << i);
        embErrorPattern[embSyndrome(single)] = single;
        for (int j = i + 1; j < 15; ++j) {
            uint16_t pair = (uint16_t)(single | (1U << j));
            embErrorPattern[embSyndrome(pair)] = pair;
        }
    }
    embTableReady = true;
}

// Return the 2-bit LCSS from the EMB of a 33-byte DMR voice frame.
// EMB bits sit in the low nibble of bytes 13/14 (first half) and 18/19
// (second half), around the 32-bit embedded signalling fragment.
static uint8_t taGetLCSS(const uint8_t* f) {
    if (!embTableReady) embBuildTable();

    uint8_t hi = (uint8_t)(((f[13] & 0x0F) << 4) | (f[14] >> 4));
    uint8_t lo = (uint8_t)(((f[18] & 0x0F) << 4) | (f[19] >> 4));

    // 15-bit cyclic codeword: 7 data bits followed by 8 check bits
    // (the 16th bit, overall parity, is not needed for correction).
    uint32_t word15 = ((uint32_t)hi << 7) | (lo >> 1);
    word15 ^= embErrorPattern[embSyndrome(word15)];

    // Data bits, MSB first: CC3 CC2 CC1 CC0 PI LCSS1 LCSS0
    uint8_t data7 = (uint8_t)(word15 >> 8);
    return data7 & 0x03U;
}

// ---------------------------------------------------------------------------
// Embedded LC fragments. LCSS (ETSI TS 102 361-1 9.3.3):
//   0 = single fragment, 1 = first, 3 = continuation, 2 = last.
// A full embedded LC is four fragments: first, continuation, continuation, last.
// ---------------------------------------------------------------------------
// One collector per source: network frames (Talker Alias) and RF frames (late entry).
struct EmbLcCollector {
    bool    raw[128];     // fragments in received (interleaved) order
    uint8_t fragments;    // fragments collected so far (0 = waiting for "first")
};
static EmbLcCollector netEmb = {};
static EmbLcCollector rfEmb[3] = {};  // per slot (index 1, 2)

static uint8_t  taBuf[28]      = {};  // TA payload: 4 blocks × 7 bytes
static bool     taHaveBlock[4] = {};  // which TA blocks (header, 1, 2, 3) we have

static void taReset() {
    netEmb.fragments = 0;
    memset(netEmb.raw,  0, sizeof(netEmb.raw));
    memset(taBuf,       0, sizeof(taBuf));
    memset(taHaveBlock, 0, sizeof(taHaveBlock));
}

// The 32 embedded-signalling bits of a voice burst: low nibble of byte 14,
// bytes 15..17, high nibble of byte 18.
static void taCopyFragment(EmbLcCollector &c, const uint8_t* f, uint8_t slot) {
    uint64_t bits = ((uint64_t)(f[14] & 0x0F) << 28) |
                    ((uint64_t)f[15] << 20) |
                    ((uint64_t)f[16] << 12) |
                    ((uint64_t)f[17] << 4)  |
                    ((uint64_t)f[18] >> 4);
    bool* dst = &c.raw[slot * 32];
    for (int i = 0; i < 32; ++i)
        dst[i] = (bits >> (31 - i)) & 1U;
}

// ---------------------------------------------------------------------------
// Hamming(16,11,4) as used in the embedded-LC BPTC. Check bit k is the XOR of
// the data bits listed in its mask (bit n of a mask = data bit n, MSB-first
// numbering d0..d10 as transmitted).
// ---------------------------------------------------------------------------
static const uint16_t HAMMING_16_11_CHECKS[5] = {
    (1<<0)|(1<<1)|(1<<2)|(1<<3)|(1<<5)|(1<<7)|(1<<8),
    (1<<1)|(1<<2)|(1<<3)|(1<<4)|(1<<6)|(1<<8)|(1<<9),
    (1<<2)|(1<<3)|(1<<4)|(1<<5)|(1<<7)|(1<<9)|(1<<10),
    (1<<0)|(1<<1)|(1<<2)|(1<<4)|(1<<6)|(1<<7)|(1<<10),
    (1<<0)|(1<<2)|(1<<5)|(1<<6)|(1<<8)|(1<<9)|(1<<10),
};

// Syndrome produced by a single error in column `col` (0..15).
static uint8_t hammingColumnSyndrome(int col) {
    if (col >= 11) return (uint8_t)(1U << (col - 11));  // a check bit itself
    uint8_t s = 0;
    for (int k = 0; k < 5; ++k)
        if (HAMMING_16_11_CHECKS[k] & (1U << col)) s |= (uint8_t)(1U << k);
    return s;
}

// Check one 16-bit row in place; fixes a single error.
// Returns false if the row has an uncorrectable error.
static bool hammingFixRow(bool* row) {
    uint16_t dataMask = 0;
    for (int n = 0; n < 11; ++n)
        if (row[n]) dataMask |= (uint16_t)(1U << n);

    uint8_t syndrome = 0;
    for (int k = 0; k < 5; ++k) {
        bool expected = __builtin_parity(dataMask & HAMMING_16_11_CHECKS[k]);
        if (expected != row[11 + k]) syndrome |= (uint8_t)(1U << k);
    }
    if (syndrome == 0) return true;

    for (int col = 0; col < 16; ++col) {
        if (hammingColumnSyndrome(col) == syndrome) {
            row[col] = !row[col];
            return true;
        }
    }
    return false;
}

// ---------------------------------------------------------------------------
// Embedded LC BPTC (ETSI TS 102 361-1 B.2.1): 8 rows × 16 columns.
//   rows 0..6 : 11 information bits + 5 Hamming check bits
//   row  7    : column parity
//   rows 2..6, column 10 : the 5-bit checksum (MSB in row 2)
// So rows 0..1 carry 11 LC bits and rows 2..6 carry 10 LC bits = 72 bits.
// Bits are transmitted column-wise: received bit i is matrix bit (16·i mod 127),
// except the last bit, which is matrix bit 127.
// Returns the FLCO (6 bits) or 0xFF on any error.
// ---------------------------------------------------------------------------
static uint8_t taDecodeLC(const EmbLcCollector &c, uint8_t lcOut[9]) {
    bool m[128];
    for (uint32_t i = 0; i < 127; ++i)
        m[(i * 16U) % 127U] = c.raw[i];
    m[127] = c.raw[127];

    for (int r = 0; r < 7; ++r) {
        if (!hammingFixRow(&m[r * 16]))
            return 0xFF;
    }

    for (int c = 0; c < 16; ++c) {
        bool parity = false;
        for (int r = 0; r < 8; ++r) parity ^= m[r * 16 + c];
        if (parity) return 0xFF;
    }

    // Collect the 72 LC bits row by row, MSB first, into 9 bytes.
    memset(lcOut, 0, 9);
    int out = 0;
    for (int r = 0; r < 7; ++r) {
        int width = (r < 2) ? 11 : 10;
        for (int c = 0; c < width; ++c, ++out) {
            if (m[r * 16 + c])
                lcOut[out >> 3] |= (uint8_t)(0x80U >> (out & 7));
        }
    }

    uint8_t checksum = 0;
    for (int r = 2; r < 7; ++r)
        checksum = (uint8_t)((checksum << 1) | (m[r * 16 + 10] ? 1 : 0));

    // 5-bit checksum: sum of the nine LC bytes modulo 31.
    uint32_t sum = 0;
    for (int i = 0; i < 9; ++i) sum += lcOut[i];
    if ((sum % 31U) != checksum) return 0xFF;

    return lcOut[0] & 0x3F;
}

// Store one embedded-signalling fragment. When the fourth ("last") fragment
// arrives, decode the LC and return its FLCO; otherwise return 0xFF.
static uint8_t taAccumulate(EmbLcCollector &c, const uint8_t* frame33, uint8_t lcss, uint8_t lcOut[9]) {
    if (lcss == 1) {                          // first fragment: (re)start
        taCopyFragment(c, frame33, 0);
        c.fragments = 1;
        return 0xFF;
    }
    if (c.fragments == 0) return 0xFF;        // not inside an LC

    if (lcss == 3 && c.fragments < 3) {       // continuation
        taCopyFragment(c, frame33, c.fragments);
        c.fragments++;
        return 0xFF;
    }
    if (lcss == 2 && c.fragments == 3) {      // last fragment
        taCopyFragment(c, frame33, 3);
        c.fragments = 0;
        return taDecodeLC(c, lcOut);
    }
    return 0xFF;
}

static void rfEmbeddedLcReset() {
    rfEmb[1].fragments = rfEmb[2].fragments = 0;
}

// RF late entry: feed one voice frame B-F of `slot`; returns true with the caller and destination
// when a complete voice embedded LC (FLCO 0 group / 3 private) passed its checks.
static bool rfEmbeddedLc(uint8_t slot, const uint8_t* frame33, uint32_t &src, uint32_t &dst, bool &group) {
    uint8_t lc[9] = {};
    uint8_t flco = taAccumulate(rfEmb[slot], frame33, taGetLCSS(frame33), lc);
    if (flco != 0 && flco != 3) return false;
    dst   = ((uint32_t)lc[3] << 16) | ((uint32_t)lc[4] << 8) | lc[5];
    src   = ((uint32_t)lc[6] << 16) | ((uint32_t)lc[7] << 8) | lc[8];
    group = (flco == 0);
    return src != 0;
}

// ---------------------------------------------------------------------------
// Talker Alias text (ETSI TS 102 361-2 7.2.18). The first byte of the header
// block holds format (bits 7-6) and length in characters (bits 5-1); text
// starts right after it — in 7-bit mode it starts at the last bit of byte 0.
// Formats: 0 = 7-bit, 1 = ISO-8859-1, 2 = UTF-8, 3 = UTF-16BE.
// ---------------------------------------------------------------------------
static bool taBit(uint32_t index) {           // bit `index` of taBuf, MSB first
    return (taBuf[index >> 3] >> (7 - (index & 7))) & 1U;
}

static String taDecodeText() {
    uint8_t format = (taBuf[0] >> 6) & 0x03;
    uint8_t length = (taBuf[0] >> 1) & 0x1F;
    if (length == 0 || length > 27) return "";

    String text;
    if (format == 0) {
        // Character k occupies bits 7k .. 7k+6; character 0 is the header.
        for (uint32_t k = 1; k <= length; ++k) {
            uint8_t ch = 0;
            for (uint32_t b = 0; b < 7; ++b)
                ch = (uint8_t)((ch << 1) | (taBit(7 * k + b) ? 1 : 0));
            if (ch >= 0x20) text += (char)ch;
        }
    } else if (format == 1 || format == 2) {
        for (uint32_t i = 1; i <= length && i < sizeof(taBuf); ++i) {
            if (taBuf[i] == 0) break;
            if (taBuf[i] < 0x20 || taBuf[i] == 0x7F) continue;   // control chars / padding (CR etc.)
            text += (char)taBuf[i];
        }
    } else {
        // UTF-16BE: keep Latin-1 code units, replace anything else with '?'.
        for (uint32_t k = 0; k < length && 2 * k + 2 < sizeof(taBuf); ++k) {
            uint8_t hi = taBuf[2 * k + 1], lo = taBuf[2 * k + 2];
            if (hi == 0 && (lo < 0x20 || lo == 0x7F)) continue;   // control chars / padding
            text += (hi == 0) ? (char)lo : '?';
        }
    }
    text.trim();
    return text;
}

// Main TA extraction entry point. Call once per incoming DMRD voice frame.
// frame33: 33-byte voice frame (packet[20..52]).
// isNewTx: true for the first frame of a new transmission (resets state).
// Returns TA text when newly decoded, empty string while accumulating or on error.
static String tryExtractTA(const uint8_t* frame33, bool isNewTx) {
    if (isNewTx) { taReset(); netCallerTaSeen = false; }

    uint8_t lcss = taGetLCSS(frame33);
    uint8_t lcBytes[9] = {};
    uint8_t flco = taAccumulate(netEmb, frame33, lcss, lcBytes);
    if (flco == 0xFF) return "";

    // FLCO 4 = TA header, 5/6/7 = TA blocks 1..3
    if (flco < 4 || flco > 7) return "";
    netCallerTaSeen = true;                    // the caller has their own: ours stops (talkerAliasRewrite)

    uint32_t block = flco - 4;
    if (!taHaveBlock[block]) {
        // LC bytes 2..8 are the TA payload (byte 0 = FLCO, byte 1 = FID)
        memcpy(taBuf + block * 7, lcBytes + 2, 7);
        taHaveBlock[block] = true;
    }

    // The header block tells us the format and length
    if (!taHaveBlock[0]) return "";

    return taDecodeText();
}

void initDmrLookupTask() {
    dmrLookupQueue = xQueueCreate(4, sizeof(uint32_t));
    BaseType_t result = xTaskCreatePinnedToCore(
        dmrLookupTask,
        "DMR Database",
        8192,
        NULL,
        1,    // low priority — blocking is fine here
        NULL,
        0     // core 0 — network I/O
    );
    if (result != pdPASS)
        log_e("[DMR Lookup] Task creation FAILED! Free heap: %u", ESP.getFreeHeap());
}
