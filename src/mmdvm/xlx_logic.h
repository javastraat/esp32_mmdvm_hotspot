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
 * xlx_logic.h - XLX reflectors over DMR: the pure part (no Arduino)
 *
 * Idea and this file from fernandofatech's Community Edition fork
 * (github.com/fernandofatech/esp32-mmdvm-hotspot-ce), used with credit.
 *
 * How an XLX reflector (xlxd by LX3JL, src/cdmrmmdvmprotocol.cpp, src/main.h) takes a hotspot:
 *   - MMDVM Homebrew login on UDP 62030 (RPTL, RPTK, RPTC). The password is not checked: any text works,
 *     "passw0rd" is the usual one (DMRGateway.ini). The config and the options (RPTO) are only acknowledged,
 *     so there is no "startup module" in them.
 *   - Its acknowledgements after the login are a bare "RPTACK" (6 bytes, no ID).
 *   - Only TS2 is used. A voice header to 4001..4026 links module A..Z (group or private call, the
 *     destination is all that counts), 4000 unlinks. A link while a module is linked is ignored, so
 *     another module needs 4000 first. DMRGateway sends these as private calls (writeXLXLink).
 *   - The module is kept per connection: after a new login the hotspot has to link it again.
 *   - The reflector sends its audio as a group call to TG 9 on TS2. Pi-Star / DMRGateway give it to the
 *     radio as TG 6 ([XLX Network] TG=6), so does this hotspot; any group call from the radio on TS2 goes to
 *     the linked module.
 *
 * Reflector list: pistar.uk XLXHosts.txt ("950;1.2.3.4;4004": number, address, startup module),
 * names/countries merged in from the XLX registry's reflector list (XML, best-effort).
 */
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

static const uint16_t XLX_PORT = 62030;
static const char *const XLX_PASSWORD = "passw0rd";
static const uint32_t XLX_UNLINK_TG = 4000;
static const uint32_t XLX_NET_TG = 9;       // reflector audio arrives as TG 9 on TS2
static const uint32_t XLX_RF_TG = 6;        // and goes to the radio as TG 6 (DMRGateway convention)
static const uint8_t XLX_SLOT = 2;

struct XlxReflector {
  char num[4];          // "950", "00A"
  char host[16];        // IPv4 address
  char module;          // startup module from the host list ('A'..'Z'), 0 = not known
  char country[27];     // name / country from the registry, "" = not known (best-effort, see system_xlxdir)
};                      // 48 bytes

// ---- modules ---------------------------------------------------------------------------------------
inline uint32_t xlxModuleTg(char m) {
  m = (char)toupper((unsigned char)m);
  return (m >= 'A' && m <= 'Z') ? 4001 + (uint32_t)(m - 'A') : 0;
}
inline char xlxTgModule(uint32_t tg) { return (tg >= 4001 && tg <= 4026) ? (char)('A' + (tg - 4001)) : 0; }

