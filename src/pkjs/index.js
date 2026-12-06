// ATC Radar — phone side.
//
//  * Settings page (Clay).
//  * Weather from the Pebble app's weather plugin (Open-Meteo on old apps).
//  * Nearest airport and runways from the bundled OurAirports list, rivers
//    from OpenStreetMap; looked up again only when the phone has moved.
//  * Live ADS-B traffic for the radar sweep, when the watch asks for it.
var Clay = require('@rebble/clay');
var clayConfig = require('./config');
var keys = require('message_keys');
var airport = require('./airport');
var phoneLocation = require('./location');
var traffic = require('./traffic');
var weather = require('./weather');

// eslint-disable-next-line no-unused-vars
var clay = new Clay(clayConfig);

var POSITION_CHECK_MS = 10 * 60 * 1000;   // also drives river retries

function checkPosition(force) {
  phoneLocation.getPosition(function(pos) {
    if (!pos) { if (!airport.currentMap()) airport.sendStatus('NO GPS'); return; }
    airport.update(pos, force);
    phoneLocation.updateCity(pos);
  });
}

Pebble.addEventListener('ready', function() {
  airport.resendCached();
  weather.start(phoneLocation.getPosition);
  checkPosition(false);
  setInterval(function() { checkPosition(false); }, POSITION_CHECK_MS);
});

Pebble.addEventListener('appmessage', function(e) {
  var p = e && e.payload;
  if (p && (p[keys.REQUEST_TRAFFIC] !== undefined || p.REQUEST_TRAFFIC !== undefined)) {
    traffic.request(airport.currentMap());
  }
});

// Range or airport type may have changed: rebuild the map once Clay has
// stored the new values.
Pebble.addEventListener('webviewclosed', function() {
  setTimeout(function() { checkPosition(true); }, 500);
});
