// geo.js — pure geometry helpers for the aerodrome map: projection, runway
// extraction from OpenStreetMap ways, river clipping and simplification, and
// the byte encoding the watch reads (see src/c/map.c).
//
// No Pebble APIs here, so it can be tested with plain Node (test/geo.test.js).

var EARTH_R = 6371008.8;
var M_PER_NM = 1852;

function toRad(d) { return d * Math.PI / 180; }
function toDeg(r) { return r * 180 / Math.PI; }

function distanceM(lat1, lon1, lat2, lon2) {
  var dLat = toRad(lat2 - lat1), dLon = toRad(lon2 - lon1);
  var a = Math.sin(dLat / 2) * Math.sin(dLat / 2) +
          Math.cos(toRad(lat1)) * Math.cos(toRad(lat2)) * Math.sin(dLon / 2) * Math.sin(dLon / 2);
  return 2 * EARTH_R * Math.asin(Math.min(1, Math.sqrt(a)));
}

// Local flat projection around (lat0, lon0): metres east (x) and north (y).
// Good to well under 1 px at the ranges a watch shows (a few NM).
function projector(lat0, lon0) {
  var kx = toRad(1) * EARTH_R * Math.cos(toRad(lat0));
  var ky = toRad(1) * EARTH_R;
  return function(lat, lon) {
    return { x: (lon - lon0) * kx, y: (lat - lat0) * ky };
  };
}

// True bearing in degrees from point a to point b (projected metres).
function bearing(a, b) {
  var deg = toDeg(Math.atan2(b.x - a.x, b.y - a.y));
  return (deg + 360) % 360;
}

function angleDiff(a, b) {
  var d = Math.abs(a - b) % 360;
  return d > 180 ? 360 - d : d;
}

// Elements from Overpass "out center": nodes carry lat/lon, ways and
// relations carry center.lat/center.lon.
function elementLatLon(el) {
  if (typeof el.lat === 'number') return { lat: el.lat, lon: el.lon };
  if (el.center) return { lat: el.center.lat, lon: el.center.lon };
  return null;
}

// Nearest aerodrome with a 4-letter ICAO code. Returns
// { icao, name, lat, lon, type, id, distanceM } or null.
function nearestAerodrome(elements, lat, lon) {
  var best = null;
  (elements || []).forEach(function(el) {
    var tags = el.tags || {};
    var icao = (tags.icao || '').toUpperCase();
    if (!/^[A-Z0-9]{4}$/.test(icao)) return;
    if (tags.disused === 'yes' || tags.abandoned === 'yes') return;
    var ll = elementLatLon(el);
    if (!ll) return;
    var d = distanceM(lat, lon, ll.lat, ll.lon);
    if (!best || d < best.distanceM) {
      best = { icao: icao, name: tags.name || '', lat: ll.lat, lon: ll.lon,
               type: el.type, id: el.id, distanceM: d };
    }
  });
  return best;
}

// Split "05L/23R" into ["05L", "23R"]. Missing parts become ''.
function splitRef(ref) {
  var parts = String(ref || '').toUpperCase().replace(/\s+/g, '').split('/');
  return [ (parts[0] || '').substring(0, 3), (parts[1] || '').substring(0, 3) ];
}

function designatorHeading(id) {
  var m = /^(\d{1,2})/.exec(id || '');
  if (!m) return null;
  var n = parseInt(m[1], 10);
  return n >= 1 && n <= 36 ? n * 10 : null;
}

