#!/usr/bin/env node
/*
 * ESP32 MMDVM Hotspot
 * Copyright (c) 2025-2026 PD2EMC and PD8JO
 *
 * Amateur Radio Non-Commercial License: free for licensed radio amateurs,
 * no commercial use without the written consent of the authors.
 * See LICENSE in the project root:
 * https://github.com/javastraat/esp32_mmdvm_hotspot
 */

// hotspot-listen: the hotspot's web player as a sound stream for VLC (or any player that plays WAV over http).
// Polls /api/voice like the player page, decodes with the same voice.js (tools/voice-wasm/dist), and serves
// 8 kHz 16-bit mono WAV: http://localhost:8000/ . Between calls it sends silence, so the stream keeps running.
// The caller goes along as ICY metadata (StreamTitle, like internet radio): VLC shows it as "Now Playing".
// Needs Node 18 or newer, nothing to install.
//
//   node hotspot-listen.js 192.168.2.112                    then open http://localhost:8000/ in VLC
//   node hotspot-listen.js 192.168.2.112 --stdout | vlc -   straight into VLC, no web server
//
// Options: --port 8000, --lan (also for other devices on the network), --user U --pass P (log in; this logs
// the browser out: the hotspot has one login), --cookie TOKEN (the browser's session cookie instead),
// --decoder path/to/voice.js. HOTSPOT_USER / HOTSPOT_PASS / HOTSPOT_COOKIE work too.
// The AMBE+2 decoder (DMR, YSF DN, NXDN) is VA3BPF's: amateur radio use only.
'use strict';
const fs = require('fs'), path = require('path'), vm = require('vm'), net = require('net');

const args = process.argv.slice(2), opt = {};
for (let i = 0; i < args.length; i++) {
  const a = args[i];
  if (a === '--stdout' || a === '--lan') opt[a.slice(2)] = true;
  else if (a.startsWith('--')) opt[a.slice(2)] = args[++i];
  else opt.host = a;
}
if (!opt.host) { console.error('Usage: node hotspot-listen.js <hotspot ip or name> [--stdout] [--port 8000] [--lan] [--user U --pass P | --cookie TOKEN]'); process.exit(1); }
const BASE = /^https?:\/\//.test(opt.host) ? opt.host.replace(/\/$/, '') : 'http://' + opt.host;
const PORT = +(opt.port || 8000), USER = opt.user || process.env.HOTSPOT_USER, PASS = opt.pass || process.env.HOTSPOT_PASS;
let cookie = opt.cookie || process.env.HOTSPOT_COOKIE || '';
if (cookie && !cookie.includes('=')) cookie = 'session=' + cookie;
const log = (...m) => console.error('[listen]', ...m);   // stderr: stdout may carry the sound

// ---- The decoder: voice.js in a small browser-like sandbox
const RATE = 8000, PIECE = 320, PREBUFFER = 0.35 * RATE;   // 40 ms pieces, 350 ms cushion (like the player)
const CODEC = { C2_3200: 1, C2_1600: 2, IMBE: 3, DSTAR: 4, AMBE2: 5 }, C2_MODE = { 1: 0, 2: 2 };
async function loadDecoder() {
  const file = opt.decoder || path.join(__dirname, '..', 'voice-wasm', 'dist', 'voice.js');
  const ctx = { console, WebAssembly, TextDecoder, URL, setTimeout, clearTimeout, performance,
                location: { href: 'http://x/' }, self: {}, window: {}, navigator: {},
                document: { currentScript: { src: 'http://x/voice.js' } } };
  ctx.globalThis = ctx; vm.createContext(ctx);
  vm.runInContext(fs.readFileSync(file, 'utf8') + '\n;this.__f = VoiceModule;', ctx);
  const m = await ctx.__f();
  m.c2In = m._malloc(16); m.c2Out = m._malloc(640); m.c2 = {};
  return m;
}
let dec, lastMs = {};
function fresh(kind, reset) {          // P25 / D-Star / AMBE+2 predict from the frame before: afresh per call
  if (Date.now() - (lastMs[kind] || 0) > 1000) reset();
  lastMs[kind] = Date.now();
}
function pcmOut(ptr, n, out, at) { const p = new Int16Array(dec.HEAPU8.buffer, ptr, n); out.set(p, at); }
function decode(codec, hex) {
  const b = Buffer.from(hex, 'hex');
  if (codec === CODEC.IMBE) {
    if (b.length !== 11) return null;
    fresh('imbe', () => dec._imbe_reset());
    dec.HEAPU8.set(b, dec._imbe_in()); dec._imbe_decode(0);
    const out = new Int16Array(dec._imbe_samples()); pcmOut(dec._imbe_out(), out.length, out, 0); return out;
  }
  if (codec === CODEC.DSTAR) {
    if (b.length !== 9) return null;
    fresh('dstar', () => dec._dstar_reset());
    dec.HEAPU8.set(b, dec._dstar_in()); dec._dstar_decode();
    const out = new Int16Array(160); pcmOut(dec._dstar_out(), 160, out, 0); return out;
  }
  if (codec === CODEC.AMBE2) {
    const n = b.length / 9; if (!n || n % 1) return null;
    fresh('ambe', () => dec._ambe_reset());
    const out = new Int16Array(n * 160);
    for (let k = 0; k < n; k++) { dec.HEAPU8.set(b.subarray(k * 9, k * 9 + 9), dec._ambe_in()); dec._ambe_decode(); pcmOut(dec._ambe_out(), 160, out, k * 160); }
    return out;
  }
  if (C2_MODE[codec] === undefined) return null;
  const st = dec.c2[codec] || (dec.c2[codec] = dec._codec2_create(C2_MODE[codec]));
  const nb = dec._codec2_bytes_per_frame(st), ns = dec._codec2_samples_per_frame(st), n = Math.floor(b.length / nb);
  const out = new Int16Array(n * ns);
  for (let k = 0; k < n; k++) { dec.HEAPU8.set(b.subarray(k * nb, k * nb + nb), dec.c2In); dec._codec2_decode(st, dec.c2Out, dec.c2In); pcmOut(dec.c2Out, ns, out, k * ns); }
  return out;
}

