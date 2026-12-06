# ATC Radar

A Pebble watchface that looks like an approach radar scope. It centres on the
nearest airport with an ICAO code, draws that airport's runways and the rivers
around it, and tells the time with two radar blips.

Platforms: **emery** (Pebble Time 2) and **gabbro** (Pebble Round 2).

## What it shows

- **Big digital clock** at the top, in B612 Bold, the font Airbus designed
  for cockpit displays (bundled as a custom font, SIL Open Font License).
- **ICAO code** of the nearest aerodrome, under the clock. Until the first
  lookup has worked it shows the lookup status instead (SEARCH, NO GPS,
  NO APT, or a network error such as HTTP 429).
- **Runways** with thresholds, centre lines, extended centre lines and
  designators (e.g. 05R / 23L), to scale.
- **Range rings** every NM. The range (1 to 9 NM) is chosen so all runways fit.
- **Rivers** near the airport, in blue, clipped to the scope.
- **Hour and minute hands** as radar blips with callsigns.
- **Radar sweep** with fading ghost targets: always, never, or for 15 seconds
  after a wrist flick (the default, to save battery).
- Local time and date, UTC, battery, Bluetooth, steps (green once the daily
  goal is reached), heart rate, weather and town.

## Where the data comes from

All lookups run on the phone (PebbleKit JS) and need no API keys.

- **Weather**: the Pebble app's own weather plugin (`Pebble.subscribeToSource`),
  the same weather the Pebble app shows. It pushes updates when the weather
  changes. Temperatures are shown in °C. On an older Pebble app without
  plugins, the watchface falls back to [Open-Meteo](https://open-meteo.com).
- **Nearest airport, runways and rivers**: [OpenStreetMap](https://www.openstreetmap.org)
  through the [Overpass API](https://overpass-api.de). The phone looks again
  only after you have moved 2 km, and the watch keeps the last map, so it
  shows instantly and works without a connection.
- **Town name**: OpenStreetMap Nominatim.

Map data © OpenStreetMap contributors, ODbL.

## Settings

Open the watchface's settings in the Pebble app to choose the sweep mode, how
long targets take to fade, and your daily step goal. (Watchfaces do not get
button presses, so there is no on-watch menu.)

## Code layout

| File | What it does |
| --- | --- |
| `src/c/main.c` | Window, layers, system events, AppMessage inbox |
| `src/c/map.c` | Decodes, stores and draws the airport map (runways, rivers) |
| `src/c/radar.c` | Range rings, sweep, ghost targets, clock hands |
| `src/c/hud.c` | ICAO code, time, date and the status corners |
| `src/c/settings.c` | Settings and last weather, kept in persistent storage |
| `src/c/draw.c` | Dithered lines and fills, status icons |
| `src/pkjs/index.js` | Phone entry point |
| `src/pkjs/airport.js` | Nearest-airport lookup and map building (Overpass) |
| `src/pkjs/geo.js` | Projection, runway extraction, river clipping, byte encoding |
| `src/pkjs/weather.js` | Weather plugin subscription, Open-Meteo fallback |
| `src/pkjs/config.js` | Settings page (Clay) |

The map travels to the watch as compact byte arrays; the format is described
at the top of `src/c/map.c`.

## Build

```sh
uv tool install pebble-tool --python 3.13
pebble sdk install latest
pebble build
node test/geo.test.js   # phone-side logic
```

The GitHub Actions workflow runs the tests and the build on every pull request
and keeps the `.pbw` as an artifact.
