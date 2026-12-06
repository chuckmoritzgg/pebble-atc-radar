// airport.js — the nearest airport and its map for the watch.
//
// The airport and its runways come from the bundled OurAirports list, so the
// ICAO code and runways appear without any network lookup. Rivers come from
// OpenStreetMap (Overpass API) and are added when that lookup works.
var keys = require('message_keys');
var geo = require('./geo');
var airports = require('./airports');
var messaging = require('./messaging');
var settings = require('./settings');

var OVERPASS_URLS = [
  'https://overpass-api.de/api/interpreter',
  'https://overpass.private.coffee/api/interpreter',
  'https://overpass.kumi.systems/api/interpreter'
];
var MOVE_THRESHOLD_M = 2000;              // look again after moving 2 km
var RIVER_BYTES_MAX  = 560;               // keeps the map message under 1 KB
var CACHE_KEY        = 'atc-radar-airport-v2';
var SCOPE_RADIUS_PX  = 72;                // RADAR_R_MAX in src/c/layout.h

var lastError = '';
var lookupRunning = false;

function sendStatus(text) {
  var dict = {};
  dict[keys.AIRPORT_STATUS] = text;
  messaging.send(dict);
}

// GET, so no request body is needed (some phone JS runtimes drop it).
function overpass(query, callback, urlIndex) {
  urlIndex = urlIndex || 0;
  var url = OVERPASS_URLS[urlIndex] + '?data=' + encodeURIComponent(query);
  var xhr = new XMLHttpRequest();
  var done = false;
  var timer = setTimeout(function() { fail('TIMEOUT'); }, 40000);
  function fail(reason) {
    if (done) return;
    done = true;
    clearTimeout(timer);
    console.log('Overpass ' + OVERPASS_URLS[urlIndex] + ' failed: ' + reason);
    lastError = reason;
    if (urlIndex + 1 < OVERPASS_URLS.length) overpass(query, callback, urlIndex + 1);
    else callback(null);
  }
  xhr.open('GET', url, true);
  xhr.onload = function() {
    if (done) return;
    if (xhr.status === 429) { fail('RATE LIMIT'); return; }
    if (xhr.status === 504) { fail('BUSY'); return; }
    if (xhr.status !== 200) { fail('HTTP ' + xhr.status); return; }
    var data;
    console.log('Overpass reply: ' + (xhr.responseText || '').length + ' chars');
    try { data = JSON.parse(xhr.responseText); }
    catch (e) {
      var txt = String(xhr.responseText || '');
      console.log('Overpass reply was not JSON (' + txt.length + ' chars): ' + txt.substring(0, 400));
      // Overpass answers an overloaded or rate-limited request with a short
      // HTML page; name it so the watch can show what happened.
      if (/rate_limited|Too Many Requests/i.test(txt)) fail('RATE LIMIT');
      else if (/timeout|too busy/i.test(txt)) fail('BUSY');
      else fail('BAD ' + txt.length + ' ' + txt.replace(/\s/g, '').substring(0, 1));
      return;
    }
    if (data && data.remark && /error/i.test(data.remark)) { fail('OVP ERR'); return; }
    done = true;
    clearTimeout(timer);
    callback(data);
  };
  xhr.onerror = function() { fail('NET ERR'); };
  xhr.send();
}

function bboxAround(lat, lon, halfM) {
  var dLat = halfM / 111195, dLon = halfM / (111195 * Math.cos(lat * Math.PI / 180));
  return [lat - dLat, lon - dLon, lat + dLat, lon + dLon].map(function(v) { return v.toFixed(5); }).join(',');
}

// Rivers: one small request per airport. Overpass rate-limits busy IP
// addresses (phones on mobile networks often share one), so the result is
// kept on the phone for good, and failed lookups back off. "skel" drops the
// tags (the Rhine carries its name in dozens of languages).
var RIVER_CACHE_KEY = 'atc-radar-rivers-v1';

function riverQuery(ad, halfM) {
  var b = bboxAround(ad.lat, ad.lon, halfM);
  return '[out:json][timeout:25];way["waterway"="river"](' + b + ');out skel geom(' + b + ');';
}

function riverHalfM(rangeNm) {
  return Math.max(3000, rangeNm * geo.M_PER_NM * 1.05);    // just covers the scope circle
}

function loadRiverCache() {
  try { return JSON.parse(localStorage.getItem(RIVER_CACHE_KEY)) || {}; } catch (e) { return {}; }
}

// Lines for an airport if cached for at least this radius, else null.
function cachedRivers(icao, halfM) {
  var c = loadRiverCache()[icao];
  if (!c || c.halfM < halfM) return null;
  return c.lines.map(function(l) { return l.map(function(p) { return { x: p[0], y: p[1] }; }); });
}

function storeRivers(icao, halfM, lines) {
  var all = loadRiverCache();
  // Light simplification (10 m) so many airports fit in phone storage
  all[icao] = { halfM: halfM, lines: lines.map(function(l) {
    return geo.simplify(l, 10).map(function(p) { return [Math.round(p.x), Math.round(p.y)]; });
  }) };
  try { localStorage.setItem(RIVER_CACHE_KEY, JSON.stringify(all)); }
  catch (e) { console.log('Could not cache rivers: ' + e.message); }
}

// callback(lines) or callback(null) on failure
function fetchRivers(ad, rangeNm, callback) {
  var halfM = riverHalfM(rangeNm);
  var cached = cachedRivers(ad.icao, halfM);
  if (cached) { callback(cached); return; }
  overpass(riverQuery(ad, halfM), function(res) {
    if (!res) { callback(null); return; }
    var lines = riversFrom(ad, res.elements);
    storeRivers(ad.icao, halfM, lines);
    callback(lines);
  });
}

