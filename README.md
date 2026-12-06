# ATC Radar

A Pebble watchface that looks like an approach radar scope. It centres on the
nearest airport with an ICAO code, draws that airport's runways and the rivers
around it, and tells the time with two radar blips.

Platforms: **emery** (Pebble Time 2) and **gabbro** (Pebble Round 2).

## What it shows

- **Big digital clock** at the top, in B612 Bold, the font Airbus designed
  for cockpit displays (bundled as a custom font, SIL Open Font License).
- **ICAO code** of the nearest large or medium airport, under the clock
  (NO GPS until the phone has a position fix).
- **Runways** with centre lines, extended centre lines and designators
  (e.g. 05R / 23L) in small grey type placed so they never overlap, to scale;
  when zoomed out the airport keeps a minimum size.
- **Range rings**. The range fits the runways automatically, or is set to
  5, 10, 20 or 40 NM in the settings.
- **Rivers** near the airport, in blue, clipped to the scope.
- **Hour and minute hands** as radar blips labelled DLH + hour and KLM + minute.
- **Real aircraft** from live ADS-B data, always shown, each with a track
  vector, callsign and flight level. Refreshed every minute, or every 10
  seconds while the radar sweep runs. The sweep runs always, never, or for
  15 seconds after a wrist flick (the default, to save battery).
- Local time and date, UTC, battery, Bluetooth, steps (green once the daily
  goal is reached), heart rate, weather and town.

## Where the data comes from

All lookups run on the phone (PebbleKit JS) and need no API keys.

- **Weather**: the Pebble app's own weather plugin (`Pebble.subscribeToSource`),
  the same weather the Pebble app shows. It pushes updates when the weather
  changes. Temperatures are shown in °C. On an older Pebble app without
  plugins, the watchface falls back to [Open-Meteo](https://open-meteo.com).
- **Nearest airport and runways**: [OurAirports](https://ourairports.com/data/)
  (public domain), bundled in the app as `src/pkjs/airports_data.js`, so it
  needs no network. Rebuild it with `tools/build_airports.py`.
- **Rivers**: [OpenStreetMap](https://www.openstreetmap.org) through the
  [Overpass API](https://overpass-api.de), fetched in one request per airport
  and then kept on the phone for good. If Overpass refuses (it rate-limits
  busy shared IPs, which mobile networks often are), the watch shows the
  reason, e.g. `RIV RATE LIMIT 5m`, and retries with a growing wait
  (5, 10, 20 ... up to 120 minutes). The watch keeps the last map.
- **Traffic**: [adsb.lol](https://adsb.lol) with
  [airplanes.live](https://airplanes.live) as a fallback.
- **Town name**: OpenStreetMap Nominatim.

River data © OpenStreetMap contributors, ODbL. Traffic data from adsb.lol (ODbL).

## Settings

Open the watchface's settings in the Pebble app to choose large or medium
airports, the radar range, the sweep mode and your daily step goal. (Watchfaces do not get
button presses, so there is no on-watch menu.)

## Code layout

| File | What it does |
| --- | --- |
| `src/c/main.c` | Window, layers, system events, AppMessage inbox |
| `src/c/map.c` | Decodes, stores and draws the airport map (runways, rivers) |
| `src/c/radar.c` | Range rings, sweep, live traffic targets, clock hands |
| `src/c/hud.c` | ICAO code, time, date and the status corners |
| `src/c/settings.c` | Settings and last weather, kept in persistent storage |
| `src/c/draw.c` | Dithered lines and fills, status icons |
| `src/pkjs/index.js` | Phone entry point |
| `src/pkjs/airport.js` | Builds the airport map (bundled runways, OSM rivers) |
| `src/pkjs/airports.js` | Nearest airport from the bundled list |
| `src/pkjs/traffic.js` | Live ADS-B traffic for the sweep |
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
