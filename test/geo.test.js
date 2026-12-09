// Tests for src/pkjs/geo.js and the weather helpers. Run: node test/geo.test.js
// Fixtures are synthetic (shaped like Overpass "out geom" output), not real data.
var assert = require('assert');
var path = require('path');
var geo = require(path.join(__dirname, '../src/pkjs/geo.js'));

function offset(lat, lon, bearingDeg, distM) {
  var b = bearingDeg * Math.PI / 180;
  return { lat: lat + distM * Math.cos(b) / 111195,
           lon: lon + distM * Math.sin(b) / (111195 * Math.cos(lat * Math.PI / 180)) };
}

var ARP = { lat: 51.2895, lon: 6.7668 };
var project = geo.projector(ARP.lat, ARP.lon);

// Centre-line runway drawn from its NE end to its SW end, ref "05R/23L".
function runwayWay(id, ref, centre, hdg, len, width) {
  var ne = offset(centre.lat, centre.lon, hdg, len / 2);
  var sw = offset(centre.lat, centre.lon, hdg + 180, len / 2);
  var tags = { aeroway: 'runway', ref: ref };
  if (width) tags.width = String(width);
  return { type: 'way', id: id, tags: tags, geometry: [ne, sw] };
}

var tests = [];
function test(name, fn) { tests.push([name, fn]); }

test('distance and projection agree', function() {
  var p = offset(ARP.lat, ARP.lon, 90, 1000);
  assert(Math.abs(geo.distanceM(ARP.lat, ARP.lon, p.lat, p.lon) - 1000) < 5);
  var xy = project(p.lat, p.lon);
  assert(Math.abs(xy.x - 1000) < 5 && Math.abs(xy.y) < 1);
});

test('nearest aerodrome needs an ICAO code', function() {
  var els = [
    { type: 'node', id: 1, lat: 51.29, lon: 6.77, tags: { aeroway: 'aerodrome', name: 'Glider field' } },
    { type: 'way', id: 2, center: { lat: 51.2895, lon: 6.7668 }, tags: { icao: 'EDDL', name: 'Düsseldorf' } },
    { type: 'way', id: 3, center: { lat: 51.60, lon: 6.14 }, tags: { icao: 'EDLV' } }
  ];
  var ad = geo.nearestAerodrome(els, 51.25, 6.80);
  assert.strictEqual(ad.icao, 'EDDL');
  assert.strictEqual(ad.type, 'way');
  assert.strictEqual(ad.id, 2);
});

test('runway designators follow direction', function() {
  var w = runwayWay(1, '05R/23L', ARP, 53, 3000, 45);
  var r = geo.runwayFromWay(w, project);
  // Way goes NE -> SW, so end a is the NE end: aircraft there land on 23L.
  assert.strictEqual(r.idA, '23L');
  assert.strictEqual(r.idB, '05R');
  assert(r.a.x > 0 && r.a.y > 0);
  assert.strictEqual(r.widthM, 45);
});

test('closed runway outline becomes its long axis', function() {
  var c = ARP, hdg = 53, len = 2000, wid = 60;
  var corners = [[hdg, len / 2, hdg + 90, wid / 2], [hdg, len / 2, hdg - 90, wid / 2],
                 [hdg + 180, len / 2, hdg - 90, wid / 2], [hdg + 180, len / 2, hdg + 90, wid / 2]]
    .map(function(k) { var a = offset(c.lat, c.lon, k[0], k[1]); return offset(a.lat, a.lon, k[2], k[3]); });
  corners.push(corners[0]);
  var r = geo.runwayFromWay({ type: 'way', tags: { aeroway: 'runway', ref: '05/23' }, geometry: corners }, project);
  var len2 = Math.sqrt(Math.pow(r.b.x - r.a.x, 2) + Math.pow(r.b.y - r.a.y, 2));
  assert(Math.abs(len2 - len) < 10, 'length ' + len2);
  var brg = geo.bearing(r.a, r.b);
  assert(r.idA === '05' ? Math.abs(brg - 53) < 2 : Math.abs(brg - 233) < 2, r.idA + ' ' + brg);
});

test('range fits the runways', function() {
  var r = geo.runwayFromWay(runwayWay(1, '05R/23L', ARP, 53, 3000), project);
  assert.strictEqual(geo.rangeForRunways([r]), 2);   // 1.5 km * 1.25 -> 1.01 NM -> 2
  var small = geo.runwayFromWay(runwayWay(1, '07/25', ARP, 70, 800), project);
  assert.strictEqual(geo.rangeForRunways([small]), 1);
});