// Minutes to wait before retrying after n failed river lookups
function riverBackoffMs(n) {
  return Math.min(120, 5 * Math.pow(2, Math.max(0, n - 1))) * 60 * 1000;
}

// Fallback when the bundled list has no runway positions for an airport.
function runwayQuery(ad) {
  return '[out:json][timeout:25];way["aeroway"="runway"](around:4000,' + ad.lat + ',' + ad.lon + ');out geom;';
}

function riversFrom(ad, elements) {
  var project = geo.projector(ad.lat, ad.lon);
  return (elements || []).filter(function(el) {
    return el.type === 'way' && el.geometry;
  }).map(function(el) {
    return el.geometry.filter(function(g) { return g; }).map(function(g) { return project(g.lat, g.lon); });
  });
}

function runwaysFromOsm(ad, elements) {
  var project = geo.projector(ad.lat, ad.lon);
  var out = [];
  (elements || []).forEach(function(el) {
    if (el.type !== 'way' || !el.tags || el.tags.aeroway !== 'runway') return;
    var r = geo.runwayFromWay(el, project);
    if (r) out.push(r);
  });
  return out;
}

function sortRunways(runways) {
  function len(r) { return Math.sqrt(Math.pow(r.b.x - r.a.x, 2) + Math.pow(r.b.y - r.a.y, 2)); }
  return runways.slice().sort(function(a, b) { return len(b) - len(a); });
}

// The map the watch draws. riverLines: projected river polylines or [].
function buildMap(ad, runways, riverLines, rangeSetting) {
  runways = sortRunways(runways);
  var rangeNm = Math.max(geo.rangeForRunways(runways), rangeSetting || 0);
  return {
    icao: ad.icao,
    lat: ad.lat,
    lon: ad.lon,
    rangeNm: rangeNm,
    runways: geo.encodeRunways(runways),
    rivers: geo.encodeRivers(riverLines, rangeNm, SCOPE_RADIUS_PX, RIVER_BYTES_MAX)
  };
}

function sendMap(map) {
  var dict = {};
  dict[keys.AIRPORT_ICAO]  = map.icao;
  dict[keys.AIRPORT_RANGE] = map.rangeNm;
  dict[keys.RUNWAYS]       = map.runways;
  dict[keys.RIVERS]        = map.rivers;
  messaging.send(dict);
}

function loadCache() {
  try { return JSON.parse(localStorage.getItem(CACHE_KEY)); }
  catch (e) { return null; }
}

function saveCache(entry) {
  try { localStorage.setItem(CACHE_KEY, JSON.stringify(entry)); }
  catch (e) { console.log('Could not cache airport: ' + e.message); }
}

function currentMap() {
  var c = loadCache();
  return c && c.map ? c.map : null;
}

function addRivers(entry, ad, runways, rangeSetting) {
  fetchRivers(ad, entry.map.rangeNm, function(lines) {
    lookupRunning = false;
    if (!lines) {
      entry.riversOk = false;
      entry.riverFails = (entry.riverFails || 0) + 1;
      entry.riverTry = Date.now();
      saveCache(entry);
      var wait = Math.round(riverBackoffMs(entry.riverFails) / 60000);
      sendStatus('RIV ' + lastError + ' ' + wait + 'm');   // shown small on the scope
      return;
    }
    console.log('Rivers: ' + lines.length + ' ways');
    entry.map = buildMap(ad, runways, lines, rangeSetting);
    entry.riversOk = true;
    entry.riverFails = 0;
    saveCache(entry);
    sendMap(entry.map);
    sendStatus(lines.length ? '' : 'NO RIVER');
  });
}

// pos: { lat, lon }. force: rebuild even if the cached map still fits.
function update(pos, force) {
  if (lookupRunning) return;
  var s = settings.get();
  var key = s.airportTypes + '/' + s.rangeNm;
  var cache = loadCache();
  var near = cache && cache.map && cache.key === key &&
             geo.distanceM(pos.lat, pos.lon, cache.lat, cache.lon) < MOVE_THRESHOLD_M;
  var riversDue = cache && !cache.riversOk &&
                  (Date.now() - (cache.riverTry || 0)) > riverBackoffMs(cache.riverFails || 1);
  if (near && !force && !riversDue) return;

  var ad = airports.nearest(pos.lat, pos.lon, s.airportTypes);
  if (!ad) { sendStatus('NO APT'); return; }

  var sameAirport = cache && cache.map && cache.key === key && cache.map.icao === ad.icao;
  if (sameAirport && !force && (cache.riversOk || !riversDue)) {
    cache.lat = pos.lat; cache.lon = pos.lon;
    saveCache(cache);
    return;
  }

  console.log('Nearest airport ' + ad.icao + ', ' + Math.round(ad.distanceM / 1000) + ' km away');
  lookupRunning = true;
  function withRunways(runways) {
    // Send the airport and runways now; rivers follow when Overpass answers.
    var entry = { key: key, lat: pos.lat, lon: pos.lon, map: buildMap(ad, runways, [], s.rangeNm), riversOk: false,
                  riverFails: sameAirport ? (cache.riverFails || 0) : 0 };
    saveCache(entry);
    sendMap(entry.map);
    addRivers(entry, ad, runways, s.rangeNm);
  }
  var bundled = airports.runways(ad);
  if (bundled.length) {
    withRunways(bundled);
  } else {
    overpass(runwayQuery(ad), function(res) {
      withRunways(res ? runwaysFromOsm(ad, res.elements) : []);
    });
  }
}

function resendCached() {
  var map = currentMap();
  if (map) sendMap(map);
}

module.exports = {
  update: update, resendCached: resendCached, sendStatus: sendStatus,
  currentMap: currentMap, buildMap: buildMap, riverQuery: riverQuery, riverBackoffMs: riverBackoffMs
};