// A runway way from Overpass ("out geom"): a centre line (two or more nodes)
// or, sometimes, a closed outline. Returns
// { a: {x,y}, b: {x,y}, widthM, idA, idB } in projected metres, where idA is
// the designator painted at end a (the end aircraft land from heading idA).
function runwayFromWay(way, project) {
  var pts = (way.geometry || []).map(function(g) { return project(g.lat, g.lon); });
  if (pts.length < 2) return null;
  var a = pts[0], b = pts[pts.length - 1];
  var closed = pts.length > 3 && Math.abs(a.x - b.x) < 0.5 && Math.abs(a.y - b.y) < 0.5;
  if (closed) {
    // Outline: use its principal axis through the centroid, from one end of
    // the outline to the other.
    var cx = 0, cy = 0, n = pts.length - 1;
    for (var i = 0; i < n; i++) { cx += pts[i].x; cy += pts[i].y; }
    cx /= n; cy /= n;
    var sxx = 0, syy = 0, sxy = 0;
    for (i = 0; i < n; i++) {
      var dx = pts[i].x - cx, dy = pts[i].y - cy;
      sxx += dx * dx; syy += dy * dy; sxy += dx * dy;
    }
    var theta = 0.5 * Math.atan2(2 * sxy, sxx - syy);
    var ux = Math.cos(theta), uy = Math.sin(theta);
    var lo = Infinity, hi = -Infinity;
    for (i = 0; i < n; i++) {
      var s = (pts[i].x - cx) * ux + (pts[i].y - cy) * uy;
      if (s < lo) lo = s;
      if (s > hi) hi = s;
    }
    a = { x: cx + ux * lo, y: cy + uy * lo };
    b = { x: cx + ux * hi, y: cy + uy * hi };
  }

  var tags = way.tags || {};
  var ids = splitRef(tags.ref);
  var idA = ids[0], idB = ids[1];
  // Make idA the designator whose heading matches the direction a -> b.
  var hA = designatorHeading(idA);
  var hB = designatorHeading(idB);
  var brg = bearing(a, b);
  if (hA !== null && angleDiff(hA, brg) > 90) { var t = idA; idA = idB; idB = t; }
  else if (hA === null && hB !== null && angleDiff(hB, brg) < 90) { t = idA; idA = idB; idB = t; }

  var width = parseFloat(tags.width);
  if (!(width > 0)) width = 45;
  return { a: a, b: b, widthM: Math.min(255, Math.round(width)), idA: idA, idB: idB };
}

// Smallest whole-NM range (1..9) that shows every runway end with a margin.
function rangeForRunways(runways) {
  var maxD = 0;
  runways.forEach(function(r) {
    [r.a, r.b].forEach(function(p) {
      var d = Math.sqrt(p.x * p.x + p.y * p.y);
      if (d > maxD) maxD = d;
    });
  });
  var nm = Math.ceil(maxD * 1.25 / M_PER_NM);
  return Math.max(1, Math.min(9, nm || 2));
}

// Ramer–Douglas–Peucker on projected points.
function simplify(pts, tol) {
  if (pts.length <= 2) return pts.slice();
  var keep = new Array(pts.length);
  keep[0] = keep[pts.length - 1] = true;
  var stack = [[0, pts.length - 1]];
  while (stack.length) {
    var seg = stack.pop(), i0 = seg[0], i1 = seg[1];
    var a = pts[i0], b = pts[i1];
    var dx = b.x - a.x, dy = b.y - a.y, len = Math.sqrt(dx * dx + dy * dy);
    var maxD = -1, idx = -1;
    for (var i = i0 + 1; i < i1; i++) {
      var p = pts[i];
      var d = len === 0 ? Math.sqrt((p.x - a.x) * (p.x - a.x) + (p.y - a.y) * (p.y - a.y))
                        : Math.abs(dy * p.x - dx * p.y + b.x * a.y - b.y * a.x) / len;
      if (d > maxD) { maxD = d; idx = i; }
    }
    if (maxD > tol) {
      keep[idx] = true;
      stack.push([i0, idx], [idx, i1]);
    }
  }
  return pts.filter(function(p, i) { return keep[i]; });
}

// Keep the parts of a polyline that run through the square |x|,|y| <= half,
// plus one point either side so lines run off the edge instead of stopping.
function clipToBox(pts, half) {
  function inside(p) { return Math.abs(p.x) <= half && Math.abs(p.y) <= half; }
  var out = [], cur = null;
  for (var i = 0; i < pts.length; i++) {
    var inNow = inside(pts[i]);
    var inNext = i + 1 < pts.length && inside(pts[i + 1]);
    var inPrev = i > 0 && inside(pts[i - 1]);
    if (inNow || inNext || inPrev) {
      if (!cur) { cur = []; out.push(cur); }
      cur.push(pts[i]);
    } else {
      cur = null;
    }
  }
  return out.filter(function(l) { return l.length >= 2; });
}