test('runway encoding is 15 bytes each, little endian', function() {
  var bytes = geo.encodeRunways([{ a: { x: -300, y: 2 }, b: { x: 300, y: -2 }, widthM: 45, idA: '05R', idB: '23L' }]);
  assert.strictEqual(bytes.length, 16);
  assert.strictEqual(bytes[0], 1);
  assert.deepStrictEqual(bytes.slice(1, 3), [0xD4, 0xFE]);   // -300
  assert.strictEqual(String.fromCharCode(bytes[10], bytes[11], bytes[12]), '05R');
});

test('rivers are clipped, simplified and kept under budget', function() {
  var line = [];
  for (var i = -400; i <= 400; i++) line.push({ x: i * 50, y: 3000 * Math.sin(i / 20) });
  var bytes = geo.encodeRivers([line], 2, 92, 560);
  assert(bytes.length <= 560, 'length ' + bytes.length);
  assert(bytes[0] >= 1);
  // Every point lies near the clip box (2 NM * 1.5) or one step beyond it.
  var off = 1;
  for (var l = 0; l < bytes[0]; l++) {
    var n = bytes[off++];
    for (var k = 0; k < n; k++, off += 4) {
      var x = (bytes[off] | (bytes[off + 1] << 8)) << 16 >> 16;
      assert(Math.abs(x) <= 2 * 1852 * 1.5 + 50, 'x ' + x);
    }
  }
  assert.strictEqual(off, bytes.length);
});

test('weather condition codes and units', function() {
  global.Pebble = {};
  var Module = require('module');
  var orig = Module._load;
  Module._load = function(req) {
    if (req === 'message_keys') return { TEMPERATURE: 1, CONDITIONS: 2 };
    return orig.apply(this, arguments);
  };
  var weather = require(path.join(__dirname, '../src/pkjs/weather.js'));
  Module._load = orig;
  assert.strictEqual(weather.conditionCode('Partly Cloudy'), 'SCT');
  assert.strictEqual(weather.conditionCode('Light Rain Showers'), 'SHRA');
  assert.strictEqual(weather.conditionCode('Thunderstorm'), 'TS');
  assert.strictEqual(weather.conditionCode('Clear'), 'CLR');
  assert.strictEqual(weather.conditionCode({ value: 'Mostly Cloudy' }), 'BKN');
  assert.strictEqual(weather.conditionCode({ text: 'Light Snow' }), 'SN');
  assert.strictEqual(weather.conditionCode({ value: { text: 'Fog' } }), 'FG');
  assert.strictEqual(weather.conditionCode({}), 'WX');
  assert.strictEqual(weather.toCelsius({ value: 68, unit: '°F' }), 20);
  assert.strictEqual(weather.toCelsius({ value: 21.4, unit: '°C' }), 21);
  assert.strictEqual(weather.toCelsius(19.6), 20);
});

test('bundled airports: Solingen finds DUS, Cologne finds CGN', function() {
  var airports = require(path.join(__dirname, '../src/pkjs/airports.js'));
  var dus = airports.nearest(51.1652, 7.0671, 'LM');
  assert.strictEqual(dus.icao, 'EDDL');
  assert.strictEqual(airports.nearest(50.9375, 6.9603, 'L').icao, 'EDDK');
  var rws = airports.runways(dus);
  assert.strictEqual(rws.length, 2);
  rws.forEach(function(r) {
    var len = Math.sqrt(Math.pow(r.b.x - r.a.x, 2) + Math.pow(r.b.y - r.a.y, 2));
    assert(len > 2500 && len < 3100, 'runway length ' + len);
    // End a carries the 05 designator: bearing a -> b is about 053 degrees.
    assert(/^05/.test(r.idA) && Math.abs(geo.bearing(r.a, r.b) - 53) < 3);
  });
});

test('traffic is encoded relative to the airport, nearest first', function() {
  var Module = require('module'), orig = Module._load;
  Module._load = function(req) { if (req === 'message_keys') return {}; return orig.apply(this, arguments); };
  var traffic = require(path.join(__dirname, '../src/pkjs/traffic.js'));
  Module._load = orig;
  var map = { lat: ARP.lat, lon: ARP.lon, rangeNm: 2 };
  var near = offset(ARP.lat, ARP.lon, 90, 1000), far = offset(ARP.lat, ARP.lon, 0, 50000);
  var bytes = traffic.encode([
    { lat: far.lat, lon: far.lon, flight: 'FAR1', alt_baro: 30000, track: 0 },
    { lat: near.lat, lon: near.lon, flight: 'DLH4AB  ', alt_baro: 2500, track: 233 },
    { lat: near.lat, lon: near.lon, flight: 'TAXI', alt_baro: 'ground', track: 90 }
  ], map);
  assert.strictEqual(bytes[0], 1);                       // far one outside, taxiing one on the ground
  var x10 = (bytes[1] | (bytes[2] << 8)) << 16 >> 16;
  assert(Math.abs(x10 - 100) <= 1, 'x ' + x10);
  assert.strictEqual(bytes[6] | (bytes[7] << 8), 25);     // FL025
  assert.strictEqual(String.fromCharCode.apply(null, bytes.slice(8, 14)), 'DLH4AB');
});

