#!/usr/bin/env bash
# ESP32 MMDVM Hotspot - Copyright (c) 2025-2026 PD2EMC and PD8JO
# Amateur Radio Non-Commercial License, see LICENSE in the project root.
#
# Builds the web player's voice decoders (/player) as one JavaScript file with the WebAssembly inside:
# tools/voice-wasm/dist/voice.js
#
#   - Codec 2 (M17): (c) David Rowe and contributors, LGPL-2.1 - https://github.com/drowe67/codec2
#     Only the speech codec is built (no FreeDV modems). The encoder is exported too: the talk button (M17).
#   - IMBE (P25) and the 2400 bit/s MBE codec (D-Star): RadioFoundry core/mbe + core/fec/golay.c,
#     (c) The RadioFoundry Authors, MIT, with parts from mbelib (ISC) - https://github.com/radiofoundry/radiofoundry
#   - AMBE+2 (DMR): VA3BPF's dmr-vocoder c/ambe (decoder only), (c) Junqiang Shi VA3BPF / BG8AM, BSD with a
#     non-commercial clause, decoder ported from mbelib (ISC) - https://github.com/va3bpf/dmr-vocoder. Used with his
#     written permission for amateur radio: https://github.com/va3bpf/OpenDMR/issues/572 (commercial use, also
#     hardware sold with it on, needs his separate written permission; no patent rights: AMBE+2 is DVSI's).
#
# The player loads dist/voice.js from the hotspot (LittleFS), else from this repository (jsDelivr).
# It is not part of the firmware. (tools/codec2-wasm/ is the older Codec 2-only file, kept for
# firmware from before this one.)
#
# Needs: git, cmake, a C compiler, Emscripten (brew install emscripten)
# Use:   tools/voice-wasm/build.sh
set -euo pipefail

CODEC2_TAG=1.3.0
CODEC2_COMMIT=78bad410515690eac071865dd564f1cf1c44f8db
RF_COMMIT=59fa5a156ec6c90590c719e1ed4d9cff326d6f4b       # RadioFoundry main, 2026-12-15
VOC_COMMIT=fb83c6f35cd31bee9314ec2b6e15f6b50a619da2      # va3bpf/dmr-vocoder, as pinned by OpenDMR afdf2d4 (2026-12-18)

HERE="$(cd "$(dirname "$0")" && pwd)"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

git clone -q --depth 1 --branch "$CODEC2_TAG" https://github.com/drowe67/codec2.git "$WORK/src"
test "$(git -C "$WORK/src" rev-parse HEAD)" = "$CODEC2_COMMIT" || { echo "codec2 $CODEC2_TAG is not $CODEC2_COMMIT"; exit 1; }

git init -q "$WORK/rf"
git -C "$WORK/rf" fetch -q --depth 1 https://github.com/radiofoundry/radiofoundry.git "$RF_COMMIT"
git -C "$WORK/rf" checkout -q FETCH_HEAD

git init -q "$WORK/voc"
git -C "$WORK/voc" fetch -q --depth 1 https://github.com/va3bpf/dmr-vocoder.git "$VOC_COMMIT"
git -C "$WORK/voc" checkout -q FETCH_HEAD

# A native build generates Codec 2's codebook sources (codebook*.c) and config.h / version.h
cmake -S "$WORK/src" -B "$WORK/native" -DCMAKE_BUILD_TYPE=Release -DUNITTEST=OFF >/dev/null
cmake --build "$WORK/native" --target codec2 -j8 >/dev/null

S="$WORK/src/src"
N="$WORK/native"
M="$WORK/rf/core/mbe"
mkdir -p "$WORK/o" "$HERE/dist"
# Codec 2 and RadioFoundry are compiled apart (each with its own include path), then linked into one module
emcc -O3 -DNDEBUG -I"$S" -I"$N" -I"$N/codec2" -c \
  "$S/codec2.c" "$S/lpc.c" "$S/nlp.c" "$S/postfilter.c" "$S/sine.c" "$S/codec2_fft.c" \
  "$S/kiss_fft.c" "$S/kiss_fftr.c" "$S/interp.c" "$S/lsp.c" "$S/mbest.c" "$S/newamp1.c" \
  "$S/phase.c" "$S/quantise.c" "$S/pack.c" \
  "$N/src/codebook.c" "$N/src/codebookd.c" "$N/src/codebookjmv.c" "$N/src/codebookge.c" \
  "$N/src/codebooknewamp1.c" "$N/src/codebooknewamp1_energy.c"
