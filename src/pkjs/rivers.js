// rivers.js — rivers near an airport from the bundled Natural Earth outline
// (src/pkjs/rivers_data.js, built by tools/build_rivers.py). No network.
var geo = require('./geo');
var DATA = require('./rivers_data');

var parsed = null;

function parse() {
  if (parsed) return parsed;
  parsed = DATA.split('\n').map(function(row) {
    var bar = row.indexOf('|');
    var b = row.substring(0, bar).split(',').map(parseFloat);
    return { minLat: b[0], minLon: b[1], maxLat: b[2], maxLon: b[3], enc: row.substring(bar + 1) };
  });
  return parsed;
}

// Google polyline string → [[lat, lon], ...] (1e-4 degree steps)
function decode(str) {
  var pts = [], i = 0, lat = 0, lon = 0;
  function next() {
    var shift = 0, result = 0, b;
    do { b = str.charCodeAt(i++) - 63; result |= (b & 0x1f) << shift; shift += 5; } while (b >= 0x20);
    return (result & 1) ? ~(result >> 1) : (result >> 1);
  }
  while (i < str.length) {
    lat += next(); lon += next();
    pts.push([lat / 1e4, lon / 1e4]);
  }
  return pts;
}

// Chaikin corner cutting: rounds the coarse outline into a smooth curve.
function smooth(pts, rounds) {
  for (var r = 0; r < rounds && pts.length > 2; r++) {
    var out = [pts[0]];
    for (var i = 0; i < pts.length - 1; i++) {
      var a = pts[i], b = pts[i + 1];
      out.push({ x: 0.75 * a.x + 0.25 * b.x, y: 0.75 * a.y + 0.25 * b.y });
      out.push({ x: 0.25 * a.x + 0.75 * b.x, y: 0.25 * a.y + 0.75 * b.y });
    }
    out.push(pts[pts.length - 1]);
    pts = out;
  }
  return pts;
}

// Projected, smoothed river lines (metres from the airport) within halfM.
function near(ad, halfM) {
  var dLat = halfM / 111195, dLon = halfM / (111195 * Math.cos(ad.lat * Math.PI / 180));
  var project = geo.projector(ad.lat, ad.lon);
  return parse().filter(function(r) {
    return r.maxLat >= ad.lat - dLat && r.minLat <= ad.lat + dLat &&
           r.maxLon >= ad.lon - dLon && r.minLon <= ad.lon + dLon;
  }).map(function(r) {
    return smooth(decode(r.enc).map(function(p) { return project(p[0], p[1]); }), 3);
  });
}

module.exports = { near: near, decode: decode, smooth: smooth };
