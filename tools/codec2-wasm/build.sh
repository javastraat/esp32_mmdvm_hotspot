#!/usr/bin/env bash
# ESP32 MMDVM Hotspot - Copyright (c) 2025-2026 PD2EMC and PD8JO
# Amateur Radio Non-Commercial License, see LICENSE in the project root.
#
# Builds the Codec 2 decoder for the web player (/player) as one JavaScript file with the
# WebAssembly inside: tools/codec2-wasm/dist/codec2.js
#
# Codec 2 (c) David Rowe and contributors, LGPL-2.1: https://github.com/drowe67/codec2
# Only the speech codec is built (no FreeDV modems). The player page loads dist/codec2.js from
# this repository (jsDelivr), it is not part of the firmware.
#
# Needs: git, cmake, a C compiler, Emscripten (brew install emscripten)
# Use:   tools/codec2-wasm/build.sh
set -euo pipefail

CODEC2_TAG=1.3.0
CODEC2_COMMIT=78bad410515690eac071865dd564f1cf1c44f8db

HERE="$(cd "$(dirname "$0")" && pwd)"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

git clone -q --depth 1 --branch "$CODEC2_TAG" https://github.com/drowe67/codec2.git "$WORK/src"
test "$(git -C "$WORK/src" rev-parse HEAD)" = "$CODEC2_COMMIT" || { echo "codec2 $CODEC2_TAG is not $CODEC2_COMMIT"; exit 1; }

# A native build generates the codebook sources (codebook*.c) and config.h / version.h
cmake -S "$WORK/src" -B "$WORK/native" -DCMAKE_BUILD_TYPE=Release -DUNITTEST=OFF >/dev/null
cmake --build "$WORK/native" --target codec2 -j8 >/dev/null

S="$WORK/src/src"
N="$WORK/native"
mkdir -p "$HERE/dist"
emcc -O3 -DNDEBUG -I"$S" -I"$N" -I"$N/codec2" \
  "$S/codec2.c" "$S/lpc.c" "$S/nlp.c" "$S/postfilter.c" "$S/sine.c" "$S/codec2_fft.c" \
  "$S/kiss_fft.c" "$S/kiss_fftr.c" "$S/interp.c" "$S/lsp.c" "$S/mbest.c" "$S/newamp1.c" \
  "$S/phase.c" "$S/quantise.c" "$S/pack.c" \
  "$N/src/codebook.c" "$N/src/codebookd.c" "$N/src/codebookjmv.c" "$N/src/codebookge.c" \
  "$N/src/codebooknewamp1.c" "$N/src/codebooknewamp1_energy.c" \
  -sMODULARIZE=1 -sEXPORT_NAME=Codec2Module -sSINGLE_FILE=1 -sENVIRONMENT=web \
  -sALLOW_MEMORY_GROWTH=0 -sINITIAL_MEMORY=4194304 -sFILESYSTEM=0 \
  -sEXPORTED_FUNCTIONS='["_codec2_create","_codec2_destroy","_codec2_decode","_codec2_samples_per_frame","_codec2_bytes_per_frame","_malloc","_free"]' \
  -sEXPORTED_RUNTIME_METHODS='["HEAPU8"]' \
  -o "$HERE/dist/codec2.js"

# The credits at the top of the file itself, so they travel with every copy
{ printf '/* Codec 2 %s speech decoder, compiled to WebAssembly with Emscripten.\n' "$CODEC2_TAG"
  printf ' * Codec 2: (C) David Rowe and contributors, (C) Perens LLC - GNU LGPL 2.1 - https://github.com/drowe67/codec2\n'
  printf ' * Kiss FFT: (C) 2003-2010 Mark Borgerding - BSD-3-Clause\n'
  printf ' * Emscripten runtime (MIT/NCSA), musl libc (MIT), dlmalloc (public domain), LLVM compiler-rt (Apache-2.0 WITH LLVM-exception)\n'
  printf ' * Licences and source: NOTICE.md next to this file, https://github.com/javastraat/esp32_mmdvm_hotspot/tree/main/tools/codec2-wasm */\n'
  cat "$HERE/dist/codec2.js"; } > "$WORK/codec2.js" && mv "$WORK/codec2.js" "$HERE/dist/codec2.js"

# The gzipped copy the hotspots keep in LittleFS (src/system/player_decoder.cpp downloads this one).
# After a rebuild, raise PLAYER_DECODER_VERSION in src/system/player_decoder.h so hotspots fetch it again.
gzip -9 -n -c "$HERE/dist/codec2.js" > "$HERE/dist/codec2.js.gz"

# Licences of everything inside codec2.js, next to it (see dist/NOTICE.md)
EM="$(em-config EMSCRIPTEN_ROOT)"
mkdir -p "$HERE/dist/licenses"
cp "$WORK/src/COPYING" "$HERE/dist/COPYING"                                      # Codec 2: LGPL-2.1
sed -n '1,/\*\//p' "$S/kiss_fft.c" > "$HERE/dist/licenses/KISSFFT-BSD-3-Clause.txt"   # Kiss FFT: BSD-3-Clause
cp "$EM/LICENSE" "$HERE/dist/licenses/EMSCRIPTEN-MIT-NCSA.txt"
cp "$EM/system/lib/libc/musl/COPYRIGHT" "$HERE/dist/licenses/MUSL-MIT.txt"
cp "$EM/system/lib/compiler-rt/LICENSE.TXT" "$HERE/dist/licenses/COMPILER-RT-Apache-2.0-LLVM.txt"
EMVER="$(emcc --version | head -1 | sed 's/.*) //')"
sed -e "s/@EMVER@/$EMVER/" "$HERE/NOTICE.template.md" > "$HERE/dist/NOTICE.md"

echo "Built $HERE/dist/codec2.js ($(wc -c < "$HERE/dist/codec2.js") bytes) from codec2 $CODEC2_TAG"
