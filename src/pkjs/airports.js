// airports.js — the bundled airport list (src/pkjs/airports_data.js, built
// from OurAirports by tools/build_airports.py): nearest airport and its
// runways, with no network needed.
var geo = require('./geo');
var DATA = require('./airports_data');

var parsed = null;

function parse() {
  if (parsed) return parsed;
  parsed = DATA.split('\n').map(function(line) {
    var f = line.split('|');
    return { icao: f[0], type: f[1], lat: parseFloat(f[2]), lon: parseFloat(f[3]), rw: f[4] || '' };
  });
  return parsed;
}

// types: 'L' for large airports only, 'LM' for large and medium.
function nearest(lat, lon, types) {
  types = types || 'LM';
  var best = null, bestD = Infinity;
  var cosLat = Math.cos(lat * Math.PI / 180);
  parse().forEach(function(a) {
    if (types.indexOf(a.type) < 0) return;
    // Cheap pre-filter in degrees before the exact distance
    var dLat = a.lat - lat, dLon = (a.lon - lon) * cosLat;
    var approx = dLat * dLat + dLon * dLon;
    if (approx * 12100000000 > bestD * bestD * 4) return;   // (110 km/deg)^2, with margin
    var d = geo.distanceM(lat, lon, a.lat, a.lon);
    if (d < bestD) { bestD = d; best = a; }
  });
  if (!best) return null;
  return { icao: best.icao, lat: best.lat, lon: best.lon, type: best.type, distanceM: bestD, rw: best.rw };
}

// Runways in projected metres, in the shape geo.encodeRunways expects.
function runways(airport) {
  if (!airport.rw) return [];
  return airport.rw.split(';').map(function(r) {
    var f = r.split(',');
    return {
      idA: f[0], idB: f[1],
      a: { x: +f[2], y: +f[3] }, b: { x: +f[4], y: +f[5] },
      widthM: Math.min(255, +f[6] || 45)
    };
  });
}

// Airports (any type) within radiusM of a point, nearest first.
function within(lat, lon, radiusM, exceptIcao) {
  var out = [];
  var dLat = radiusM / 111195, dLon = radiusM / (111195 * Math.cos(lat * Math.PI / 180));
  parse().forEach(function(a) {
    if (a.icao === exceptIcao) return;
    if (Math.abs(a.lat - lat) > dLat || Math.abs(a.lon - lon) > dLon) return;
    var d = geo.distanceM(lat, lon, a.lat, a.lon);
    if (d <= radiusM) out.push({ icao: a.icao, lat: a.lat, lon: a.lon, type: a.type, distanceM: d, rw: a.rw });
  });
  return out.sort(function(x, y) { return x.distanceM - y.distanceM; });
}

module.exports = { nearest: nearest, runways: runways, within: within };