test('rivers: the Rhine near EDDL comes from bundled data, smooth, no network', function() {
  var Module = require('module'), orig = Module._load;
  var keys = { AIRPORT_ICAO: 1, AIRPORT_RANGE: 2, RUNWAYS: 3, RIVERS: 4, AIRPORT_STATUS: 5, NEIGHBORS: 6 };
  Module._load = function(req) { if (req === 'message_keys') return keys; return orig.apply(this, arguments); };
  var sent = [], store = {}, requests = 0;
  global.localStorage = { getItem: function(k) { return store[k] || null; }, setItem: function(k, v) { store[k] = v; } };
  global.Pebble = { sendAppMessage: function(d, ok) { sent.push(d); ok(); } };
  global.XMLHttpRequest = function() {};
  XMLHttpRequest.prototype.open = function() {};
  XMLHttpRequest.prototype.send = function() { requests++; };
  var airport = require(path.join(__dirname, '../src/pkjs/airport.js'));
  var rivers = require(path.join(__dirname, '../src/pkjs/rivers.js'));
  Module._load = orig;

  // Polyline decoding matches the reference example
  assert.deepStrictEqual(rivers.decode('_p~iF~ps|U_ulLnnqC_mqNvxq`@').map(function(p) { return p.map(function(v) { return Math.round(v * 1e3) / 1e3; }); }),
    [[385, -1202], [407, -1209.5], [432.52, -1264.53]]);  // the 1e-5 example read at 1e-4

  airport.update({ lat: 51.20, lon: 7.00 }, true);
  assert.strictEqual(requests, 0, 'no network');
  var head = sent.filter(function(d) { return d[keys.RUNWAYS]; }).pop();
  var map = sent.filter(function(d) { return d[keys.RIVERS]; }).pop();
  assert.strictEqual(head[keys.AIRPORT_ICAO], 'EDDL');
  assert(!head[keys.RIVERS], 'rivers go in a second message');
  assert(head[keys.RUNWAYS].length + map[keys.RIVERS].length + map[keys.NEIGHBORS].length > 0);
  assert(map[keys.RIVERS].length + map[keys.NEIGHBORS].length < 1000, 'second message fits a 1 KB inbox');
  assert(map[keys.RIVERS][0] >= 1, 'the Rhine reached the watch');
  assert(map[keys.RIVERS].length <= 700);
  assert.strictEqual(map[keys.NEIGHBORS][0], 0, 'no other airport within the 2 NM scope');
  // The Rhine passes ~3-5 km west of EDDL: some river point lies there
  var ad = { lat: 51.2895, lon: 6.7668, icao: 'EDDL' };
  var lines = rivers.near(ad, 10000);
  assert(lines.some(function(l) { return l.some(function(p) { return p.x < -1500 && p.x > -8000 && Math.abs(p.y) < 3000; }); }),
    'Rhine west of EDDL');
});

test('neighbours: CGN appears on a 40 NM scope around DUS, in 4 m units', function() {
  var airport = require(path.join(__dirname, '../src/pkjs/airport.js'));
  var airports = require(path.join(__dirname, '../src/pkjs/airports.js'));
  var ad = airports.nearest(51.2895, 6.7668, 'LM');
  var map = airport.buildMap(ad, airports.runways(ad), [], 40);
  var b = map.neighbors, n = b[0], off = 1, found = null;
  assert(n >= 1 && n <= 6 && b.length <= 256);
  for (var i = 0; i < n; i++) {
    var icao = String.fromCharCode(b[off + 4], b[off + 5], b[off + 6], b[off + 7]);
    var y = (b[off + 2] | (b[off + 3] << 8)) << 16 >> 16;
    if (icao === 'EDDK') found = y * 4;
    off += 9 + b[off + 8] * 8;
  }
  assert.strictEqual(off, b.length);
  assert(found !== null, 'EDDK listed');
  assert(found < -40000 && found > -60000, 'EDDK ~50 km south: ' + found);
});

test('rivers far out stay inside int16 (no edge lines at 40 NM)', function() {
  var line = [];
  for (var x = -120000; x <= 120000; x += 1000) line.push({ x: x, y: 70000 });
  var bytes = geo.encodeRivers([line], 40, 90, 800);
  for (var i = 2; i + 3 < bytes.length; i += 4) {
    var px = (bytes[i] | (bytes[i + 1] << 8)) << 16 >> 16;
    assert(Math.abs(px) < 32767, 'not clamped');
  }
});