function clamp16(v) {
  v = Math.round(v);
  return v < -32768 ? -32768 : (v > 32767 ? 32767 : v);
}

function push16(bytes, v) {
  v = clamp16(v) & 0xFFFF;
  bytes.push(v & 0xFF, (v >> 8) & 0xFF);
}

function pushId(bytes, id) {
  for (var i = 0; i < 3; i++) bytes.push(i < id.length ? id.charCodeAt(i) & 0x7F : 0);
}

var MAX_RUNWAYS = 12;

function encodeRunways(runways) {
  var list = runways.slice(0, MAX_RUNWAYS);
  var bytes = [list.length];
  list.forEach(function(r) {
    push16(bytes, r.a.x); push16(bytes, r.a.y);
    push16(bytes, r.b.x); push16(bytes, r.b.y);
    bytes.push(r.widthM & 0xFF);
    pushId(bytes, r.idA); pushId(bytes, r.idB);
  });
  return bytes;
}

// River points go in 4 m units so a 40 NM scope (and a bit beyond) fits int16.
var RIVER_UNIT_M = 4;

function encodeLines(lines) {
  var bytes = [0], count = 0;
  lines.forEach(function(line) {
    for (var start = 0; start < line.length - 1; start += 254) {
      var part = line.slice(start, start + 255);
      if (part.length < 2) break;
      bytes.push(part.length);
      part.forEach(function(p) { push16(bytes, p.x / RIVER_UNIT_M); push16(bytes, p.y / RIVER_UNIT_M); });
      count++;
    }
  });
  bytes[0] = Math.min(255, count);
  return bytes;
}

// Clip, simplify and encode river lines within maxBytes, loosening the
// simplification until it fits (or dropping the shortest lines last).
function encodeRivers(lines, rangeNm, pxPerRange, maxBytes) {
  var half = rangeNm * M_PER_NM * 1.15;     // the scope, plus a margin
  var clipped = [];
  lines.forEach(function(l) { clipped = clipped.concat(clipToBox(l, half)); });
  var mPerPx = rangeNm * M_PER_NM / pxPerRange;
  var tol = mPerPx * 0.75;
  for (var attempt = 0; attempt < 12; attempt++) {
    var simple = clipped.map(function(l) { return simplify(l, tol); })
                        .filter(function(l) { return l.length >= 2; });
    var bytes = encodeLines(simple);
    if (bytes.length <= maxBytes) return bytes;
    tol *= 1.5;
  }
  // Still too big: keep the longest lines that fit.
  simple.sort(function(a, b) { return b.length - a.length; });
  while (simple.length && encodeLines(simple).length > maxBytes) simple.pop();
  return encodeLines(simple);
}

// Other airports around the map's airport: count, then per airport x y
// (int16, 4 m units), ICAO (4 chars), runway count n, then n times
// x1 y1 x2 y2 (int16, metres from that airport). At most 6 airports with 3
// runways each, so it fits one 256-byte persist key on the watch.
function encodeNeighbors(list) {
  list = list.slice(0, 6);
  var bytes = [list.length];
  list.forEach(function(n) {
    push16(bytes, n.x / RIVER_UNIT_M); push16(bytes, n.y / RIVER_UNIT_M);
    for (var i = 0; i < 4; i++) bytes.push(i < n.icao.length ? n.icao.charCodeAt(i) & 0x7F : 0);
    var rw = n.runways.slice(0, 3);
    bytes.push(rw.length);
    rw.forEach(function(r) { push16(bytes, r.a.x); push16(bytes, r.a.y); push16(bytes, r.b.x); push16(bytes, r.b.y); });
  });
  return bytes;
}

module.exports = {
  M_PER_NM: M_PER_NM,
  RIVER_UNIT_M: RIVER_UNIT_M,
  encodeNeighbors: encodeNeighbors,
  distanceM: distanceM,
  projector: projector,
  bearing: bearing,
  nearestAerodrome: nearestAerodrome,
  splitRef: splitRef,
  runwayFromWay: runwayFromWay,
  rangeForRunways: rangeForRunways,
  simplify: simplify,
  clipToBox: clipToBox,
  encodeRunways: encodeRunways,
  encodeRivers: encodeRivers
};
