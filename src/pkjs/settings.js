// settings.js — read the settings page's values on the phone. Clay keeps
// them in localStorage under "clay-settings", keyed by message key.
// Radar range in NM; 5 NM until the settings page has been saved.
var DEFAULT_RANGE_NM = 5;
function rangeSetting(v) {
  var n = parseInt(v, 10);
  return isNaN(n) || n < 0 ? DEFAULT_RANGE_NM : n;
}

// Slot defaults: the readouts the watchface always had.
var DEFAULT_SLOTS = ['steps', 'hr', 'utc', 'wx', 'off', 'off', 'off', 'off', 'off', 'off'];
var PEOPLE_KEYS = ['PERSON_1', 'PERSON_2', 'PERSON_3', 'PERSON_4'];
var DISTANCE_UNITS = ['km', 'nm', 'mi'];

function get() {
  var raw = {};
  try { raw = JSON.parse(localStorage.getItem('clay-settings')) || {}; } catch (e) {}
  function val(k) {
    var v = raw[k];
    return v && typeof v === 'object' && v.value !== undefined ? v.value : v;
  }
  function choice(k, fallback) {
    var v = val(k);
    return typeof v === 'string' && v ? v : fallback;
  }
  function toggle(k, fallback) {
    var v = val(k);
    return v === undefined || v === null ? fallback : !!v;
  }
  var unit = val('DISTANCE_UNIT');
  var types = val('AIRPORT_TYPES');
  return {
    airportTypes: types === 'L' ? 'L' : 'LM',
    rangeNm: rangeSetting(val('RADAR_RANGE')),           // 0 = fit the runways
    sweepMode: parseInt(val('SWEEP_MODE'), 10),
    slots: DEFAULT_SLOTS.map(function(d, i) { return choice('SLOT_' + (i + 1), d); }),
    people: PEOPLE_KEYS.map(function(k) { return choice(k, 'auto'); }),   // auto, off or an id
    showPeople: toggle('SHOW_PEOPLE', true),             // on the radar
    addressLines: toggle('ADDRESS_LINES', true),         // in full, at the bottom
    hideNames: toggle('HIDE_NAMES', false),
    fullRadar: toggle('FULL_RADAR', false),              // fills the screen
    cornerDistance: choice('PERSON_SHOWS', 'address') === 'distance',
    distanceUnit: DISTANCE_UNITS.indexOf(unit) !== -1 ? unit : 'km'
  };
}

function stored() {
  try { return JSON.parse(localStorage.getItem('clay-settings')) || {}; } catch (e) { return {}; }
}

// Clay stores only what was on the page. Puts back the location sharing
// choices from before, for when that section was hidden.
var SHARING_KEYS = PEOPLE_KEYS.concat(['ADDRESS_LINES', 'HIDE_NAMES', 'SHOW_PEOPLE', 'PERSON_SHOWS', 'DISTANCE_UNIT']);
function keepSharing(before) {
  var now = stored(), changed = false;
  SHARING_KEYS.forEach(function(k) {
    if (now[k] !== undefined || before[k] === undefined) return;
    now[k] = before[k];
    changed = true;
  });
  if (changed) localStorage.setItem('clay-settings', JSON.stringify(now));
}

module.exports = { get: get, stored: stored, keepSharing: keepSharing, rangeSetting: rangeSetting, DEFAULT_SLOTS: DEFAULT_SLOTS, DEFAULT_RANGE_NM: DEFAULT_RANGE_NM };
