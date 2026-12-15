# Voice decoders for the web player

`dist/voice.js` holds the decoders the hotspot's web player (`/player`) uses to turn digital voice into
sound in the browser, compiled to WebAssembly (one file, the WebAssembly inside). It is not part of the
firmware: the hotspot keeps a copy in LittleFS (`/player/voice.js.gz`) and otherwise the player loads it from
this repository.

| Mode | Codec | Decoder | License |
|---|---|---|---|
| M17 | Codec 2 3200 and 1600 | [Codec 2](https://github.com/drowe67/codec2) 1.3.0 by David Rowe and contributors, unchanged | GNU LGPL 2.1 |
| P25 (and later YSF wide mode) | IMBE (7200 x 4400) | [RadioFoundry](https://github.com/radiofoundry/radiofoundry) `core/mbe` by The RadioFoundry Authors, unchanged, with parts from mbelib | MIT (mbelib parts: ISC) |

- Sources: codec2 commit `78bad410515690eac071865dd564f1cf1c44f8db`; RadioFoundry commit
  `59fa5a156ec6c90590c719e1ed4d9cff326d6f4b`. Our own part is only [`imbe_glue.c`](imbe_glue.c) (four small
  functions around RadioFoundry's decoder).
- The licences apply to `dist/voice.js` only, not to the rest of this project. Everyone's notices and
  licences: [`dist/NOTICE.md`](dist/NOTICE.md), [`dist/COPYING`](dist/COPYING) and
  [`dist/licenses/`](dist/licenses/). The credits are also at the top of `voice.js` itself.
- Built with [`build.sh`](build.sh) (needs git, cmake and Emscripten). After a rebuild, raise
  `PLAYER_DECODER_VERSION` in `src/system/player_decoder.h` so the hotspots fetch the new file. To test your
  own build, point the player at it in the browser console:
  `localStorage.setItem('voiceUrl', 'http://.../voice.js')` (remove it with `localStorage.removeItem('voiceUrl')`).
- Checked: Codec 2 3200 against the official `c2dec` on the `hts1a` sample, within 2 of 32768; 1600 same
  loudness over time (correlation 0.998, floating point maths in the browser vs. the PC). IMBE: the same
  samples as RadioFoundry's decoder built for the PC (integer code, bit for bit), and speech coded with
  RadioFoundry's encoder comes back with the same loudness over time as the original (correlation 0.955).
- `tools/codec2-wasm/` is the older Codec 2-only file, used by firmware from before P25 in the player.
  Keep it until those versions are gone.

Exported functions: Codec 2 `codec2_create`, `codec2_destroy`, `codec2_decode`, `codec2_samples_per_frame`,
`codec2_bytes_per_frame`, `malloc`, `free`; IMBE `imbe_reset`, `imbe_in`, `imbe_out`, `imbe_samples`,
`imbe_decode`.
