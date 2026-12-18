# What is inside voice.js, and whose work it is

`voice.js` is not covered by the ESP32 MMDVM Hotspot license. It is made of the parts below, each under
its own license. Their copyright notices must be kept with every copy.

## Codec 2 — the M17 speech codec

- Copyright (C) 1990-2017 David Rowe and the Codec 2 contributors; Copyright (C) 2010 Perens LLC (Bruce Perens)
- License: GNU Lesser General Public License 2.1, full text in [`COPYING`](COPYING)
- Source: https://github.com/drowe67/codec2, version 1.3.0 (commit 78bad410515690eac071865dd564f1cf1c44f8db), unchanged
- How to rebuild it, or replace it with your own build: [`../build.sh`](../build.sh) and [`../README.md`](../README.md)

## Kiss FFT — part of Codec 2

- Copyright (c) 2003-2010 Mark Borgerding
- License: BSD-3-Clause, full text in [`licenses/KISSFFT-BSD-3-Clause.txt`](licenses/KISSFFT-BSD-3-Clause.txt)

## IMBE decoder — the P25 speech decoder (RadioFoundry `core/mbe`)

- Copyright (c) 2026 The RadioFoundry Authors (maintainers Spencer Fowler N4NQV and Alan Barrow KM4BA, and
  everyone who contributed)
- License: MIT, full text in [`licenses/RADIOFOUNDRY-MIT.txt`](licenses/RADIOFOUNDRY-MIT.txt)
- Source: https://github.com/radiofoundry/radiofoundry, `core/mbe/` (commit 59fa5a156ec6c90590c719e1ed4d9cff326d6f4b),
  unchanged; our own glue is [`../imbe_glue.c`](../imbe_glue.c)

## D-Star decoder — the 2400 bit/s MBE codec (RadioFoundry `core/mbe/mbe2400*`, `core/fec/golay.c`)

- Copyright (c) 2026 The RadioFoundry Authors, as above
- License: MIT, full text in [`licenses/RADIOFOUNDRY-MIT.txt`](licenses/RADIOFOUNDRY-MIT.txt)
- Source: the same commit, unchanged; our own glue is [`../dstar_glue.c`](../dstar_glue.c)

## AMBE+2 decoder — the DMR speech decoder (VA3BPF's dmr-vocoder, `c/ambe`)

- Copyright (C) 2026 Junqiang Shi, VA3BPF / BG8AM. His own AMBE+2-compatible vocoder, made for OpenDMR
  (https://github.com/va3bpf/OpenDMR); only the decoder is inside `voice.js`
- License: BSD with a fourth, non-commercial clause, full text in
  [`licenses/DMR-VOCODER-VA3BPF.txt`](licenses/DMR-VOCODER-VA3BPF.txt). The decoder and its tables are ported from
  mbelib, so mbelib's ISC licence (below) applies to those parts too
- **Used with his written permission** for amateur radio, in this firmware and its web page:
  https://github.com/va3bpf/OpenDMR/issues/572
- **Commercial use needs a separate written permission from VA3BPF**, also for hardware sold with this firmware on
  it. The ESP32 MMDVM Hotspot authors' own commercial consent does not cover this part. Radio amateurs who install
  the firmware themselves are covered by his permission.
- **No patent rights are granted:** AMBE+2 is DVSI's technology (see the dmr-vocoder README)
- Source: https://github.com/va3bpf/dmr-vocoder (commit fb83c6f35cd31bee9314ec2b6e15f6b50a619da2), unchanged; our
  own glue is [`../ambe_glue.c`](../ambe_glue.c)
- His full licence is also inside `voice.js` itself (at the top, as `//` comments), so it goes with every copy,
  also the one a hotspot keeps and hands to the browser
- Thank you, Junqiang, for writing it, and for letting us use it.

## mbelib — part of the IMBE, D-Star and AMBE+2 decoders

- Copyright (C) 2010 mbelib Author
- The dequantizer of the full-rate voice decoder and its tables come from mbelib 1.3.0, ported to integers by
  RadioFoundry (`imbe_dec.c`, `imbe_tab.c`); the D-Star decoder's codebooks too (`mbe2400_tab.c`); VA3BPF's
  AMBE+2 decoder and its tables are ported from mbelib as well
- License: ISC, full text in [`licenses/MBELIB-ISC.txt`](licenses/MBELIB-ISC.txt)

## Emscripten — the compiler that turned the decoders into WebAssembly (7.0.5-git)

Its runtime code and parts of its system libraries are inside `voice.js`:

- Emscripten runtime — Copyright (c) Emscripten authors; MIT / University of Illinois NCSA license,
  [`licenses/EMSCRIPTEN-MIT-NCSA.txt`](licenses/EMSCRIPTEN-MIT-NCSA.txt)
- musl libc — Copyright (c) Rich Felker et al.; MIT license, [`licenses/MUSL-MIT.txt`](licenses/MUSL-MIT.txt)
- dlmalloc — Doug Lea; public domain (CC0)
- LLVM compiler-rt — Apache License 2.0 with LLVM Exceptions,
  [`licenses/COMPILER-RT-Apache-2.0-LLVM.txt`](licenses/COMPILER-RT-Apache-2.0-LLVM.txt)

Thank you to all of them.
