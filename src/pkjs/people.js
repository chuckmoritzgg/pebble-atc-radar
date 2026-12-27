// people.js — the people shown, up to four, on the watchface.
//
// Reads "people/location" from the Pebble app's Location Sharing plugin
// (coredevices/pebble-apps), which knows who shares their location with you
// in Google Maps. The sign-in stays in that plugin; positions go from it to
// the watch and nowhere else.
var geo = require('./geo');

var AUTO = 'auto', OFF = 'off';
var HERE_M = 150;               // closer than this reads "here"
var TIME_STEP_S = 300;          // fix times are rounded, to save messages
var REC_NAME_LEN = 10;
var XY_LIMIT = 30000;           // int16, in tens of metres
var UNITS = { km: 1000, nm: 1852, mi: 1609.344 };
var UNIT_TEXT = { km: 'km', nm: 'NM', mi: 'mi' };

function shape(props, name, kind) {
  var p = props && props[name];
  return p && p[kind] !== undefined && p[kind] !== null ? p[kind] : null;
}
function text(props, name) {
  var s = shape(props, name, 'shortText');
  return s && s.text ? String(s.text).trim() : '';
}
function number(props, name) {
  var n = shape(props, name, 'numericValue');
  return n && typeof n.value === 'number' && isFinite(n.value) ? n.value : null;
}

// One plugin instance -> { id, name, label, place, address, lat, lon, time }
function parse(instance) {
  var p = instance.properties || {};
  var name = text(p, 'name');
  var nickname = text(p, 'nickname').replace(/^my\s+/i, '');
  var time = shape(p, 'updatedAt', 'timestamp');
  return {
    id: String(instance.instanceId),
    name: name || nickname || 'Unnamed',
    label: nickname || name.split(/\s+/)[0] || '?',
    place: text(p, 'place'),
    address: text(p, 'address'),
    lat: number(p, 'latitude'),
    lon: number(p, 'longitude'),
    time: time && time.value > 0 ? Math.floor(time.value) : 0
  };
}

// The people for "Person 1" to "Person 4", one per choice. Automatic takes the first
// person sharing who is not already shown; null where there is nobody.
function pick(people, choices) {
  function byId(id) {
    return people.filter(function(p) { return p.id === id; })[0] || null;
  }
  var picked = choices.map(function(c) { return c === AUTO || c === OFF ? null : byId(c); });
  choices.forEach(function(c, i) {
    if (c !== AUTO) return;
    picked[i] = people.filter(function(p) {
      return choices.indexOf(p.id) === -1 && picked.indexOf(p) === -1;
    })[0] || null;
  });
  return picked;
}

function distanceText(meters, unit) {
  if (meters < HERE_M) return 'here';
  if (unit === 'km' && meters < 1000) return Math.round(meters / 50) * 50 + 'm';
  var d = meters / (UNITS[unit] || UNITS.km);
  return (d < 9.95 ? d.toFixed(1) : String(Math.round(d))) + (UNIT_TEXT[unit] || 'km');
}

// "Example Str. 12, 40212 Duesseldorf, Germany" -> ["Example Str. 12", "Duesseldorf"]
function addressParts(address) {
  return address.split(/[,\n]/).map(function(s) { return s.trim(); }).filter(Boolean).slice(0, 2)
    .map(function(s, i) { return i === 0 ? s : s.replace(/^(?:[A-Z]{1,2}-)?\d{4,5}\s+(?=\D)/, ''); });
}

// The full line: their saved place ("Home"), else street and town, else how
// far away they are.
function whereText(person, here, unit) {
  return person.place || addressParts(person.address || '').join(', ') || distance(person, here, unit);
}

// The corner: their saved place, else the street or the distance.
function valueText(person, here, unit, showDistance) {
  if (person.place) return person.place;
  var street = (addressParts(person.address || '')[0] || '')
    .replace(/stra(?:ß|ss)e(?=\s|$)/, 'str.').replace(/Stra(?:ß|ss)e(?=\s|$)/, 'Str.');
  return (!showDistance && street) || distance(person, here, unit);
}

function distance(person, here, unit) {
  if (!here || person.lat === null || person.lon === null) return '--';
  return distanceText(geo.distanceM(here.lat, here.lon, person.lat, person.lon), unit);
}

function roundTime(t) { return Math.floor(t / TIME_STEP_S) * TIME_STEP_S; }

function utf8(s, max) {
  var out = [];
  for (var i = 0; i < s.length; i++) {
    var ch = s.charAt(i), c = s.charCodeAt(i);
    if (c >= 0xD800 && c <= 0xDBFF) { ch += s.charAt(i + 1); i++; }
    var enc;
    try { enc = unescape(encodeURIComponent(ch)); } catch (e) { continue; }
    if (out.length + enc.length > max) break;
    for (var k = 0; k < enc.length; k++) out.push(enc.charCodeAt(k));
  }
  return out;
}

// Scope positions relative to the map's airport; see src/c/people.c for the
// record. Someone too far away for int16 keeps their bearing.
function encode(picked, airport) {
  var recs = [];
  if (airport) {
    var project = geo.projector(airport.lat, airport.lon);
    picked.forEach(function(p, i) {
      if (!p || p.lat === null || p.lon === null) return;
      var xy = project(p.lat, p.lon);
      var x = xy.x / 10, y = xy.y / 10;
      var k = Math.max(Math.abs(x), Math.abs(y)) / XY_LIMIT;
      if (k > 1) { x /= k; y /= k; }
      var rec = [i];
      [Math.round(x), Math.round(y)].forEach(function(v) { rec.push(v & 255, (v >> 8) & 255); });
      var t = roundTime(p.time);
      rec.push(t & 255, (t >>> 8) & 255, (t >>> 16) & 255, (t >>> 24) & 255);
      var name = utf8(p.label, REC_NAME_LEN);
      while (name.length < REC_NAME_LEN) name.push(0);
      recs.push(rec.concat(name));
    });
  }
  return recs.reduce(function(all, r) { return all.concat(r); }, [recs.length]);
}

module.exports = {
  AUTO: AUTO, OFF: OFF, parse: parse, pick: pick, distanceText: distanceText,
  valueText: valueText, whereText: whereText, roundTime: roundTime, encode: encode, utf8: utf8
};
