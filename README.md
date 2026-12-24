# ATC Radar

![ATC Radar on Pebble Time 2 and Pebble Round 2](store/banner-emery.png)

A Pebble watchface that looks like an approach radar scope. It centres on the
nearest airport with an ICAO code, draws that airport's runways and the rivers
around it, and tells the time with two radar blips.

Platforms: **emery** (Pebble Time 2) and **gabbro** (Pebble Round 2).

## What it shows

- **Big digital clock** at the top, in B612 Bold, the font Airbus designed
  for cockpit displays (bundled as a custom font, SIL Open Font License).
- **ICAO code** of the nearest large or medium airport, under the clock
  (NO GPS until the phone has a position fix).
- **Runways** with centre lines, extended centre lines out to 10 NM and designators
  (e.g. 05R / 23L) in small grey type placed so they never overlap, to scale;
  when zoomed out the airport keeps a minimum size.
- **One range circle**. 5 NM by default; set it to Auto (fits the runways), 10, 20
  or 40 NM in the settings.
- **Rivers** near the airport, a smooth rough outline in blue, clipped to the scope.
- **Neighbouring airports** inside the scope, in grey with their ICAO code.
- **Hour and minute hands** as radar blips labelled DLH + hour and KLM + minute
  (can be hidden in the settings).
- **Real aircraft** from live ADS-B data, each with a track vector,
  callsign in large type. A wrist flick makes the traffic live for one
  minute, refreshed every 10 seconds; without a flick nothing is fetched
  (apart from one lookup when the watchface opens), and old targets fade
  from the scope after a few minutes. Traffic on the ground (taxiing or
  parked aircraft and airport vehicles) is left off. The sweep runs always,
  never, or while the traffic is live after a wrist flick (the default, to save
  battery).
- **Full-screen radar** (settings): the map fills the screen behind the clock
  instead of a circle.
- **Dark mode** (settings): a black scope with light text and lines.
- **Quiet Time**: an orange `STBY` pill (a transponder on standby) shows
  below the scope while the watch is silenced.
- **Complications**: four corners and six extra places, each set in the
  settings to the next alarm on the watch, steps (green once
  the daily goal is reached), heart rate, UTC, weather, a person, one of the
  complications chosen in the Pebble app, or any reading of an installed
  [Pebble plugin](https://developer.repebble.com/guides/plugins/preview/).
- **Two people who share their location with you**: a diamond on the scope, or
  an arrow on the rim when they are outside its range. A corner set to a person
  shows their saved place (e.g. Home), or the street or the distance. Two lines
  at the bottom show the place or the address in full. Radar markers and
  address lines can each be turned off, and names hidden. Positions
  older than 45 minutes are dimmed, and leave the scope after a day.
- Local time and date, battery, Bluetooth and town.

## Where the data comes from

All lookups run on the phone (PebbleKit JS) and need no API keys.

- **Weather**: the Pebble app's own weather plugin (`Pebble.subscribeToSource`),
  the same weather the Pebble app shows. It pushes updates when the weather
  changes. Temperatures are shown in °C. On an older Pebble app without
  plugins, the watchface falls back to [Open-Meteo](https://open-meteo.com).
- **Nearest airport and runways**: [OurAirports](https://ourairports.com/data/)
  (public domain), bundled in the app as `src/pkjs/airports_data.js`, so it
  needs no network. Rebuild it with `tools/build_airports.py`.
- **Rivers**: [Natural Earth](https://www.naturalearthdata.com) 1:10m river
  centre lines and its European supplement (public domain), bundled in the
  app as `src/pkjs/rivers_data.js` and smoothed on the phone. A rough outline
  of the larger rivers only, but it needs no network. Rebuild it with
  `tools/build_rivers.py`.
- **Traffic**: [adsb.fi](https://adsb.fi) with [adsb.lol](https://adsb.lol)
  as a fallback, no keys. adsb.lol allows 500 requests a day per address, and
  airplanes.live no longer serves non-feeders. A feed that rate-limits is
  paused as long as it asks. If both fail, the scope shows each feed's error,
  e.g. `ADSB NET` or `FI 429 LOL TO`. A feed is paused only after three
  failures in a row (or as long as a 429 asks).
- **Shared locations**: the
  [Location Sharing](https://github.com/coredevices/pebble-apps/tree/main/location-sharing)
  plugin (`people/location`), which reads Google Maps location sharing.
  Install it from the Pebble app store, turn plugins on in the Pebble app and
  sign in to Google there. The location sharing settings show up only once it
  is installed. The watchface never sees the sign-in, and sends the
  positions only to the watch. The plugin sets how often it refreshes (about
  once a minute); the watch gets a message only when something changed.
- **Town name**: OpenStreetMap Nominatim.

Rivers from Natural Earth (public domain). Traffic data from adsb.fi and adsb.lol.

## Settings

Open the watchface's settings in the Pebble app to choose large or medium
airports, the radar range, dark mode, hiding the hands or the town, what each
corner shows, the two people, the sweep mode and your daily step goal. (Watchfaces do not get
button presses, so there is no on-watch menu.)

## Code layout

| File | What it does |
| --- | --- |
| `src/c/main.c` | Window, layers, system events, AppMessage inbox |
| `src/c/map.c` | Decodes, stores and draws the airport map (runways, rivers) |
| `src/c/radar.c` | Range rings, sweep, live traffic targets, clock hands |
| `src/c/people.c` | Shared locations on the scope |
| `src/c/hud.c` | ICAO code, time, date, battery and Bluetooth |
| `src/c/slots.c` | The configurable places |
| `src/c/settings.c` | Settings and last weather, kept in persistent storage |
| `src/c/draw.c` | Dithered lines and fills, status icons |
| `src/pkjs/index.js` | Phone entry point |
| `src/pkjs/airport.js` | Builds the airport map (bundled runways and rivers) |
| `src/pkjs/rivers.js` | Bundled river outlines near an airport, smoothed |
| `src/pkjs/airports.js` | Nearest airport from the bundled list |
| `src/pkjs/traffic.js` | Live ADS-B traffic for the sweep |
| `src/pkjs/geo.js` | Projection, runway extraction, river clipping, byte encoding |
| `src/pkjs/weather.js` | Weather plugin subscription, Open-Meteo fallback |
| `src/pkjs/complications.js` | Plugin subscriptions that fill the corners |
| `src/pkjs/people.js` | Picks the two people; distances, scope positions |
| `src/pkjs/config.js` | Settings page (Clay) |

The map travels to the watch as compact byte arrays; the format is described
at the top of `src/c/map.c`.

## Store listing

`store/` holds what the Pebble app store listing uses: the description, the
release notes, a 720 x 320 banner and five screenshots per watch. The
screenshots are from the emulator, with made-up people, aircraft and readings.

## Build

```sh
uv tool install pebble-tool --python 3.13
pebble sdk install latest
pebble build
node test/geo.test.js && node test/complications.test.js   # phone-side logic
```

The GitHub Actions workflow runs the tests and the build on every pull request
and keeps the `.pbw` as an artifact.
