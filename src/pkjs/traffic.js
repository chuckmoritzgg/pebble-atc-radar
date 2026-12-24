// traffic.js — real aircraft around the airport for the radar sweep, from
// community ADS-B feeds (adsb.fi, adsb.lol; free, no key).
//
// The watch asks (REQUEST_TRAFFIC) every 10 s for one minute after a wrist
// flick, and once when the watchface opens; the phone answers with up to
// MAX_TARGETS airborne aircraft inside the scope.
//
// TRAFFIC bytes: count, then per aircraft
//   x, y      int16, tens of metres from the airport (x east, y north)
//   track     uint8, degrees * 256 / 360
//   level     uint16, altitude in hundreds of feet (0 on the ground)
//   callsign  7 chars, NUL padded
var keys = require('message_keys');
var geo = require('./geo');
var messaging = require('./messaging');
var settings = require('./settings');

// Feeds in order. airplanes.live closed its API to non-feeders (403) in
// 2026, and adsb.lol now allows 500 requests a day per address, so adsb.fi
// (no key, about one request a second) comes first and adsb.lol is the
// fallback. A feed that answers 429 is paused for as long as it asks
// (Retry-After / X-RateLimit-Reset), else for a growing wait.
var FEEDS = [
  { name: 'FI',  url: function(lat, lon, nm) { return 'https://opendata.adsb.fi/api/v3/lat/' + lat + '/lon/' + lon + '/dist/' + nm; } },
  { name: 'LOL', url: function(lat, lon, nm) { return 'https://api.adsb.lol/v2/point/' + lat + '/' + lon + '/' + nm; } }
];
var FULL_RADAR_REACH = 1.4;    // a full-screen radar shows more than its range
var MAX_TARGETS = 20;
var MIN_INTERVAL_MS = 8000;    // never ask more often than this (watch asks every 10 s)
var running = 0;            // start time of the running lookup, 0 if none
var lastFetch = 0;
var pausedUntil = {};       // feed name -> time it may be asked again
var fails = {};             // feed name -> failures in a row

// Seconds to wait from a 429 reply's headers, or 0 if it gives none
function retryAfterS(xhr) {
  function h(n) { try { return xhr.getResponseHeader(n); } catch (e) { return null; } }
  var ra = parseInt(h('Retry-After'), 10);
  if (ra > 0) return ra;
  var reset = parseInt(h('X-RateLimit-Reset') || h('x-ratelimit-reset'), 10);
  if (reset > 1e9) return Math.max(0, reset - Date.now() / 1000);   // Unix time
  if (reset > 0) return reset;
  return 0;
}

function pause(feed, seconds) {
  pausedUntil[feed.name] = Date.now() + Math.min(seconds, 24 * 3600) * 1000;
}

// errors: short reasons per feed, e.g. ['FI 429', 'LOL TO']
function fetchFeed(i, lat, lon, radiusNm, callback, errors) {
  errors = errors || [];
  if (i >= FEEDS.length) { callback(null, errors); return; }
  var feed = FEEDS[i];
  if ((pausedUntil[feed.name] || 0) > Date.now()) {
    errors.push(feed.name + ' WAIT');
    fetchFeed(i + 1, lat, lon, radiusNm, callback, errors);
    return;
  }
  var xhr = new XMLHttpRequest();
  var done = false;
  var timer = setTimeout(function() { next('TO'); }, 8000);
  function next(reason) {
    if (done) return;
    done = true;
    clearTimeout(timer);
    console.log('Traffic feed ' + feed.name + ' failed: ' + reason);
    fails[feed.name] = (fails[feed.name] || 0) + 1;
    // A single NET or TO is usually the phone's own connection, so a feed is
    // only paused after three failures in a row: 30 s, 1, 2 ... up to 30 min.
    // Otherwise one blip would lock both feeds out of a 1-minute live window.
    var n = fails[feed.name];
    if (reason !== '429' && n >= 3) pause(feed, Math.min(1800, 30 * Math.pow(2, n - 3)));
    errors.push(feed.name + ' ' + reason);
    fetchFeed(i + 1, lat, lon, radiusNm, callback, errors);
  }
  try { xhr.open('GET', feed.url(lat.toFixed(4), lon.toFixed(4), radiusNm), true); }
  catch (e) { next('OPEN'); return; }
  xhr.onload = function() {
    if (done) return;
    if (xhr.status === 429) {
      var wait = retryAfterS(xhr);
      pause(feed, wait > 0 ? wait : Math.min(3600, 60 * Math.pow(2, fails[feed.name] || 0)));
      next('429');
      return;
    }
    if (xhr.status !== 200) { next(String(xhr.status)); return; }
    try {
      var data = JSON.parse(xhr.responseText);
      done = true;
      clearTimeout(timer);
      fails[feed.name] = 0;
      callback(data.ac || data.aircraft || [], errors);
    } catch (e) { next('BAD'); }
  };
  xhr.onerror = function() { next('NET'); };
  try { xhr.send(); } catch (e) { next('SEND'); }
}

