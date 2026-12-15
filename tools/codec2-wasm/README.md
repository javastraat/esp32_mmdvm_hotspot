# Codec 2 decoder for the web player

`dist/codec2.js` is the [Codec 2](https://github.com/drowe67/codec2) speech codec by David Rowe and
contributors, compiled to WebAssembly (one file, the WebAssembly inside). The hotspot's web player
(`/player`) loads it from this repository to turn M17 voice (Codec 2 3200 and 1600) into sound in the
browser. It is not part of the firmware.

- Source: codec2 1.3.0, commit `78bad410515690eac071865dd564f1cf1c44f8db`, unchanged
- License: **GNU LGPL 2.1**, see [`dist/COPYING`](dist/COPYING). This applies to `dist/codec2.js` only,
  not to the rest of this project.
- Also inside: Kiss FFT (Mark Borgerding, BSD-3-Clause) and Emscripten's runtime and system libraries.
  Everyone's notices and licences: [`dist/NOTICE.md`](dist/NOTICE.md) and [`dist/licenses/`](dist/licenses/).
  The credits are also at the top of `codec2.js` itself.
- Built with [`build.sh`](build.sh) (needs git, cmake and Emscripten). To rebuild or to use your own
  build: run the script, or point the player at another copy in the browser console:
  `localStorage.setItem('codec2Url', 'http://.../codec2.js')` (remove it again with `localStorage.removeItem('codec2Url')`).
- Checked against the official `c2dec` on the `hts1a` test sample: 3200 within 2 of 32768 (same result),
  1600 same loudness over time (correlation 0.998, only the fine waveform differs: floating point
  maths in the browser vs. the PC).

Exported functions: `codec2_create`, `codec2_destroy`, `codec2_decode`, `codec2_samples_per_frame`,
`codec2_bytes_per_frame`, `malloc`, `free`.
