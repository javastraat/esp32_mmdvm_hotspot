/*
 * ESP32 MMDVM Hotspot
 * Copyright (c) 2025-2026 PD2EMC and PD8JO
 *
 * Amateur Radio Non-Commercial License: free for licensed radio amateurs,
 * no commercial use without the written consent of the authors.
 * See LICENSE in the project root:
 * https://github.com/javastraat/esp32_mmdvm_hotspot
 */

// Arduino IDE does not compile .cpp files in subdirectories.
// This wrapper pulls the UniversalMesh library implementation into the build.
#include "lib/UniversalMesh/UniversalMesh.cpp"
