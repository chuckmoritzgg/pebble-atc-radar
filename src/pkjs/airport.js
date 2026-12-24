// airport.js — the nearest airport and its map for the watch.
//
// The airport and its runways come from the bundled OurAirports list, so the
// ICAO code and runways appear without any network lookup. Rivers come from
// the bundled Natural Earth outline (rivers.js), also offline. Overpass is
// only asked for runways of an airport the bundled list has none for.
var keys = require('message_keys');
var geo = require('./geo');
var airports = require('./airports');
var messaging = require('./messaging');
var settings = require('./settings');
var rivers = require('./rivers');

var OVERPASS_URLS = [
  'https://overpass-api.de/api/interpreter',
  'https://overpass.private.coffee/api/interpreter',
  'https://overpass.kumi.systems/api/interpreter'
];
var MOVE_THRESHOLD_M = 2000;              // look again after moving 2 km
var RIVER_BYTES_MAX  = 700;               // rivers + neighbours stay under the watch's 1 KB inbox
var CACHE_KEY        = 'atc-radar-airport-v4';
var SCOPE_RADIUS_PX  = 90;                // RADAR_R_MAX in src/c/layout.h

var FULL_RADAR_REACH = 1.4;               // the corners of a full-screen radar

var lastError = '';
var lookupRunning = false;
var mapListener = null;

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

// Fallback when the bundled list has no runway positions for an airport.
function runwayQuery(ad) {
  return '[out:json][timeout:25];way["aeroway"="runway"](around:4000,' + ad.lat + ',' + ad.lon + ');out geom;';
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

// Other airports inside the scope, placed relative to the map's airport.
function neighborsOf(ad, rangeNm) {
  var project = geo.projector(ad.lat, ad.lon);
  var radiusNm = rangeNm * (settings.get().fullRadar ? FULL_RADAR_REACH : 1);
  return airports.within(ad.lat, ad.lon, radiusNm * geo.M_PER_NM, ad.icao).map(function(n) {
    var p = project(n.lat, n.lon);
    return { icao: n.icao, x: p.x, y: p.y, runways: sortRunways(airports.runways(n)) };
  });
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
    rivers: geo.encodeRivers(riverLines, rangeNm, SCOPE_RADIUS_PX, RIVER_BYTES_MAX),
    neighbors: geo.encodeNeighbors(neighborsOf(ad, rangeNm))
  };
}

function sendMap(map) {
  var dict = {};
  dict[keys.AIRPORT_ICAO]  = map.icao;
  dict[keys.AIRPORT_RANGE] = map.rangeNm;
  dict[keys.RUNWAYS]       = map.runways;
  messaging.send(dict);
  // Second message, so each stays under the watch's 1 KB inbox
  var more = {};
  more[keys.RIVERS]    = map.rivers;
  more[keys.NEIGHBORS] = map.neighbors || [0];
  messaging.send(more);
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

// pos: { lat, lon }. force: rebuild even if the cached map still fits.
function update(pos, force) {
  if (lookupRunning) return;
  var s = settings.get();
  var key = s.airportTypes + '/' + s.rangeNm;
  var cache = loadCache();
  var near = cache && cache.map && cache.key === key &&
             geo.distanceM(pos.lat, pos.lon, cache.lat, cache.lon) < MOVE_THRESHOLD_M;
  if (near && !force) return;

  var ad = airports.nearest(pos.lat, pos.lon, s.airportTypes);
  if (!ad) { sendStatus('NO APT'); return; }

  var sameAirport = cache && cache.map && cache.key === key && cache.map.icao === ad.icao;
  if (sameAirport && !force) {
    cache.lat = pos.lat; cache.lon = pos.lon;
    saveCache(cache);
    return;
  }

  console.log('Nearest airport ' + ad.icao + ', ' + Math.round(ad.distanceM / 1000) + ' km away');
  lookupRunning = true;
  function withRunways(runways) {
    lookupRunning = false;
    var rangeNm = Math.max(geo.rangeForRunways(sortRunways(runways)), s.rangeNm || 0);
    var lines = rivers.near(ad, rangeNm * geo.M_PER_NM * 1.5);
    console.log('Rivers: ' + lines.length + ' lines');
    var entry = { key: key, lat: pos.lat, lon: pos.lon, map: buildMap(ad, runways, lines, s.rangeNm) };
    saveCache(entry);
    sendMap(entry.map);
    sendStatus('');
    if (mapListener) mapListener();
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

// fn runs after the map has been rebuilt (another airport or range).
function onMap(fn) { mapListener = fn; }

module.exports = {
  onMap: onMap,
  update: update, resendCached: resendCached, sendStatus: sendStatus,
  currentMap: currentMap, buildMap: buildMap
};
