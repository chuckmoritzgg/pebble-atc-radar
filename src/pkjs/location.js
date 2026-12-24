// location.js — the phone's position, and the town name shown above the
// weather (Nominatim reverse geocoding, cached per position).
var keys = require('message_keys');
var geo = require('./geo');
var messaging = require('./messaging');

var CITY_CACHE_KEY = 'atc-radar-city-v1';

// callback({ lat, lon }) or callback(null) when there is no fix.
function getPosition(callback, maxAgeMs) {
  if (!navigator.geolocation) { callback(null); return; }
  navigator.geolocation.getCurrentPosition(function(pos) {
    callback({ lat: pos.coords.latitude, lon: pos.coords.longitude });
  }, function(err) {
    console.log('Geolocation error: ' + err.message);
    callback(null);
  }, {
    enableHighAccuracy: false,
    timeout: 15000,
    maximumAge: maxAgeMs || 30 * 60 * 1000
  });
}

function sendCity(city) {
  var dict = {};
  dict[keys.CITY] = city;
  messaging.send(dict);
}

function updateCity(pos) {
  var cached = null;
  try { cached = JSON.parse(localStorage.getItem(CITY_CACHE_KEY)); } catch (e) {}
  if (cached && geo.distanceM(pos.lat, pos.lon, cached.lat, cached.lon) < 2000) return;

  var url = 'https://nominatim.openstreetmap.org/reverse?format=json&zoom=10&addressdetails=1' +
            '&lat=' + encodeURIComponent(pos.lat) + '&lon=' + encodeURIComponent(pos.lon);
  var xhr = new XMLHttpRequest();
  xhr.open('GET', url, true);
  xhr.onload = function() {
    if (xhr.status !== 200) { console.log('Nominatim HTTP ' + xhr.status); return; }
    try {
      var addr = JSON.parse(xhr.responseText).address || {};
      var city = addr.city || addr.town || addr.village || addr.municipality || addr.county || '';
      city = city.substring(0, 23);
      if (!city) return;
      localStorage.setItem(CITY_CACHE_KEY, JSON.stringify({ lat: pos.lat, lon: pos.lon, city: city }));
      sendCity(city);
    } catch (e) {
      console.log('Nominatim parse error: ' + e.message);
    }
  };
  xhr.onerror = function() { console.log('Nominatim request failed'); };
  xhr.send();
}

module.exports = { getPosition: getPosition, updateCity: updateCity };
