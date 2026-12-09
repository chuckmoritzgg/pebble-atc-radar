// settings.js — read the settings page's values on the phone. Clay keeps
// them in localStorage under "clay-settings", keyed by message key.
// Radar range in NM; 5 NM until the settings page has been saved.
var DEFAULT_RANGE_NM = 5;
function rangeSetting(v) {
  var n = parseInt(v, 10);
  return isNaN(n) || n < 0 ? DEFAULT_RANGE_NM : n;
}

function get() {
  var raw = {};
  try { raw = JSON.parse(localStorage.getItem('clay-settings')) || {}; } catch (e) {}
  function val(k) {
    var v = raw[k];
    return v && typeof v === 'object' && v.value !== undefined ? v.value : v;
  }
  var types = val('AIRPORT_TYPES');
  return {
    airportTypes: types === 'L' ? 'L' : 'LM',
    rangeNm: rangeSetting(val('RADAR_RANGE')),           // 0 = fit the runways
    sweepMode: parseInt(val('SWEEP_MODE'), 10)
  };
}

module.exports = { get: get, rangeSetting: rangeSetting, DEFAULT_RANGE_NM: DEFAULT_RANGE_NM };
