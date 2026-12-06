// traffic.js — real aircraft around the airport for the radar sweep, from
// community ADS-B feeds (adsb.lol, airplanes.live; free, no key, ODbL).
//
// The watch asks (REQUEST_TRAFFIC) while the sweep is showing; the phone
// answers with up to MAX_TARGETS aircraft inside the scope.
//
// TRAFFIC bytes: count, then per aircraft
//   x, y      int16, tens of metres from the airport (x east, y north)
//   track     uint8, degrees * 256 / 360
//   level     uint16, altitude in hundreds of feet (0 on the ground)
//   callsign  7 chars, NUL padded
var keys = require('message_keys');
var geo = require('./geo');
var messaging = require('./messaging');

var FEEDS = [
  'https://api.adsb.lol/v2/point/',
  'https://api.airplanes.live/v2/point/'
];
var MAX_TARGETS = 20;
var running = 0;            // start time of the running lookup, 0 if none

function fetchFeed(i, lat, lon, radiusNm, callback) {
  if (i >= FEEDS.length) { callback(null); return; }
  var xhr = new XMLHttpRequest();
  var done = false;
  var timer = setTimeout(function() { next('timeout'); }, 8000);
  function next(reason) {
    if (done) return;
    done = true;
    clearTimeout(timer);
    console.log('Traffic feed ' + FEEDS[i] + ' failed: ' + reason);
    fetchFeed(i + 1, lat, lon, radiusNm, callback);
  }
  try { xhr.open('GET', FEEDS[i] + lat.toFixed(4) + '/' + lon.toFixed(4) + '/' + radiusNm, true); }
  catch (e) { next('open: ' + e.message); return; }
  xhr.onload = function() {
    if (done) return;
    if (xhr.status !== 200) { next('HTTP ' + xhr.status); return; }
    try {
      var data = JSON.parse(xhr.responseText);
      done = true;
      clearTimeout(timer);
      callback(data.ac || data.aircraft || []);
    } catch (e) { next('bad data'); }
  };
  xhr.onerror = function() { next('network error'); };
  try { xhr.send(); } catch (e) { next('send: ' + e.message); }
}

function push16(bytes, v) {
  v = Math.max(-32768, Math.min(32767, Math.round(v))) & 0xFFFF;
  bytes.push(v & 0xFF, (v >> 8) & 0xFF);
}

// aircraft: readsb-style records. Returns the TRAFFIC byte array.
function encode(aircraft, map) {
  var project = geo.projector(map.lat, map.lon);
  var limit = map.rangeNm * geo.M_PER_NM * 1.05;
  var list = [];
  (aircraft || []).forEach(function(a) {
    if (typeof a.lat !== 'number' || typeof a.lon !== 'number') return;
    var p = project(a.lat, a.lon);
    var d = Math.sqrt(p.x * p.x + p.y * p.y);
    if (d > limit) return;
    var alt = a.alt_baro === 'ground' ? 0 : Number(a.alt_baro || a.alt_geom || 0);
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
// A failed lookup shows as a small status on the scope ("ADSB ERR"); a
// good one clears it.
var lastStatus = '';
function status(text) {
  if (text === lastStatus) return;
  lastStatus = text;
  var dict = {};
  dict[keys.AIRPORT_STATUS] = text;
  messaging.send(dict);
}

function request(map) {
  if (!map) return;
  // A lookup that never finished (30 s) must not block the next ones
  if (running && Date.now() - running < 30000) return;
  running = Date.now();
  var radius = Math.min(250, Math.max(5, Math.ceil(map.rangeNm * 1.1)));
  fetchFeed(0, map.lat, map.lon, radius, function(aircraft) {
    running = 0;
    if (!aircraft) { status('ADSB ERR'); return; }
    var dict = {};
    dict[keys.TRAFFIC] = encode(aircraft, map);
    console.log('Traffic: ' + aircraft.length + ' aircraft, ' + dict[keys.TRAFFIC][0] + ' in the scope');
    messaging.send(dict);
    status('');
  });
}

module.exports = { request: request, encode: encode };