// ---- Polling the hotspot
let seq = 0, queue = [], queued = 0, lastFrameMs = 0, warned = false, loginMs = 0;
async function login() {
  if (!USER) return false;
  if (loginMs && Date.now() - loginMs < 60000) return true;   // logged out again (the browser?): not in a loop
  if (loginMs) log('Logged out by another login (the browser? use --cookie to share its login); logging in again');
  loginMs = Date.now();
  const r = await fetch(BASE + '/api/login', { method: 'POST', body: new URLSearchParams({ user: USER, pass: PASS || '' }) });
  if (!r.ok) { log('Login failed: ' + (await r.text())); process.exit(1); }
  cookie = (r.headers.get('set-cookie') || '').split(';')[0];
  log('Logged in (the browser on the hotspot is logged out now)');
  return true;
}
// The caller, from the same place as the player's: callsign - name · route, and whether it is live
let title = 'Waiting for a call';
async function caller() {
  try {
    const r = await fetch(BASE + '/api/dmr-activity', { headers: cookie ? { Cookie: cookie } : {} });
    if (!r.ok) return;
    const d = await r.json(), live = !!d.active, cur = live ? d.current : (d.history && d.history[0]);
    if (!cur) return;
    const XN = { ysf2dmr: 'C4FM > DMR', dmr2ysf: 'DMR > YSF', nxdn2dmr: 'NXDN > DMR', dmr2nxdn: 'DMR > NXDN' };
    const mode = cur.mode || 'dmr';
    const route = mode !== 'dmr' ? (XN[mode] || mode.toUpperCase()) + ' ' + (cur.dest || '')
                                 : (cur.group ? 'TG ' : 'PRIV ') + (cur.tg || '') + ' · DMR';
    const t = (cur.callsign || '?') + (cur.name ? ' - ' + cur.name : '') + ' · ' + route.trim() +
              (live ? ' · ON AIR' : (cur.time ? ' · last heard ' + cur.time.substring(0, 5) : ''));
    if (t !== title) { title = t; log(t); }
  } catch (e) {}
}
// ICY: after every ICY_EVERY bytes of sound one length byte (x 16) and "StreamTitle='...';", padded with zeros
const ICY_EVERY = 8000;                                    // 0.5 s of sound
function icyBlock() {
  const t = Buffer.from("StreamTitle='" + title.replace(/'/g, '`') + "';", 'utf8').subarray(0, 255 * 16);
  const n = Math.ceil(t.length / 16), b = Buffer.alloc(1 + n * 16);
  b[0] = n; t.copy(b, 1);
  return b;
}
function send(l, piece) {
  if (!l.icy) return l.out.write(piece);
  let at = 0;
  while (at < piece.length) {
    const take = Math.min(l.left, piece.length - at);
    l.out.write(piece.subarray(at, at + take)); at += take; l.left -= take;
    if (!l.left) { l.out.write(icyBlock()); l.left = ICY_EVERY; }
  }
}

async function poll() {
  try {
    const r = await fetch(BASE + '/api/voice?since=' + seq, { headers: cookie ? { Cookie: cookie } : {} });
    if (r.status === 401) {
      if (await login()) return;
      log('The hotspot wants a login: add --user and --pass, or --cookie with the browser\'s session cookie'); process.exit(1);
    }
    const j = await r.json();
    if (j.err && !warned) { log('Hotspot: ' + j.err); warned = true; }
    if (seq && j.seq < seq) seq = 0;                       // the hotspot restarted
    for (const f of j.f || []) {
      const pcm = decode(f[1], f[2]);
      if (pcm && pcm.length) { queue.push(pcm); queued += pcm.length; lastFrameMs = Date.now(); }
    }
    seq = j.seq;
  } catch (e) { if (!warned) log('Cannot reach ' + BASE + ': ' + e.message); warned = true; return; }
  warned = false;
}

// ---- The sound clock: a 40 ms piece every 40 ms, voice when there is enough, else silence
let started = false;
function nextPiece() {
  const out = new Int16Array(PIECE);
  if (!started && (queued >= PREBUFFER || (queued && Date.now() - lastFrameMs > 300))) started = true;
  if (started) {
    let at = 0;
    while (at < PIECE && queue.length) {
      const q = queue[0], take = Math.min(q.length, PIECE - at);
      out.set(q.subarray(0, take), at); at += take; queued -= take;
      if (take === q.length) queue.shift(); else queue[0] = q.subarray(take);
    }
    if (!queued) started = false;                          // ran dry: buffer again before the next words
  }
  return Buffer.from(out.buffer);
}
function wavHeader() {                                     // a "very long" WAV: players stream it as it comes
  const h = Buffer.alloc(44), big = 0x7ffff000;
  h.write('RIFF', 0); h.writeUInt32LE(big + 36, 4); h.write('WAVEfmt ', 8);
  h.writeUInt32LE(16, 16); h.writeUInt16LE(1, 20); h.writeUInt16LE(1, 22); h.writeUInt32LE(RATE, 24);
  h.writeUInt32LE(RATE * 2, 28); h.writeUInt16LE(2, 32); h.writeUInt16LE(16, 34); h.write('data', 36); h.writeUInt32LE(big, 40);
  return h;
}

(async () => {
  dec = await loadDecoder();
  if (!dec._ambe_decode) log('This voice.js has no AMBE+2: DMR / YSF DN / NXDN stay silent');
  const listeners = new Set();
  if (opt.stdout) {
    process.stdout.on('error', () => process.exit(0));    // the player closed
    process.stdout.write(wavHeader()); listeners.add({ out: process.stdout });
  } else {
    // Plain HTTP/1.0 like internet radio servers: no chunks, so the ICY counting is on the bytes as sent
    net.createServer(sock => {
      let req = '';
      sock.on('error', () => {});
      sock.on('data', d => {
        if (req === null) return;
        req += d.toString('latin1');
        if (!req.includes('\r\n\r\n')) { if (req.length > 8192) sock.destroy(); return; }
        const l = { out: sock, icy: /^icy-metadata:\s*1/im.test(req), left: ICY_EVERY };
        req = null;
        sock.write('HTTP/1.0 200 OK\r\nContent-Type: audio/wav\r\nCache-Control: no-store\r\nConnection: close\r\n' +
                   'icy-name: ESP32 MMDVM Hotspot\r\n' + (l.icy ? 'icy-metaint: ' + ICY_EVERY + '\r\n' : '') + '\r\n');
        listeners.add(l); send(l, wavHeader());              // the WAV header counts as sound too
        log('Listener connected (' + listeners.size + (l.icy ? ', with the caller as title' : '') + ')');
        sock.on('close', () => { listeners.delete(l); log('Listener left (' + listeners.size + ')'); });
      });
    }).listen(PORT, opt.lan ? '0.0.0.0' : '127.0.0.1', () =>
      log('Open http://' + (opt.lan ? '<this computer>' : 'localhost') + ':' + PORT + '/ in VLC (Media > Open Network Stream)'));
  }
  log('Listening to ' + BASE);
  setInterval(caller, 1000);
  let busy = false;
  setInterval(() => { if (!busy) { busy = true; poll().finally(() => { busy = false; }); } }, 250);
  const t0 = Date.now(); let sent = 0;                    // pieces by the clock, not by the timer (no drift)
  setInterval(() => {
    while ((sent + 1) * PIECE * 1000 / RATE <= Date.now() - t0) {
      const piece = nextPiece(); sent++;
      for (const l of listeners) send(l, piece);
    }
  }, 20);
})().catch(e => { log(e.message); process.exit(1); });
