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
 * mesh_coordinator.h - which UniversalMesh coordinator this hotspot uses
 *
 * Automatic: the first one that answers, and another one when it is silent for LOST_MS.
 * Chosen (web page): only that one. When it is silent the hotspot waits for it and takes no other.
 *
 * The library stays with the coordinator it registered with, also when that one is gone, and every "I am a coordinator"
 * answer it overhears changes the address it sends to. tick() corrects both. Used by the mesh task only.
 */

#pragma once
#include <stdint.h>
#include <string.h>

template <class Mesh>
class MeshCoordinator {
 public:
  static const uint32_t LOST_MS       = 200000;  // the library registers every 60 s: three answers missed
  static const uint32_t PING_AFTER_MS = 100000;  // silent this long: ask (a v1 coordinator does not answer registrations)
  static const uint32_t PING_MS       = 30000;
  static const uint32_t SEARCH_MS     = 10000;
  static const int      MAX_SEEN      = 8;

  struct Seen { bool used; uint8_t mac[6]; char name[20]; int16_t rssi; uint32_t ms; };   // rssi 0 = unknown
  enum Event { NONE, FOUND, LOST };

  bool           found() const { return _found; }
  const uint8_t *mac() const { return _mac; }
  bool           fixed() const { return !zero(_chosen); }
  const Seen    *seen() const { return _seen; }

  // Before the first tick, after mesh.begin(). Zeros = automatic
  void begin(Mesh &mesh, const uint8_t chosen[6]) {
    memcpy(_chosen, chosen, 6);
    mesh.setPreferredWijkMac(_chosen);
  }

  // Another choice, at once. Zeros = automatic
  void choose(Mesh &mesh, const uint8_t chosen[6], uint32_t now) {
    memcpy(_chosen, chosen, 6);
    if (fixed()) {
      if (_found && !same(_mac, _chosen)) _found = false;
      mesh.registerWithWijk(_chosen);
    } else {
      mesh.setPreferredWijkMac(_chosen);
      if (!_found) letGo(mesh);
    }
    mesh.scanLocalWijks();
    _pingMs = now - SEARCH_MS;
  }

  // A packet of the coordinator itself: any from the one in use, or a PONG that says "I am a coordinator"
  void heard(const uint8_t mac[6], bool isCoordinator, uint32_t now) {
    if (isCoordinator || find(mac)) note(mac, nullptr, 0, now);
  }

  // After every mesh.update()
  Event tick(Mesh &mesh, uint32_t now) {
    readDirectory(mesh);
    Event ev = NONE;

    if (_found && !alive(_mac, now)) {
      _found = false;
      letGo(mesh);
      ev = LOST;
    }
    uint8_t lib[6];
    mesh.getCoordinatorMac(lib);
    bool libHas = mesh.isCoordinatorFound() && !everyone(lib) && !zero(lib);
    // An answer that only the library saw (not the address we gave it ourselves)
    if (libHas && !same(lib, _given) && !find(lib)) note(lib, nullptr, 0, now);

    if (fixed()) {
      if (!_found && ev == NONE && alive(_chosen, now)) { take(_chosen); ev = FOUND; }
    } else if (mesh.isRegisteredWithWijk() && alive(mesh.homeWijkMac(), now)) {
      if (!_found || !same(_mac, mesh.homeWijkMac())) { take(mesh.homeWijkMac()); ev = FOUND; }
    } else if (!_found && ev == NONE) {
      const Seen *s = newest(now);
      if (s) { take(s->mac); ev = FOUND; }
    }

    // The library sends to the one we use (searching: to everyone)
    static const uint8_t ALL[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    const uint8_t *want = _found ? _mac : fixed() ? _chosen : ALL;
    if (mesh.isCoordinatorFound() && !same(lib, want)) setLib(mesh, want);
    memcpy(_given, want, 6);
    return ev;
  }

  // Time to send a PING? (every coordinator in range answers it)
  bool pingDue(uint32_t now) {
    const Seen *s = _found ? find(_mac) : nullptr;
    if (s && now - s->ms < PING_AFTER_MS) return false;
    if (now - _pingMs < (_found ? PING_MS : SEARCH_MS)) return false;
    _pingMs = now;
    return true;
  }

  static bool same(const uint8_t a[6], const uint8_t b[6]) { return memcmp(a, b, 6) == 0; }
  static bool zero(const uint8_t m[6]) { for (int i = 0; i < 6; i++) if (m[i]) return false; return true; }

 private:
  uint8_t  _chosen[6] = {};
  uint8_t  _mac[6] = {};
  uint8_t  _given[6] = {};                         // the address the library has from us
  bool     _found = false;
  uint32_t _pingMs = 0;
  Seen     _seen[MAX_SEEN] = {};

  static bool everyone(const uint8_t m[6]) { for (int i = 0; i < 6; i++) if (m[i] != 0xFF) return false; return true; }
  static void setLib(Mesh &mesh, const uint8_t m[6]) { uint8_t c[6]; memcpy(c, m, 6); mesh.setCoordinatorMac(c); }
  void take(const uint8_t m[6]) { memmove(_mac, m, 6); _found = true; }

  // Forget the registration. The library only does that for another address: one that nobody has
  void letGo(Mesh &mesh) {
    static const uint8_t NOBODY[6] = {0x02, 0, 0, 0, 0, 0};
    mesh.registerWithWijk(NOBODY);
    if (fixed()) mesh.registerWithWijk(_chosen);
    else mesh.setPreferredWijkMac(_chosen);
  }

  Seen *find(const uint8_t m[6]) {
    for (Seen &s : _seen) if (s.used && same(s.mac, m)) return &s;
    return nullptr;
  }
  bool alive(const uint8_t m[6], uint32_t now) { const Seen *s = find(m); return s && now - s->ms < LOST_MS; }
  const Seen *newest(uint32_t now) {
    const Seen *best = nullptr;
    for (const Seen &s : _seen)
      if (s.used && now - s.ms < LOST_MS && (!best || now - s.ms < now - best->ms)) best = &s;
    return best;
  }

  void note(const uint8_t m[6], const char *name, int16_t rssi, uint32_t ms) {
    Seen *s = find(m);
    if (!s) {
      for (Seen &x : _seen) {                      // a free place, else the one silent the longest (not the one in use)
        if (!x.used) { s = &x; break; }
        if (_found && same(x.mac, _mac)) continue;
        if (!s || (int32_t)(x.ms - s->ms) < 0) s = &x;
      }
      memset(s, 0, sizeof(*s));
      memcpy(s->mac, m, 6);
      s->used = true;
      s->ms = ms;
    }
    if ((int32_t)(ms - s->ms) > 0) s->ms = ms;
    if (name && name[0]) { strncpy(s->name, name, sizeof(s->name) - 1); s->name[sizeof(s->name) - 1] = 0; }
    if (rssi) s->rssi = rssi;
  }

  // The coordinators that answered a scan or a registration
  void readDirectory(Mesh &mesh) {
    const auto &dir = mesh.localWijkDirectory();
    for (size_t i = 0; i < dir.count(); i++) {
      const auto *e = dir.at(i);
      if (e && e->role != 3) note(e->wijkMac, e->wijkName, e->rssi, e->lastSeenMs);   // 3 = repeater, takes no clients
    }
  }
};
