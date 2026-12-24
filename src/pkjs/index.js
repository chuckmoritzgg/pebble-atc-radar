// ATC Radar — phone side.
//
//  * Settings page (Clay).
//  * Weather from the Pebble app's weather plugin (Open-Meteo on old apps).
//  * Nearest airport, runways and rivers from bundled data (OurAirports,
//    Natural Earth); looked up again only when the phone has moved.
//  * Complications and shared locations from Pebble plugins.
//  * Live ADS-B traffic for the radar sweep, when the watch asks for it.
var Clay = require('@rebble/clay');
var config = require('./config');
var keys = require('message_keys');
var airport = require('./airport');
var complications = require('./complications');
var phoneLocation = require('./location');
var settings = require('./settings');
var traffic = require('./traffic');
var weather = require('./weather');

// The page lists the installed plugins and the people sharing, so it is built
// again each time it opens. This listener is registered before Clay's own,
// which opens the page.
function buildConfig() {
  var watch = Pebble.getActiveWatchInfo && Pebble.getActiveWatchInfo();
  return config.build({
    round: !!watch && watch.platform === 'gabbro',
    plugins: complications.pluginOptions(),
    people: complications.cachedPeople(),
    sharing: complications.sharingInstalled(),
    current: settings.get()
  });
}
Pebble.addEventListener('showConfiguration', function() {
  try { clay.config = buildConfig(); }
  catch (e) { console.log('Settings page lists: ' + e.message); }
});
var storedBefore = {};
Pebble.addEventListener('webviewclosed', function() { storedBefore = settings.stored(); });
var clay = new Clay(config.build());

var POSITION_CHECK_MS = 10 * 60 * 1000;

function checkPosition(force) {
  phoneLocation.getPosition(function(pos) {
    if (!pos) { if (!airport.currentMap()) airport.sendStatus('NO GPS'); return; }
    airport.update(pos, force);
    complications.setPosition(pos);
    phoneLocation.updateCity(pos);
  });
}

Pebble.addEventListener('ready', function() {
  airport.resendCached();
  weather.start(phoneLocation.getPosition);
  airport.onMap(complications.mapChanged);
  complications.start();
  checkPosition(false);
  setInterval(function() { checkPosition(false); }, POSITION_CHECK_MS);
});

Pebble.addEventListener('appmessage', function(e) {
  var p = e && e.payload;
  if (p && (p[keys.REQUEST_TRAFFIC] !== undefined || p.REQUEST_TRAFFIC !== undefined)) {
    traffic.request(airport.currentMap());
  }
});

// Slots, range or airport type may have changed: start again once Clay has
// stored the new values.
Pebble.addEventListener('webviewclosed', function() {
  settings.keepSharing(storedBefore);
  setTimeout(function() {
    complications.start();
    checkPosition(true);
  }, 500);
});
