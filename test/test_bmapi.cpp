/*
 * ESP32 MMDVM Hotspot
 * Copyright (c) 2025-2026 PD2EMC and PD8JO
 *
 * Amateur Radio Non-Commercial License: free for licensed radio amateurs,
 * no commercial use without the written consent of the authors.
 * See LICENSE in the project root:
 * https://github.com/javastraat/esp32_mmdvm_hotspot
 */

// Host tests of the BrandMeister / TGIF Manager helpers (src/system/bm_api_logic.h). Build and run from the repo root:
//   c++ -std=c++17 -I. -o test_bmapi test/test_bmapi.cpp && ./test_bmapi
// By Fernando Francisco Azevedo (fernandofatech), from his Community Edition fork.
#include <cstdio>
#include "src/system/bm_api_logic.h"

static int failures = 0, checks = 0;
#define CHECK(cond) do { checks++; if (!(cond)) { failures++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

static void testNetwork() {
  CHECK(bmNetOfHost("2041.master.brandmeister.network") == BMNET_BM);
  CHECK(bmNetOfHost("3102.Master.BrandMeister.Network") == BMNET_BM);
  CHECK(bmNetOfHost("brandmeister.network") == BMNET_BM);
  CHECK(bmNetOfHost("tgif.network") == BMNET_TGIF);
  CHECK(bmNetOfHost("prime.tgif.network") == BMNET_TGIF);
  CHECK(bmNetOfHost("nottgif.network") == BMNET_OTHER);          // not a subdomain
  CHECK(bmNetOfHost("freedmr.network365.com.br") == BMNET_OTHER);
  CHECK(bmNetOfHost("") == BMNET_OTHER);
  CHECK(bmNetOfHost(nullptr) == BMNET_OTHER);
}

static void testDeviceId() {
  CHECK(bmDeviceId(7241234, 0) == 7241234);
  CHECK(bmDeviceId(7241234, 1) == 724123401);
  CHECK(bmDeviceId(7241234, 15) == 724123415);
  CHECK(bmDeviceId(7241234, 99) == 724123499);
}

static void testStatics() {
  // BrandMeister /device/{id}/talkgroup: numbers as strings
  const char *bm = "[{\"talkgroup\":\"91\",\"slot\":\"2\",\"repeaterid\":\"724123401\"},"
                   " {\"talkgroup\":\"7242\",\"slot\":\"0\",\"repeaterid\":\"724123401\"}]";
  BmTgSlot t[8];
  int n = bmParseTgArray(bm, strlen(bm), nullptr, t, 8);
  CHECK(n == 2);
  CHECK(t[0].tg == 91 && t[0].slot == 2);
  CHECK(t[1].tg == 7242 && t[1].slot == 0);
  CHECK(bmParseTgArray("[]", 2, nullptr, t, 8) == 0);
  CHECK(bmParseTgArray(bm, strlen(bm), nullptr, t, 1) == 1);  // capped

  // BrandMeister /profile: dynamic list next to timed ones with nested objects
  const char *prof = "{\"autoStatic\":null,\"blockedGroups\":[],\"dynamicSubscriptions\":[{\"talkgroup\":3100,\"slot\":2,"
                     "\"repeaterid\":1}],\"clusters\":[],\"staticSubscriptions\":[{\"talkgroup\":\"91\",\"slot\":\"2\"}],"
                     "\"timedSubscriptions\":[{\"recordid\":1,\"talkgroup\":9,\"slot\":1,\"data\":{\"start\":1,\"stop\":2}}]}";
  n = bmParseTgArray(prof, strlen(prof), "dynamicSubscriptions", t, 8);
  CHECK(n == 1 && t[0].tg == 3100 && t[0].slot == 2);
  n = bmParseTgArray(prof, strlen(prof), "timedSubscriptions", t, 8);
  CHECK(n == 1 && t[0].tg == 9 && t[0].slot == 1);
  CHECK(bmParseTgArray(prof, strlen(prof), "missing", t, 8) == -1);

  // TGIF /v1/static-talkgroups/{id}
  const char *tgif = "{\"ok\":true,\"device\":724123401,\"enabled\":true,\"limit\":5,\"supports_ts1\":false,"
                     "\"supports_ts2\":true,\"memberships\":[{\"slot\":2,\"talkgroup\":31665}],\"request_id\":\"abc\"}";
  n = bmParseTgArray(tgif, strlen(tgif), "memberships", t, 8);
  CHECK(n == 1 && t[0].tg == 31665 && t[0].slot == 2);
  long v = -1;
  CHECK(bmJsonNum(tgif, strlen(tgif), "limit", &v) && v == 5);
  CHECK(bmJsonNum(tgif, strlen(tgif), "supports_ts1", &v) && v == 0);
  CHECK(bmJsonNum(tgif, strlen(tgif), "supports_ts2", &v) && v == 1);
  CHECK(!bmJsonNum(tgif, strlen(tgif), "nothing", &v));
  char s[32];
  CHECK(bmJsonStr(tgif, strlen(tgif), "request_id", s, sizeof(s)) && strcmp(s, "abc") == 0);
  const char *err = "{\"ok\":false,\"error\":\"device_offline\",\"request_id\":\"x\"}";
  CHECK(bmJsonStr(err, strlen(err), "error", s, sizeof(s)) && strcmp(s, "device_offline") == 0);

  // BrandMeister /device/{id}
  const char *dev = "{\"id\":724123401,\"callsign\":\"PU2XYZ\",\"lastKnownMaster\":7241,\"last_seen\":\"2026-12-07 23:16:32\","
                    "\"permissions\":{}}";
  CHECK(bmJsonNum(dev, strlen(dev), "lastKnownMaster", &v) && v == 7241);
  CHECK(bmJsonStr(dev, strlen(dev), "callsign", s, sizeof(s)) && strcmp(s, "PU2XYZ") == 0);
  CHECK(bmJsonStr(dev, strlen(dev), "last_seen", s, 11) && strcmp(s, "2026-12-07") == 0);   // cut
  CHECK(!bmJsonStr(dev, strlen(dev), "id", s, sizeof(s)));                                 // a number

  // Broken / truncated answers never crash and find nothing
  const char *cut = "[{\"talkgroup\":\"91\",\"slot\":\"2\"},{\"talkgr";
  n = bmParseTgArray(cut, strlen(cut), nullptr, t, 8);
  CHECK(n == 1);
  CHECK(bmParseTgArray("<html>", 6, nullptr, t, 8) == -1);
  CHECK(!bmJsonNum("", 0, "a", &v));
}

int main() {
  testNetwork();
  testDeviceId();
  testStatics();
  printf("bmapi: %d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
