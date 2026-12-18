# Voice decoders for the web player

`dist/voice.js` holds the decoders the hotspot's web player (`/player`) uses to turn digital voice into
sound in the browser, compiled to WebAssembly (one file, the WebAssembly inside). It is not part of the
firmware: the hotspot keeps a copy in LittleFS (`/player/voice.js.gz`) and otherwise the player loads it from
this repository.

| Mode | Codec | Decoder | License |
|---|---|---|---|
| M17 | Codec 2 3200 and 1600 (and the 3200 encoder, for the talk button) | [Codec 2](https://github.com/drowe67/codec2) 1.3.0 by David Rowe and contributors, unchanged | GNU LGPL 2.1 |
| P25 and YSF wide mode (VW: the hotspot takes the IMBE frames out of the YSF frames) | IMBE (7200 x 4400) | [RadioFoundry](https://github.com/radiofoundry/radiofoundry) `core/mbe` by The RadioFoundry Authors, unchanged, with parts from mbelib | MIT (mbelib parts: ISC) |
| D-Star | 2400 bit/s MBE (3600 x 2400, the 9 voice bytes as on air) | RadioFoundry `core/mbe/mbe2400*` + `core/fec/golay.c`, unchanged, codebooks from mbelib | MIT (mbelib parts: ISC) |
| DMR | AMBE+2 (3600 x 2450, the three 9-byte frames of a voice burst) | [dmr-vocoder](https://github.com/va3bpf/dmr-vocoder) `c/ambe` (decoder only) by Junqiang Shi VA3BPF / BG8AM, made for [OpenDMR](https://github.com/va3bpf/OpenDMR), unchanged; decoder ported from mbelib | BSD with a non-commercial clause (mbelib parts: ISC); used with his written permission, see below |

- Sources: codec2 commit `78bad410515690eac071865dd564f1cf1c44f8db`; RadioFoundry commit
  `59fa5a156ec6c90590c719e1ed4d9cff326d6f4b`; dmr-vocoder commit `fb83c6f35cd31bee9314ec2b6e15f6b50a619da2` (the one
  OpenDMR pins). Our own part is only [`imbe_glue.c`](imbe_glue.c), [`dstar_glue.c`](dstar_glue.c) and
  [`ambe_glue.c`](ambe_glue.c) (a few small functions around the decoders). Built with
  `CONFIG_MBE2400=1` (RadioFoundry's switch for the D-Star front end); P25 decodes bit for bit as before.
- **AMBE+2 decoder (DMR, YSF DN, NXDN), VA3BPF's permission:** Junqiang Shi VA3BPF gave written permission to use dmr-vocoder (the
  decoder, and the D-Star part) in this firmware and its web page, for amateur radio:
  https://github.com/va3bpf/OpenDMR/issues/572. **Any commercial use, including hardware sold with this firmware on
  it, needs a separate written permission from VA3BPF**; the project authors' own commercial consent does not cover
  his part. Radio amateurs who install the firmware themselves are covered. His licence grants **no patent rights**:
  AMBE+2 is DVSI's technology. His licence asks for its full text with every binary copy, and hotspots pass
  `voice.js` on by itself, so `build.sh` puts his whole LICENSE, word for word, at the top of `voice.js` (as `//`
  comments). Thank you, Junqiang!
- The licences apply to `dist/voice.js` only, not to the rest of this project. Everyone's notices and
  licences: [`dist/NOTICE.md`](dist/NOTICE.md), [`dist/COPYING`](dist/COPYING) and
  [`dist/licenses/`](dist/licenses/). The credits are also at the top of `voice.js` itself.
- Built with [`build.sh`](build.sh) (needs git, cmake and Emscripten). After a rebuild, raise
  `PLAYER_DECODER_VERSION` in `src/system/player_decoder.h` so the hotspots fetch the new file. After pushing it,
  purge jsDelivr's copy (`build.sh` prints the command): jsDelivr caches the main branch for up to 12 hours. The
  player checks that a voice.js has every decoder its firmware needs; an older one is skipped (the next source is
  tried) and never handed over to the hotspot, and a complete one replaces an incomplete copy on the hotspot. To test your
  own build, point the player at it in the browser console:
  `localStorage.setItem('voiceUrl', 'http://.../voice.js')` (remove it with `localStorage.removeItem('voiceUrl')`).
- Checked: Codec 2 3200 against the official `c2dec` on the `hts1a` sample, within 2 of 32768; 1600 same
  loudness over time (correlation 0.998, floating point maths in the browser vs. the PC). IMBE: the same
  samples as RadioFoundry's decoder built for the PC (integer code, bit for bit), and speech coded with
  RadioFoundry's encoder comes back with the same loudness over time as the original (correlation 0.955).
  D-Star: the same samples as the PC build (bit for bit); D-Star's silence frame `9E 8D 32 88 26 1A 3F 61 E8`
  decodes with no bit errors to silence (so the byte order is right); speech coded with RadioFoundry's 2400
  encoder comes back with correlation 0.968.
  DMR (AMBE+2): the same samples as dmr-vocoder built for the PC (bit for bit, 1000 frames, some with bit errors);
  20 s of English speech coded with dmr-vocoder's encoder, packed into DMR voice bursts and taken out again the way
  the hotspot does: 999 of 999 frames decoded as voice, loudness over time correlation 0.975.
- `tools/codec2-wasm/` is the older Codec 2-only file, used by firmware from before P25 in the player.
  Keep it until those versions are gone.

Exported functions: Codec 2 `codec2_create`, `codec2_destroy`, `codec2_decode`, `codec2_samples_per_frame`,
`codec2_bytes_per_frame`, `malloc`, `free`; IMBE `imbe_reset`, `imbe_in`, `imbe_out`, `imbe_samples`,
`imbe_decode`; D-Star `dstar_reset`, `dstar_in`, `dstar_out`, `dstar_decode`; DMR `ambe_reset`, `ambe_in`, `ambe_out`, `ambe_decode`.
