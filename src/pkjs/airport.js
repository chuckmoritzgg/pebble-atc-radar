// airport.js — find the nearest aerodrome with an ICAO code and build its map
// (runways and rivers) from OpenStreetMap via the Overpass API. No API key.
//
// The result is cached on the phone and only looked up again when the user
// has moved, so Overpass is queried rarely.
var keys = require('message_keys');
var geo = require('./geo');
var messaging = require('./messaging');

var OVERPASS_URLS = [
  'https://overpass-api.de/api/interpreter',
  'https://overpass.kumi.systems/api/interpreter'
];
var SEARCH_RADIUS_M  = 150000;          // look for aerodromes within 150 km
var MOVE_THRESHOLD_M = 2000;            // look again after moving 2 km
var MAX_CACHE_AGE_MS = 7 * 24 * 3600 * 1000;
var RIVER_BYTES_MAX  = 560;             // keeps the whole map message under 1 KB
var CACHE_KEY        = 'atc-radar-airport-v1';

function overpass(query, callback, urlIndex) {
  urlIndex = urlIndex || 0;
  var xhr = new XMLHttpRequest();
  xhr.open('POST', OVERPASS_URLS[urlIndex], true);
  xhr.setRequestHeader('Content-Type', 'application/x-www-form-urlencoded');
  xhr.timeout = 30000;
  function retry(reason) {
    console.log('Overpass ' + OVERPASS_URLS[urlIndex] + ' failed: ' + reason);
    if (urlIndex + 1 < OVERPASS_URLS.length) overpass(query, callback, urlIndex + 1);
    else callback(null);
  }
  xhr.onload = function() {
    if (xhr.status !== 200) { retry('HTTP ' + xhr.status); return; }
    try { callback(JSON.parse(xhr.responseText)); }
    catch (e) { retry('parse error'); }
  };
  xhr.onerror = function() { retry('network error'); };
  xhr.ontimeout = function() { retry('timeout'); };
  xhr.send('data=' + encodeURIComponent(query));
}

function aerodromeQuery(lat, lon) {
  return '[out:json][timeout:25];' +
         'nwr["aeroway"="aerodrome"]["icao"](around:' + SEARCH_RADIUS_M + ',' + lat + ',' + lon + ');' +
         'out center tags;';
}

// Runways inside the aerodrome's outline when it has one (so a neighbouring
// airfield's runways are not mixed in), otherwise within 4 km of its point.
function runwayQuery(ad) {
  var sel;
  if (ad.type === 'way' || ad.type === 'relation') {
    sel = ad.type + '(' + ad.id + ');map_to_area->.ad;way["aeroway"="runway"](area.ad);';
  } else {
    sel = 'way["aeroway"="runway"](around:4000,' + ad.lat + ',' + ad.lon + ');';
  }
  return '[out:json][timeout:25];' + sel + 'out geom;';
}

// Rivers out to the screen corners of the chosen range.
function riverQuery(ad, rangeNm) {
  var radius = Math.round(rangeNm * geo.M_PER_NM * 1.6);
  return '[out:json][timeout:25];' +
         'way["waterway"="river"](around:' + radius + ',' + ad.lat + ',' + ad.lon + ');' +
         'out geom;';
}

function watchRadiusPx() {
  var info = Pebble.getActiveWatchInfo ? Pebble.getActiveWatchInfo() : null;
  return info && info.platform === 'gabbro' ? 116 : 92;
}

function projectedRunways(ad, elements) {
  var project = geo.projector(ad.lat, ad.lon);
  var runways = [];
  (elements || []).forEach(function(el) {
    if (el.type !== 'way' || !el.tags || el.tags.aeroway !== 'runway') return;
    var r = geo.runwayFromWay(el, project);
    if (r) runways.push(r);
  });
  // Longest runways first, so the main ones survive the 12-runway limit.
  function len(r) { return Math.sqrt(Math.pow(r.b.x - r.a.x, 2) + Math.pow(r.b.y - r.a.y, 2)); }
  runways.sort(function(a, b) { return len(b) - len(a); });
  return runways;
}

function projectedRivers(ad, elements) {
  var project = geo.projector(ad.lat, ad.lon);
  return (elements || []).filter(function(el) {
    return el.type === 'way' && el.tags && el.tags.waterway === 'river';
  }).map(function(el) {
    return (el.geometry || []).map(function(g) { return project(g.lat, g.lon); });
  });
}

// Turn the Overpass results into the map the watch expects.
function buildMap(ad, runwayElements, riverElements, rangeNm) {
  var runways = projectedRunways(ad, runwayElements);
  if (!rangeNm) rangeNm = geo.rangeForRunways(runways);
  return {
    icao: ad.icao,
    rangeNm: rangeNm,
    runways: geo.encodeRunways(runways),
    rivers: geo.encodeRivers(projectedRivers(ad, riverElements), rangeNm, watchRadiusPx(), RIVER_BYTES_MAX)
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

var lookupRunning = false;

// pos: { lat, lon }. Looks up the nearest aerodrome if the cached one is stale.
function update(pos) {
  var cache = loadCache();
  var fresh = cache && cache.map &&
              (Date.now() - cache.time) < MAX_CACHE_AGE_MS &&
              geo.distanceM(pos.lat, pos.lon, cache.lat, cache.lon) < MOVE_THRESHOLD_M;
  if (fresh || lookupRunning) return;

  lookupRunning = true;
  overpass(aerodromeQuery(pos.lat, pos.lon), function(res) {
    var ad = res && geo.nearestAerodrome(res.elements, pos.lat, pos.lon);
    if (!ad) {
      lookupRunning = false;
      console.log('No aerodrome with an ICAO code found nearby');
      return;
    }
    if (cache && cache.map && cache.map.icao === ad.icao &&
        (Date.now() - cache.mapTime) < MAX_CACHE_AGE_MS) {
      // Same airport as before: just remember where we checked from.
      cache.lat = pos.lat; cache.lon = pos.lon; cache.time = Date.now();
      saveCache(cache);
      lookupRunning = false;
      return;
    }
    overpass(runwayQuery(ad), function(rwRes) {
      if (!rwRes) { lookupRunning = false; return; }
      var rangeNm = geo.rangeForRunways(projectedRunways(ad, rwRes.elements));
      overpass(riverQuery(ad, rangeNm), function(rvRes) {
        lookupRunning = false;
        // Without rivers the map is still worth showing.
        var map = buildMap(ad, rwRes.elements, rvRes ? rvRes.elements : [], rangeNm);
        console.log('Nearest aerodrome ' + ad.icao + ' (' + ad.name + '), ' +
                    Math.round(ad.distanceM / 1000) + ' km away, range ' + map.rangeNm + ' NM');
        saveCache({ lat: pos.lat, lon: pos.lon, time: Date.now(), mapTime: Date.now(), map: map });
        sendMap(map);
      });
    });
  });
}

// Send the cached map, e.g. after the watchface was reinstalled.
function resendCached() {
  var cache = loadCache();
  if (cache && cache.map) sendMap(cache.map);
}

module.exports = { update: update, resendCached: resendCached, buildMap: buildMap,
                   runwayQuery: runwayQuery, riverQuery: riverQuery };
