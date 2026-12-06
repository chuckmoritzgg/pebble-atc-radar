// ATC Radar — phone side.
//
//  * Settings page (Clay) for sweep mode, target fade and step goal.
//  * Weather from the Pebble app's weather plugin (Open-Meteo on old apps).
//  * Nearest aerodrome with an ICAO code, and its runways and rivers, from
//    OpenStreetMap; looked up again only when the phone has moved.
var Clay = require('@rebble/clay');
var clayConfig = require('./config');
var airport = require('./airport');
var phoneLocation = require('./location');
var weather = require('./weather');

// eslint-disable-next-line no-unused-vars
var clay = new Clay(clayConfig);

var POSITION_CHECK_MS = 30 * 60 * 1000;

function checkPosition() {
  phoneLocation.getPosition(function(pos) {
    if (!pos) { airport.sendStatus('NO GPS'); return; }
    airport.update(pos);
    phoneLocation.updateCity(pos);
  });
}

Pebble.addEventListener('ready', function() {
  airport.resendCached();
  weather.start(phoneLocation.getPosition);
  checkPosition();
  setInterval(checkPosition, POSITION_CHECK_MS);
});