mv ./*.o "$WORK/o/"
# CONFIG_MBE2400=1: the synthesis options the 2400 front end sets (IMBE does not set them, so P25 plays as before)
emcc -O3 -DNDEBUG -DCONFIG_MBE2400=1 -I"$M" -I"$WORK/rf/core" -c \
  "$HERE/imbe_glue.c" "$M/imbe_dec.c" "$M/imbe_tab.c" "$M/mbe_synth.c" "$M/mbe_tab.c" "$M/mbe_dsp.c" "$M/mbe_q.c" \
  "$HERE/dstar_glue.c" "$M/mbe2400.c" "$M/mbe2400_frame.c" "$M/mbe2400_tab.c" "$WORK/rf/core/fec/golay.c"
for f in imbe_glue imbe_dec imbe_tab mbe_synth mbe_tab mbe_dsp mbe_q dstar_glue mbe2400 mbe2400_frame mbe2400_tab golay; do
  mv "$f.o" "$WORK/o/rf_$f.o"; done
# VA3BPF's AMBE+2 decoder (DMR), with its own include path
A="$WORK/voc/c/ambe"
emcc -O3 -DNDEBUG -I"$A" -c "$HERE/ambe_glue.c" "$A/ambe_dec.c" "$A/ambe_frame.c" "$A/ambe_parms.c" "$A/ambe_tables.c"
for f in ambe_glue ambe_dec ambe_frame ambe_parms ambe_tables; do mv "$f.o" "$WORK/o/voc_$f.o"; done
emcc -O3 "$WORK"/o/*.o \
  -sMODULARIZE=1 -sEXPORT_NAME=VoiceModule -sSINGLE_FILE=1 -sENVIRONMENT=web \
  -sALLOW_MEMORY_GROWTH=0 -sINITIAL_MEMORY=4194304 -sFILESYSTEM=0 \
  -sEXPORTED_FUNCTIONS='["_codec2_create","_codec2_destroy","_codec2_decode","_codec2_encode","_codec2_samples_per_frame","_codec2_bytes_per_frame","_malloc","_free","_imbe_reset","_imbe_in","_imbe_out","_imbe_samples","_imbe_decode","_dstar_reset","_dstar_in","_dstar_out","_dstar_decode","_ambe_reset","_ambe_in","_ambe_out","_ambe_decode"]' \
  -sEXPORTED_RUNTIME_METHODS='["HEAPU8","HEAP16"]' \
  -o "$HERE/dist/voice.js"

# The credits at the top of the file itself, so they travel with every copy
{ printf '/* Voice decoders of the ESP32 MMDVM Hotspot web player, compiled to WebAssembly with Emscripten.\n'
  printf ' * Codec 2 %s (M17): (C) David Rowe and contributors, (C) Perens LLC - GNU LGPL 2.1 - https://github.com/drowe67/codec2\n' "$CODEC2_TAG"
  printf ' * Kiss FFT: (C) 2003-2010 Mark Borgerding - BSD-3-Clause\n'
  printf ' * IMBE decoder (P25) and 2400 bit/s MBE decoder (D-Star): RadioFoundry core/mbe, (C) 2026 The RadioFoundry Authors - MIT - https://github.com/radiofoundry/radiofoundry\n'
  printf ' *   with parts from mbelib, (C) 2010 mbelib Author - ISC\n'
  printf ' * AMBE+2 decoder (DMR): dmr-vocoder by Junqiang Shi VA3BPF / BG8AM, (C) 2026 - BSD with a non-commercial clause - https://github.com/va3bpf/dmr-vocoder\n'
  printf ' *   decoder ported from mbelib (ISC). Used with his written permission for amateur radio: https://github.com/va3bpf/OpenDMR/issues/572\n'
  printf ' *   Commercial use (also hardware sold with it on) needs his separate written permission. No patent rights: AMBE+2 is DVSI technology.\n'
  printf ' * Emscripten runtime (MIT/NCSA), musl libc (MIT), dlmalloc (public domain), LLVM compiler-rt (Apache-2.0 WITH LLVM-exception)\n'
  printf ' * Licences and source: NOTICE.md next to this file, https://github.com/javastraat/esp32_mmdvm_hotspot/tree/main/tools/voice-wasm */\n'
  # dmr-vocoder's licence (clause 2) asks for its full notice with every binary copy, and hotspots pass this file on
  # on its own (LittleFS -> browser): so its whole LICENSE travels inside it, word for word, as // line comments
  # (it contains "c/*/ambe_dec.c", which would end a /* */ comment)
  printf '// dmr-vocoder LICENSE, in full (https://github.com/va3bpf/dmr-vocoder/blob/%s/LICENSE):\n//\n' "$VOC_COMMIT"
  sed 's|^|// |; s| $||' "$WORK/voc/LICENSE"
  cat "$HERE/dist/voice.js"; } > "$WORK/voice.js" && mv "$WORK/voice.js" "$HERE/dist/voice.js"

