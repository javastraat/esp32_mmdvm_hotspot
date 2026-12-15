# What is inside codec2.js, and whose work it is

`codec2.js` is not covered by the ESP32 MMDVM Hotspot license. It is made of the parts below, each under
its own license. Their copyright notices must be kept with every copy.

## Codec 2 — the speech codec

- Copyright (C) 1990-2017 David Rowe and the Codec 2 contributors; Copyright (C) 2010 Perens LLC (Bruce Perens)
- License: GNU Lesser General Public License 2.1, full text in [`COPYING`](COPYING)
- Source: https://github.com/drowe67/codec2, version 1.3.0 (commit 78bad410515690eac071865dd564f1cf1c44f8db), unchanged
- How to rebuild it, or replace it with your own build: [`../build.sh`](../build.sh) and [`../README.md`](../README.md)

## Kiss FFT — part of Codec 2

- Copyright (c) 2003-2010 Mark Borgerding
- License: BSD-3-Clause, full text in [`licenses/KISSFFT-BSD-3-Clause.txt`](licenses/KISSFFT-BSD-3-Clause.txt)

## Emscripten — the compiler that turned Codec 2 into WebAssembly (7.0.5-git)

Its runtime code and parts of its system libraries are inside `codec2.js`:

- Emscripten runtime — Copyright (c) Emscripten authors; MIT / University of Illinois NCSA license,
  [`licenses/EMSCRIPTEN-MIT-NCSA.txt`](licenses/EMSCRIPTEN-MIT-NCSA.txt)
- musl libc — Copyright (c) Rich Felker et al.; MIT license, [`licenses/MUSL-MIT.txt`](licenses/MUSL-MIT.txt)
- dlmalloc — Doug Lea; public domain (CC0)
- LLVM compiler-rt — Apache License 2.0 with LLVM Exceptions,
  [`licenses/COMPILER-RT-Apache-2.0-LLVM.txt`](licenses/COMPILER-RT-Apache-2.0-LLVM.txt)

Thank you to all of them.
