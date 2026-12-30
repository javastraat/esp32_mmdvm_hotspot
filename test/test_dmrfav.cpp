/*
 * ESP32 MMDVM Hotspot
 * Copyright (c) 2025-2026 PD2EMC and PD8JO
 *
 * Amateur Radio Non-Commercial License: free for licensed radio amateurs,
 * no commercial use without the written consent of the authors.
 * See LICENSE in the project root:
 * https://github.com/javastraat/esp32_mmdvm_hotspot
 */

// Host tests of the DMR favourite talkgroups (src/system/dmrfav_logic.h). Build and run from the repo root:
//   c++ -std=c++17 -I. -o test_dmrfav test/test_dmrfav.cpp && ./test_dmrfav
#include <cstdio>
#include "src/system/dmrfav_logic.h"

static int failures = 0, checks = 0;
#define CHECK(cond) do { checks++; if (!(cond)) { failures++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

int main() {
  DmrFav f[DMR_MAX_FAVS];
  int n = 0;
  CHECK(dmrFavAdd(f, n, "BrandMeister", 91, " World-wide ") == DFR_ADDED);
  CHECK(dmrFavAdd(f, n, "TGIF", 91, "Other 91") == DFR_ADDED);            // same number, other network
  CHECK(n == 2 && !strcmp(f[0].name, "World-wide"));
  CHECK(dmrFavAdd(f, n, "BrandMeister", 91, "") == DFR_RENAMED && !strcmp(f[0].name, "World-wide"));
  CHECK(dmrFavAdd(f, n, "BrandMeister", 91, "WW|x;y\n") == DFR_RENAMED && !strcmp(f[0].name, "WWxy"));
  CHECK(dmrFavAdd(f, n, "", 91, "") == DFR_NO_NETWORK);
  for (uint32_t bad : {0u, 9u, 4000u, 4001u, 4026u, 9990u, 16776416u}) CHECK(dmrFavAdd(f, n, "TGIF", bad, "") == DFR_BAD_TG);
  CHECK(dmrFavValidTg(4027) && dmrFavValidTg(16776415) && dmrFavValidTg(8));

  std::string s = dmrFavFormat(f, n);
  CHECK(s == "BrandMeister|91|WWxy;TGIF|91|Other 91");
  DmrFav g[DMR_MAX_FAVS];
  CHECK(dmrFavParse(s.c_str(), g) == 2 && dmrFavFormat(g, 2) == s);

  CHECK(dmrFavParse("", g) == 0 && dmrFavParse(nullptr, g) == 0);
  CHECK(dmrFavParse(";;x;|91|a;BM|abc|n;BM|204;BM|204|twice;BM|4000|no;", g) == 1);   // damaged text
  CHECK(g[0].tg == 204 && !strcmp(g[0].name, "twice"));

  CHECK(dmrFavRemove(f, n, "TGIF", 91) && n == 1 && !strcmp(f[0].net, "BrandMeister"));
  CHECK(!dmrFavRemove(f, n, "TGIF", 91));

  n = 0;
  for (int i = 0; i < DMR_MAX_FAVS; i++) CHECK(dmrFavAdd(f, n, "TGIF", 100 + i, "") == DFR_ADDED);
  CHECK(dmrFavAdd(f, n, "TGIF", 999, "") == DFR_FULL);
  CHECK(dmrFavAdd(f, n, "TGIF", 100, "new name") == DFR_RENAMED);          // rename still works when full
  std::string big;
  for (int i = 0; i < 40; i++) big += "TGIF|" + std::to_string(200 + i) + "|n;";
  CHECK(dmrFavParse(big.c_str(), g) == DMR_MAX_FAVS);

  // Cut on a character boundary: 26 letters + a 2-byte character do not fit in 27 bytes
  n = 0;
  dmrFavAdd(f, n, "TGIF", 1, "abcdefghijklmnopqrstuvwxyz\xC3\xA9");
  CHECK(!strcmp(f[0].name, "abcdefghijklmnopqrstuvwxyz"));
  dmrFavAdd(f, n, "TGIF", 1, "abcdefghijklmnopqrstuvwxy\xC3\xA9z");
  CHECK(!strcmp(f[0].name, "abcdefghijklmnopqrstuvwxy\xC3\xA9"));

  printf("%d checks, %d failures\n", checks, failures);
  return failures != 0;
}