# The gzipped copy the hotspots keep in LittleFS (src/system/player_decoder.cpp downloads this one).
# After a rebuild, raise PLAYER_DECODER_VERSION in src/system/player_decoder.h so hotspots fetch it again.
gzip -9 -n -c "$HERE/dist/voice.js" > "$HERE/dist/voice.js.gz"

# Licences of everything inside voice.js, next to it (see dist/NOTICE.md)
EM="$(em-config EMSCRIPTEN_ROOT)"
mkdir -p "$HERE/dist/licenses"
cp "$WORK/src/COPYING" "$HERE/dist/COPYING"                                          # Codec 2: LGPL-2.1
sed -n '1,/\*\//p' "$S/kiss_fft.c" > "$HERE/dist/licenses/KISSFFT-BSD-3-Clause.txt"   # Kiss FFT: BSD-3-Clause
cp "$WORK/rf/LICENSE" "$HERE/dist/licenses/RADIOFOUNDRY-MIT.txt"                     # RadioFoundry: MIT
cp "$WORK/rf/LICENSES/ISC.txt" "$HERE/dist/licenses/MBELIB-ISC.txt"                  # mbelib: ISC
cp "$WORK/voc/LICENSE" "$HERE/dist/licenses/DMR-VOCODER-VA3BPF.txt"                  # dmr-vocoder: BSD + non-commercial
cp "$EM/LICENSE" "$HERE/dist/licenses/EMSCRIPTEN-MIT-NCSA.txt"
cp "$EM/system/lib/libc/musl/COPYRIGHT" "$HERE/dist/licenses/MUSL-MIT.txt"
cp "$EM/system/lib/compiler-rt/LICENSE.TXT" "$HERE/dist/licenses/COMPILER-RT-Apache-2.0-LLVM.txt"
EMVER="$(emcc --version | head -1 | sed 's/.*) //')"
sed -e "s/@EMVER@/$EMVER/" "$HERE/NOTICE.template.md" > "$HERE/dist/NOTICE.md"

# jsDelivr (the player's GitHub source) caches the main branch for up to 12 hours: after pushing a new voice.js,
# purge its copy so players get the new file at once (the player also skips an outdated copy by itself)
echo "After the push: curl -s https://purge.jsdelivr.net/gh/javastraat/esp32_mmdvm_hotspot@main/tools/voice-wasm/dist/voice.js"
echo "Built $HERE/dist/voice.js ($(wc -c < "$HERE/dist/voice.js") bytes): codec2 $CODEC2_TAG + RadioFoundry ${RF_COMMIT:0:7} + dmr-vocoder ${VOC_COMMIT:0:7}"
