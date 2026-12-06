// weather.js — current weather for the watch.
//
// Uses the Pebble app's weather plugin (Pebble.subscribeToSource), which
// reports the weather for the user's first location in the Pebble app and
// pushes again whenever it changes, so there is nothing to poll and no API key.
// On an older Pebble app without plugins, falls back to Open-Meteo every 30 min.
var keys = require('message_keys');
var messaging = require('./messaging');

// Plugin conditions are words; the watch shows short METAR-style codes.
var CONDITION_CODES = [
  [/thunder/i, 'TS'], [/hail/i, 'GR'], [/freezing rain/i, 'FZRA'], [/sleet/i, 'PL'],
  [/snow shower/i, 'SHSN'], [/snow/i, 'SN'], [/shower/i, 'SHRA'], [/drizzle/i, 'DZ'],
  [/heavy rain/i, 'RA+'], [/rain/i, 'RA'], [/fog/i, 'FG'], [/mist/i, 'BR'], [/haze/i, 'HZ'],
  [/overcast/i, 'OVC'], [/mostly cloudy/i, 'BKN'], [/partly cloudy|partly sunny/i, 'SCT'],
  [/cloud/i, 'BKN'], [/clear|sunny|fair/i, 'CLR'], [/wind/i, 'WIND']
];

// Plugin values may be plain strings or wrapped, e.g. { value: 'Cloudy' }.
function textOf(v) {
  if (v === null || v === undefined) return '';
  if (typeof v === 'string' || typeof v === 'number') return String(v);
  if (typeof v === 'object') {
    var fields = ['value', 'text', 'shortText', 'longText', 'name', 'description'];
    for (var i = 0; i < fields.length; i++) {
      if (v[fields[i]] !== undefined && v[fields[i]] !== v) {
        var t = textOf(v[fields[i]]);
        if (t) return t;
      }
    }
    for (var k in v) {
      if (v.hasOwnProperty(k) && typeof v[k] === 'string' && v[k] && !/unit|icon|id/i.test(k)) return v[k];
    }
  }
  return '';
}

function conditionCode(text) {
  text = textOf(text);
  for (var i = 0; i < CONDITION_CODES.length; i++) {
    if (CONDITION_CODES[i][0].test(text)) return CONDITION_CODES[i][1];
  }
  return text.toUpperCase().substring(0, 8) || 'WX';
}

// The plugin reports in the unit the user chose in the Pebble app. Aviation
// weather is in Celsius, so convert.
function toCelsius(reading) {
  if (reading === null || reading === undefined) return NaN;
  var value = reading, unit = '';
  if (typeof reading === 'object') {
    value = reading.value;
    unit = reading.unit || '';
  }
  value = Number(value);
  if (/F/.test(unit)) value = (value - 32) * 5 / 9;
  return Math.round(value);
}

function sendWeather(tempC, code) {
  var dict = {};
  if (!isNaN(tempC)) dict[keys.TEMPERATURE] = tempC;
  dict[keys.CONDITIONS] = code;
  messaging.send(dict);
}

function sendStatus(text) {
  var dict = {};
  dict[keys.CONDITIONS] = text;
  messaging.send(dict);
}

function subscribePlugin() {
  Pebble.subscribeToSource({
    category: 'weather',
    item: 'location',
    properties: ['temperature', 'condition'],
    onData: function(update) {
      var here = update && update.instances && update.instances[0];
      if (!here || !here.properties) { sendStatus('NO WX'); return; }
      var temp = here.properties.temperature;
      var cond = here.properties.condition;
      console.log('Weather plugin: ' + JSON.stringify(here.properties));
      var reading = temp && temp.numericValue;
      if (reading !== undefined && typeof reading !== 'object' && temp.unit) {
        reading = { value: reading, unit: temp.unit };
      }
      var condText = cond && (cond.shortText !== undefined ? cond.shortText : cond);
      sendWeather(toCelsius(reading), conditionCode(condText));
    },
    onError: function(err) {
      // The subscription stays alive; the next update can still succeed.
      console.log('Weather plugin error: ' + JSON.stringify(err));
    }
  });
}

// ── Fallback: Open-Meteo by phone location ──────────────────────────────────
var WMO_CODES = {
  0: 'CLR', 1: 'FEW', 2: 'SCT', 3: 'OVC', 45: 'FG', 48: 'FZFG',
  51: 'DZ', 53: 'DZ', 55: 'DZ+', 56: 'FZDZ', 57: 'FZDZ+',
  61: 'RA', 63: 'RA', 65: 'RA+', 66: 'FZRA', 67: 'FZRA+',
  71: 'SN', 73: 'SN', 75: 'SN+', 77: 'SG', 80: 'SHRA', 81: 'SHRA', 82: 'SHRA+',
  85: 'SHSN', 86: 'SHSN+', 95: 'TS', 96: 'TSGR', 99: 'TSGR+'
};

function fetchOpenMeteo(lat, lon) {
  var url = 'https://api.open-meteo.com/v1/forecast?latitude=' + encodeURIComponent(lat) +
            '&longitude=' + encodeURIComponent(lon) + '&current=temperature_2m,weather_code';
  var xhr = new XMLHttpRequest();
  xhr.open('GET', url, true);
  xhr.onload = function() {
    try {
      var cur = JSON.parse(xhr.responseText).current || {};
      sendWeather(Math.round(cur.temperature_2m),
                  WMO_CODES.hasOwnProperty(cur.weather_code) ? WMO_CODES[cur.weather_code] : 'WX');
    } catch (e) {
      sendStatus('WX ERR');
    }
  };
  xhr.onerror = function() { sendStatus('WX ERR'); };
  xhr.send();
}

function start(getPosition) {
  if (typeof Pebble.subscribeToSource === 'function') {
    subscribePlugin();
    return;
  }
  console.log('Weather plugin not available, using Open-Meteo');
  function poll() {
    getPosition(function(pos) {
      if (pos) fetchOpenMeteo(pos.lat, pos.lon);
      else sendStatus('LOC ERR');
    });
  }
  poll();
  setInterval(poll, 30 * 60 * 1000);
}

module.exports = { start: start, conditionCode: conditionCode, toCelsius: toCelsius, textOf: textOf };