// "D", "d", "4004" -> 'D'; 0 when it is none of these
inline char xlxParseModule(const char *s) {
  if (!s) return 0;
  while (*s == ' ' || *s == '\t') s++;
  size_t n = strlen(s);
  while (n && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r' || s[n - 1] == '\n')) n--;
  if (n == 1) { char m = (char)toupper((unsigned char)s[0]); return (m >= 'A' && m <= 'Z') ? m : 0; }
  if (n == 4) {
    for (size_t i = 0; i < 4; i++) if (!isdigit((unsigned char)s[i])) return 0;
    return xlxTgModule((uint32_t)atoi(s));
  }
  return 0;
}

// ---- reflector numbers -----------------------------------------------------------------------------
// "950", "xlx950", "XLX 950", "95" (-> "095"), "00a" -> "00A". Three letters or digits, or 1-3 digits.
inline bool xlxNormaliseNumber(const char *in, char out[4]) {
  if (!in) return false;
  while (*in == ' ' || *in == '\t') in++;
  if ((in[0] == 'X' || in[0] == 'x') && (in[1] == 'L' || in[1] == 'l') && (in[2] == 'X' || in[2] == 'x')) in += 3;
  while (*in == ' ' || *in == '\t') in++;
  char t[4];
  int n = 0;
  bool digits = true;
  for (; *in && *in != ' ' && *in != '\t' && *in != '\r' && *in != '\n'; in++) {
    if (n == 3 || !isalnum((unsigned char)*in)) return false;
    if (!isdigit((unsigned char)*in)) digits = false;
    t[n++] = (char)toupper((unsigned char)*in);
  }
  while (*in == ' ' || *in == '\t' || *in == '\r' || *in == '\n') in++;
  if (*in || n == 0 || (n < 3 && !digits)) return false;
  int pad = 3 - n;
  for (int i = 0; i < 3; i++) out[i] = i < pad ? '0' : t[i - pad];
  out[3] = 0;
  return true;
}

inline bool xlxValidIpv4(const char *s) {
  int parts = 0, digits = 0, val = 0;
  for (; ; s++) {
    if (*s >= '0' && *s <= '9') {
      if (++digits > 3) return false;
      val = val * 10 + (*s - '0');
      if (val > 255) return false;
    } else if (*s == '.' || *s == 0) {
      if (!digits) return false;
      parts++;
      digits = 0; val = 0;
      if (!*s) break;
      if (parts > 3) return false;
    } else {
      return false;
    }
  }
  return parts == 4;
}

// ---- host file ------------------------------------------------------------------------------------
// One line of XLXHosts.txt ("950;44.1.2.3;4004": number, address, startup module).
inline bool xlxParseHostLine(const char *line, XlxReflector &r) {
  if (!line) return false;
  while (*line == ' ' || *line == '\t') line++;
  if (!*line || *line == '#') return false;
  char f[3][24];
  int nf = 0;
  const char *p = line;
  while (nf < 3) {
    int k = 0;
    while (*p && *p != '\r' && *p != '\n' && *p != ';') {
      if (k < 23) f[nf][k++] = *p;
      p++;
    }
    f[nf][k] = 0;
    nf++;
    if (*p != ';') break;
    p++;
  }
  if (nf < 2) return false;
  memset(&r, 0, sizeof(r));
  if (!xlxNormaliseNumber(f[0], r.num)) return false;
  char *h = f[1];
  while (*h == ' ') h++;
  size_t hl = strlen(h);
  while (hl && h[hl - 1] == ' ') h[--hl] = 0;
  if (!xlxValidIpv4(h)) return false;
  memcpy(r.host, h, hl + 1);
  r.module = nf >= 3 ? xlxParseModule(f[2]) : 0;
  return true;
}

// ---- registry XML (GetReflectorList) -----------------------------------------------------------------
// One tag per line: <reflector>, <name>XLX950</name>, <lastip>..</lastip>, <country>..</country>, </reflector>.
struct XlxXmlState {
  XlxReflector cur;
  bool open = false;
};

// Text between <tag> and </tag> on this line, XML entities decoded, cut at a UTF-8 boundary
inline bool xlxXmlTag(const char *line, const char *tag, char *out, size_t outSize) {
  char open[24];
  size_t tl = strlen(tag);
  if (tl + 3 > sizeof(open)) return false;
  open[0] = '<';
  memcpy(open + 1, tag, tl);
  open[tl + 1] = '>';
  open[tl + 2] = 0;
  const char *a = strstr(line, open);
  if (!a) return false;
  a += tl + 2;
  while (*a == ' ' || *a == '\t') a++;
  const char *e = strstr(a, "</");
  if (!e) e = a + strlen(a);
  size_t n = 0;
  while (a < e && n + 1 < outSize) {
    char c = *a;
    size_t adv = 1;
    if (c == '&') {
      static const char *const ent[] = {"&amp;", "&lt;", "&gt;", "&quot;", "&apos;", "&#39;"};
      static const char rep[] = {'&', '<', '>', '"', '\'', '\''};
      for (int i = 0; i < 6; i++) {
        size_t el = strlen(ent[i]);
        if (!strncmp(a, ent[i], el)) { c = rep[i]; adv = el; break; }
      }
    }
    if ((unsigned char)c >= 0x20) out[n++] = c;
    a += adv;
  }
  // a multi-byte character cut in the middle: drop its bytes
  size_t k = n;
  while (k && ((unsigned char)out[k - 1] & 0xC0) == 0x80) k--;
  if (k && (unsigned char)out[k - 1] >= 0xC0) {
    unsigned char lead = (unsigned char)out[k - 1];
    size_t need = lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : 2;
    if (n - (k - 1) < need) n = k - 1;
  }
  while (n && out[n - 1] == ' ') n--;
  out[n] = 0;
  return true;
}

// Feed one line; true when a reflector with a number and an address was completed (in r)
inline bool xlxXmlFeed(XlxXmlState &st, const char *line, XlxReflector &r) {
  if (!line) return false;
  if (strstr(line, "<reflector>")) { memset(&st.cur, 0, sizeof(st.cur)); st.open = true; }
  if (!st.open) return false;
  char buf[64];
  if (xlxXmlTag(line, "name", buf, sizeof(buf))) {
    if (!xlxNormaliseNumber(buf, st.cur.num)) st.cur.num[0] = 0;
  }
  if (xlxXmlTag(line, "lastip", buf, sizeof(buf)) && xlxValidIpv4(buf)) strncpy(st.cur.host, buf, sizeof(st.cur.host) - 1);
  if (xlxXmlTag(line, "country", st.cur.country, sizeof(st.cur.country))) {}
  if (strstr(line, "</reflector>")) {
    st.open = false;
    if (st.cur.num[0] && st.cur.host[0]) { r = st.cur; return true; }
  }
  return false;
}

// ---- the list: sorted by number --------------------------------------------------------------------
inline int xlxCmp(const void *a, const void *b) {
  return strcmp(((const XlxReflector *)a)->num, ((const XlxReflector *)b)->num);
}

// Sorts and drops repeated numbers. Returns the new count.
inline int xlxSortUnique(XlxReflector *e, int count) {
  if (count <= 0) return 0;
  qsort(e, count, sizeof(XlxReflector), xlxCmp);
  int w = 0;
  for (int i = 0; i < count; i++)
    if (!w || strcmp(e[w - 1].num, e[i].num)) e[w++] = e[i];
  return w;
}

inline int xlxFindIndex(const XlxReflector *e, int count, const char *num) {
  int lo = 0, hi = count - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    int c = strcmp(e[mid].num, num);
    if (!c) return mid;
    if (c < 0) lo = mid + 1; else hi = mid - 1;
  }
  return -1;
}