function push16(bytes, v) {
  v = Math.max(-32768, Math.min(32767, Math.round(v))) & 0xFFFF;
  bytes.push(v & 0xFF, (v >> 8) & 0xFF);
}

// Left off the scope: anything reporting "on ground" (taxiing or parked
// aircraft, and the many fitted airport vehicles), and surface vehicles or
// obstacles by ADS-B emitter category (C1 emergency vehicle, C2 service
// vehicle, C3 obstacle) even if they claim an altitude.
function onGround(a) {
  if (a.alt_baro === 'ground') return true;
  return /^C[1-3]$/.test(String(a.category || ''));
}

// aircraft: readsb-style records. Returns the TRAFFIC byte array.
function encode(aircraft, map, reach) {
  var project = geo.projector(map.lat, map.lon);
  var limit = map.rangeNm * geo.M_PER_NM * 1.05 * (reach || 1);
  var list = [];
  (aircraft || []).forEach(function(a) {
    if (typeof a.lat !== 'number' || typeof a.lon !== 'number') return;
    var p = project(a.lat, a.lon);
    var d = Math.sqrt(p.x * p.x + p.y * p.y);
    if (d > limit) return;
    if (onGround(a)) return;
    var alt = Number(a.alt_baro || a.alt_geom || 0);
    var call = String(a.flight || a.r || a.hex || '').trim().toUpperCase().substring(0, 7);
    list.push({ p: p, d: d, track: Number(a.track || a.true_heading || 0), level: Math.max(0, Math.round(alt / 100)), call: call });
  });
  list.sort(function(a, b) { return a.d - b.d; });
  list = list.slice(0, MAX_TARGETS);
  var bytes = [list.length];
  list.forEach(function(t) {
    push16(bytes, t.p.x / 10);
    push16(bytes, t.p.y / 10);
    bytes.push(Math.round(((t.track % 360) + 360) % 360 * 256 / 360) & 0xFF);
    var lv = Math.min(65535, t.level);
    bytes.push(lv & 0xFF, (lv >> 8) & 0xFF);
    for (var i = 0; i < 7; i++) bytes.push(i < t.call.length ? t.call.charCodeAt(i) & 0x7F : 0);
  });
  return bytes;
}

// map: the current airport map ({ lat, lon, rangeNm }).
// A failed lookup shows as a small status on the scope (see errorText);
// a good lookup clears it.
var lastStatus = '';
function status(text) {
  if (text === lastStatus) return;
  lastStatus = text;
  var dict = {};
  dict[keys.AIRPORT_STATUS] = text;
  messaging.send(dict);
}

// Short enough for the scope: "ADSB NET" when every feed failed the same
// way, else each feed and its reason, e.g. "FI 429 LOL TO".
function errorText(errors) {
  var reasons = errors.map(function(e) { return e.split(' ')[1] || '?'; });
  var same = reasons.every(function(r) { return r === reasons[0]; });
  return same ? 'ADSB ' + reasons[0] : errors.join(' ');
}

function request(map) {
  if (!map) return;
  // A lookup that never finished (30 s) must not block the next ones
  if (running && Date.now() - running < 30000) return;
  if (Date.now() - lastFetch < MIN_INTERVAL_MS) return;
  running = lastFetch = Date.now();
  var reach = settings.get().fullRadar ? FULL_RADAR_REACH : 1;
  var radius = Math.min(250, Math.max(5, Math.ceil(map.rangeNm * 1.1 * reach)));
  fetchFeed(0, map.lat, map.lon, radius, function(aircraft, errors) {
    running = 0;
    if (!aircraft) { status(errorText(errors)); return; }
    var dict = {};
    dict[keys.TRAFFIC] = encode(aircraft, map, reach);
    console.log('Traffic: ' + aircraft.length + ' aircraft, ' + dict[keys.TRAFFIC][0] + ' in the scope');
    messaging.send(dict);
    status('');
  });
}

module.exports = { request: request, encode: encode, onGround: onGround, errorText: errorText };
