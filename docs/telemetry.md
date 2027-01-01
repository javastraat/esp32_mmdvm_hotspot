# Usage report and public numbers

An **optional** report, **off by default**, that shows which versions, boards and modes are in use. The switch is on the
**Firmware** page of the hotspot. The server, `https://hotspot.moretes.com`, is run by Fernando (PU2TQF, @fernandofatech), who
also uses it for the Community Edition. The numbers of each firmware are kept apart.

## What a hotspot sends

One HTTPS request about every 6 hours, only when the radio is quiet:

```json
{"id":"0f3c...32 random hex digits","fw":"original","v":"20261229_ESP32","board":"eth-elite","up":21600,
 "reset":"POWERON","heap":91234,"rssi":-61,"modes":["DMR"],"nets":["BrandMeister"]}
```

With the second switch ("show my callsign on the public map", also off by default) it adds
`"map":{"call":"PD0XYZ","lat":52.4,"lon":4.9}`, rounded to 0.1 degree (about 10 km) on the hotspot itself.

Never sent: DMR ID, Wi-Fi names, passwords, keys, the name of a private server.

## What the server keeps

- The last report of each ID, and the country, region, city and provider the connection comes from. **The IP address is not
  stored.** An anonymous hotspot shows on the map as a dot in the centre of that city, without a name.
- A record disappears 90 days after its last report. Switching the report off deletes it at once (`POST /v1/forget`), and
  the hotspot throws away its ID.
- Counters without an ID (installs and updates per version, board and day) stay.

## API

| Request | Body | Answer |
|---|---|---|
| `POST /v1/ping` | the report above; only `id` is required (16 to 32 hex digits) | `{"ok":true,"next":21600}` |
| `POST /v1/forget` | `{"id":"..."}` | `{"ok":true}` |
| `GET /v1/map` | none | the public numbers, no key needed, refreshed every 5 minutes, usable from any website (CORS `*`) |

`GET /v1/map` has the numbers of all firmwares together, and per firmware in `by_firmware`: `original` (this project),
`ce` (Community Edition) and `mod` (modified copies).

```json
"by_firmware": {"original": {"active_24h": 0, "active_7d": 0, "countries_7d": 0, "on_map": 0,
  "versions": {}, "boards": {}, "countries": {}, "modes": {}, "networks": {}}}
```

The lists count the hotspots of the last 7 days. `points` are the dots of the map: `lat`, `lon`, `n` (hotspots), `calls`
(only who chose to show it), `cc`, `city`, and `fw`, for example `{"original": 2, "ce": 1}`.

## On your own web page

```html
<p><b id="hs-week">...</b> hotspots in use this week, <b id="hs-lands">...</b> countries</p>
<ul id="hs-versions"></ul>
<script>
fetch('https://hotspot.moretes.com/v1/map').then(r => r.json()).then(d => {
  const o = d.by_firmware.original;
  document.getElementById('hs-week').textContent = o.active_7d;
  document.getElementById('hs-lands').textContent = o.countries_7d;
  for (const [version, n] of Object.entries(o.versions)) {
    const li = document.createElement('li');
    li.textContent = version + ': ' + n;
    document.getElementById('hs-versions').append(li);
  }
});
</script>
```

Dots for a Leaflet map: `d.points.filter(p => p.fw.original)`.
