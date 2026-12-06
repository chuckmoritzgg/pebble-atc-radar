// settings.js — read the settings page's values on the phone. Clay keeps
// them in localStorage under "clay-settings", keyed by message key.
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
    rangeNm: parseInt(val('RADAR_RANGE'), 10) || 0,      // 0 = fit the runways
    sweepMode: parseInt(val('SWEEP_MODE'), 10)
  };
}

module.exports = { get: get };