test('traffic: adsb.fi first, a 429 pauses it, adsb.lol fills in, errors named', function() {
  var Module = require('module'), orig = Module._load;
  var keys = { TRAFFIC: 7, AIRPORT_STATUS: 5 };
  Module._load = function(req) { if (req === 'message_keys') return keys; return orig.apply(this, arguments); };
  delete require.cache[require.resolve(path.join(__dirname, '../src/pkjs/messaging.js'))];
  delete require.cache[require.resolve(path.join(__dirname, '../src/pkjs/traffic.js'))];
  var traffic = require(path.join(__dirname, '../src/pkjs/traffic.js'));
  Module._load = orig;
  var sent = [], urls = [], lolOk = true, now = 1e12;
  var realNow = Date.now; Date.now = function() { return now; };
  global.setTimeout = function() { return 0; }; global.clearTimeout = function() {};
  global.Pebble = { sendAppMessage: function(d, ok) { sent.push(d); ok(); } };
  global.XMLHttpRequest = function() {};
  XMLHttpRequest.prototype.open = function(m, url) { this.url = url; };
  XMLHttpRequest.prototype.getResponseHeader = function(n) { return n === 'Retry-After' ? '120' : null; };
  XMLHttpRequest.prototype.send = function() {
    urls.push(this.url);
    if (/adsb\.fi/.test(this.url)) { this.status = 429; this.responseText = ''; }
    else if (lolOk) { this.status = 200; this.responseText = JSON.stringify({ ac: [{ lat: 51.29, lon: 6.77, flight: 'EWG1 ', alt_baro: 3000, track: 50 }] }); }
    else { this.status = 429; this.responseText = ''; }
    this.onload();
  };
  try {
    var map = { lat: 51.2895, lon: 6.7668, rangeNm: 10 };
    traffic.request(map);
    assert(/opendata\.adsb\.fi\/api\/v3\/lat\/51\.2895\/lon\/6\.7668\/dist\/11/.test(urls[0]), urls[0]);
    assert(/api\.adsb\.lol/.test(urls[1]));
    assert.strictEqual(sent.filter(function(d) { return d[keys.TRAFFIC]; }).pop()[keys.TRAFFIC][0], 1);
    traffic.request(map);
    assert.strictEqual(urls.length, 2, 'not again within 8 s');
    now += 20000; lolOk = false;
    traffic.request(map);
    assert.strictEqual(urls.length, 3, 'adsb.fi still paused (Retry-After 120 s)');
    assert.strictEqual(sent.pop()[keys.AIRPORT_STATUS], 'FI WAIT LOL 429');
    now += 130000;
    traffic.request(map);
    assert(/adsb\.fi/.test(urls[3]), 'adsb.fi asked again after its wait');
  } finally { Date.now = realNow; }
});

test('ground traffic and airport vehicles are left off the scope', function() {
  var traffic = require(path.join(__dirname, '../src/pkjs/traffic.js'));
  var map = { lat: ARP.lat, lon: ARP.lon, rangeNm: 10 };
  var bytes = traffic.encode([
    { lat: 51.29, lon: 6.77, flight: 'EWG1', alt_baro: 3000, track: 50 },
    { lat: 51.289, lon: 6.766, flight: 'DLH2', alt_baro: 'ground' },
    { lat: 51.289, lon: 6.767, r: 'FOLLOWME', alt_baro: 100, category: 'C2' },
    { lat: 51.288, lon: 6.768, hex: '3c0001', alt_baro: 'ground', category: 'C1' }
  ], map);
  assert.strictEqual(bytes[0], 1);
  assert.strictEqual(String.fromCharCode.apply(null, bytes.slice(8, 12)), 'EWG1');
});

test('feed errors fit the scope', function() {
  var traffic = require(path.join(__dirname, '../src/pkjs/traffic.js'));
  assert.strictEqual(traffic.errorText(['FI NET', 'LOL NET']), 'ADSB NET');
  assert.strictEqual(traffic.errorText(['FI WAIT', 'LOL WAIT']), 'ADSB WAIT');
  assert.strictEqual(traffic.errorText(['FI 429', 'LOL TO']), 'FI 429 LOL TO');
});

test('radar range defaults to 5 NM until saved', function() {
  var settings = require(path.join(__dirname, '../src/pkjs/settings.js'));
  assert.strictEqual(settings.rangeSetting(undefined), 5);
  assert.strictEqual(settings.rangeSetting('0'), 0);    // Auto
  assert.strictEqual(settings.rangeSetting('20'), 20);
});

var failed = 0;
tests.forEach(function(t) {
  try { t[1](); console.log('ok   ' + t[0]); }
  catch (e) { failed++; console.log('FAIL ' + t[0] + '\n     ' + e.message); }
});
if (failed) { console.log(failed + ' failed'); process.exit(1); }
console.log('all ' + tests.length + ' passed');