// Registry entry into a sorted list: the country fills in an entry of the same number; an unknown
// number is appended (when there is room), so the list must be sorted again when appended > 0.
// Returns 1 when appended, 0 otherwise.
inline int xlxMergeInfo(XlxReflector *e, int sortedCount, int &count, int cap, const XlxReflector &info) {
  int i = xlxFindIndex(e, sortedCount, info.num);
  if (i >= 0) {
    if (!e[i].country[0]) memcpy(e[i].country, info.country, sizeof(e[i].country));
    return 0;
  }
  if (count >= cap) return 0;
  e[count++] = info;
  return 1;
}

// Text shown for a module link state: "XLX950 D", "XLX950" (no module)
inline void xlxLabel(const char *num, char module, char *out, size_t size) {
  if (!size) return;
  if (module >= 'A' && module <= 'Z') snprintf(out, size, "XLX%s %c", num, module);
  else snprintf(out, size, "XLX%s", num);
}

// Private calls (TS2) that take the reflector from module `linked` (0 = none) to `wanted` (0 = unlink):
// xlxd ignores a link while a module is linked, so another module needs 4000 first. Returns the count.
inline int xlxModuleCalls(char linked, char wanted, uint32_t out[2]) {
  uint32_t want = xlxModuleTg(wanted), have = xlxModuleTg(linked);
  if (want && want == have) return 0;
  int n = 0;
  if (have) out[n++] = XLX_UNLINK_TG;
  if (want) out[n++] = want;
  return n;
}
