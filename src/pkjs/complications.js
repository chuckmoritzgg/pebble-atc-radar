// complications.js — fills the watchface's slots from Pebble plugins.
//
// A slot setting is one of
//   off, steps, hr, utc, wx,
//   alarm                       drawn by the watch itself
//   p1 to p4                    a person from the Location Sharing plugin
//   pref:N                      the Nth complication chosen in the Pebble app
//   x:category/item/property    any other plugin's reading
// The watch gets a label and a value for the last three kinds, PEOPLE for the
// scope, and the address lines at the bottom as slots 10 to 13.
var keys = require('message_keys');
var airport = require('./airport');
var messaging = require('./messaging');
var people = require('./people');
var phoneLocation = require('./location');
var settings = require('./settings');

var PEOPLE_CACHE_KEY = 'atc-radar-people-v1';   // names for the settings page
var MAX_LABEL_BYTES = 15, MAX_VALUE_BYTES = 63; // COMP_* sizes in src/c/slots.h
var PERSON_SLOTS = ['p1', 'p2', 'p3', 'p4'];
var LINE_SLOT = settings.DEFAULT_SLOTS.length;
var POSITION_MAX_AGE_MS = 5 * 60 * 1000;

var subs = [];
var sent = {};
var generation = 0;      // a late answer to an old subscription is ignored
var sharing = null;      // people from the plugin; null until it has answered
var sharingError = '';
var here = null, hereTime = 0;

function hasPlugins() { return typeof Pebble.subscribeToSource === 'function'; }

function clip(s, max) {
  return decodeURIComponent(escape(String.fromCharCode.apply(null, people.utf8(String(s), max))));
}

// Sends only what changed; a message that got lost goes out again next time.
function sendOnce(id, dict) {
  var key = JSON.stringify(dict);
  if (sent[id] === key) return;
  sent[id] = key;
  messaging.send(dict, function() { if (sent[id] === key) delete sent[id]; });
}

function sendSlot(slot, label, value, time) {
  var dict = {};
  dict[keys.COMP_SLOT] = slot;
  dict[keys.COMP_LABEL] = clip(label, MAX_LABEL_BYTES);
  dict[keys.COMP_VALUE] = clip(value, MAX_VALUE_BYTES);
  dict[keys.COMP_TIME] = time || 0;
  sendOnce('slot' + slot, dict);
}

function errorText(err) {
  var code = err && err.code;
  if (code === 'PERMISSION_DENIED') return 'ALLOW';
  if (code === 'PLUGIN_UNAVAILABLE') return 'SETUP';
  return '--';
}

// ── Any plugin reading ──────────────────────────────────────────────────────
function two(n) { return (n < 10 ? '0' : '') + n; }

function readingText(payload) {
  if (!payload) return '';
  if (payload.shortText && payload.shortText.text) return String(payload.shortText.text);
  var n = payload.numericValue;
  if (n && typeof n.value === 'number') {
    var v = Math.abs(n.value) < 10 ? Math.round(n.value * 10) / 10 : Math.round(n.value);
    return v + (n.unit || '');
  }
  if (payload.timestamp && payload.timestamp.value) {
    var d = new Date(payload.timestamp.value * 1000);
    return two(d.getHours()) + ':' + two(d.getMinutes());
  }
  if (payload.boolean) return payload.boolean.value ? 'ON' : 'OFF';
  return '';
}

function words(s) { return s.replace(/_/g, ' '); }

function readingLabel(instance, property) {
  var name = property === 'name' ? '' : readingText((instance.properties || {}).name);
  return name || words(property);
}

function parseReading(choice) {
  var m = /^x:([^\/]+)\/([^\/]+)\/(.+)$/.exec(choice);
  return m ? { category: m[1], item: m[2], property: m[3], index: 0 } : null;
}

// Subscribes, tolerating an older Pebble app that throws. Returns a handle.
function subscribe(request) {
  var gen = generation, live = true, handle = null;
  function guard(fn) {
    return function(arg) { if (live && gen === generation) fn(arg); };
  }
  request.onData = guard(request.onData);
  request.onError = guard(request.onError);
  try { handle = Pebble.subscribeToSource(request); }
  catch (e) { console.log('Subscribe failed: ' + e.message); request.onError({ code: 'UNKNOWN' }); }
  return {
    unsubscribe: function() {
      live = false;
      if (handle && handle.unsubscribe) handle.unsubscribe();
    }
  };
}

function subscribeReading(slot, r) {
  var gotData = false;
  return subscribe({
    category: r.category,
    item: r.item,
    properties: r.property === 'name' ? ['name'] : ['name', r.property],
    onData: function(update) {
      var instance = ((update && update.instances) || [])[r.index];
      if (!instance) { sendSlot(slot, words(r.property), '--'); return; }
      gotData = true;
      sendSlot(slot, readingLabel(instance, r.property),
               readingText((instance.properties || {})[r.property]) || '--');
    },
    onError: function(err) {
      console.log(r.category + '/' + r.item + ': ' + JSON.stringify(err));
      if (!gotData) sendSlot(slot, words(r.property), errorText(err));   // else keep the last value
    }
  });
}

// The complications the user ordered under Settings > Plugins in the Pebble app.
function subscribePreferred(slots) {      // [{ slot, n }]
  var inner = [], last = '';
  subs.push(subscribe({
    category: 'preferences',
    item: 'complications',
    onData: function(update) {
      var instances = (update && update.instances) || [];
      var readings = instances.map(function(i) {
        var p = i.properties || {};
        return {
          category: readingText(p.category), item: readingText(p.item), property: readingText(p.property),
          index: p.index && p.index.numericValue ? p.index.numericValue.value : 0
        };
      });
      var now = JSON.stringify(readings);
      if (now === last) return;
      last = now;
      inner.forEach(function(s) { s.unsubscribe(); });
      inner = [];
      slots.forEach(function(s) {
        var r = readings[s.n];
        if (r) inner.push(subscribeReading(s.slot, r));
        else sendSlot(s.slot, 'Pebble ' + (s.n + 1), '--');
      });
    },
    onError: function(err) {
      if (last) return;
      slots.forEach(function(s) { sendSlot(s.slot, 'Pebble ' + (s.n + 1), errorText(err)); });
    }
  }));
  subs.push({ unsubscribe: function() { inner.forEach(function(s) { s.unsubscribe(); }); } });
}

// ── People ──────────────────────────────────────────────────────────────────
function cachedPeople() {
  try { return JSON.parse(localStorage.getItem(PEOPLE_CACHE_KEY)) || []; } catch (e) { return []; }
}

// Empty lines give their room back to the scope.
function sendLines(picked, s) {
  picked.forEach(function(person, i) {
    var p = s.addressLines && person;
    if (p) sendSlot(LINE_SLOT + i, p.label, people.whereText(p, here, s.distanceUnit), people.roundTime(p.time));
    else sendSlot(LINE_SLOT + i, '', '');
  });
}

function renderPeople() {
  var s = settings.get();
  var picked = people.pick(sharing || [], s.people);
  if (s.hideNames) {
    picked = picked.map(function(p) {
      if (!p) return p;
      var anonymous = {};
      Object.keys(p).forEach(function(k) { anonymous[k] = p[k]; });
      anonymous.label = '';
      return anonymous;
    });
  }
  s.slots.forEach(function(choice, slot) {
    var i = PERSON_SLOTS.indexOf(choice);
    if (i === -1) return;
    var p = picked[i];
    if (p) { sendSlot(slot, p.label, people.valueText(p, here, s.distanceUnit, s.cornerDistance), people.roundTime(p.time)); return; }
    var known = cachedPeople().filter(function(c) { return c.id === s.people[i]; })[0];
    var label = known ? known.name.split(/\s+/)[0] : 'Person ' + (i + 1);
    sendSlot(slot, s.hideNames ? '' : label, sharingError || '--');
  });
  if (sharing || !s.addressLines) sendLines(picked, s);
  // Until the plugin has answered, the watch keeps the positions it has.
  if (s.showPeople && !sharing) return;
  var dict = {};
  dict[keys.PEOPLE] = people.encode(s.showPeople ? picked : [], airport.currentMap());
  sendOnce('people', dict);
}

function refreshPosition() {
  if (Date.now() - hereTime < POSITION_MAX_AGE_MS) return;
  hereTime = Date.now();
  phoneLocation.getPosition(function(pos) { if (pos) setPosition(pos); }, POSITION_MAX_AGE_MS);
}

function subscribePeople(needsPosition) {
  subs.push(subscribe({
    category: 'people',
    item: 'location',
    properties: ['name', 'nickname', 'place', 'address', 'latitude', 'longitude', 'updatedAt'],
    onData: function(update) {
      sharing = ((update && update.instances) || []).map(people.parse);
      sharingError = '';
      if (sharing.length) {
        localStorage.setItem(PEOPLE_CACHE_KEY, JSON.stringify(sharing.map(function(p) {
          return { id: p.id, name: p.name };
        })));
      }
      if (needsPosition) refreshPosition();
      renderPeople();
    },
    onError: function(err) {
      console.log('people/location: ' + JSON.stringify(err));
      if (sharing) return;             // keep the last known positions
      sharingError = errorText(err);
      // Plugin removed: clear the people the watch still has.
      if (err && err.code === 'PLUGIN_UNAVAILABLE' && !sharingInstalled()) sharing = [];
      renderPeople();
    }
  }));
}

// ── Lifecycle ───────────────────────────────────────────────────────────────
function start() {
  generation++;
  subs.forEach(function(s) { s.unsubscribe(); });
  subs = [];
  sent = {};
  var s = settings.get();
  var preferred = [], personInSlot = false;
  s.slots.forEach(function(choice, slot) {
    var reading = parseReading(choice), pref = /^pref:(\d)$/.exec(choice);
    if (!reading && !pref && PERSON_SLOTS.indexOf(choice) === -1) return;
    if (!hasPlugins()) { sendSlot(slot, 'Plugins', 'SETUP'); return; }
    if (reading) subs.push(subscribeReading(slot, reading));
    else if (pref) preferred.push({ slot: slot, n: Number(pref[1]) });
    else personInSlot = true;
  });
  if (preferred.length) subscribePreferred(preferred);
  if (hasPlugins() && (personInSlot || s.showPeople || s.addressLines)) subscribePeople(personInSlot || s.addressLines);
  if (hasPlugins() && (sharing || !s.showPeople || !s.addressLines)) renderPeople();
}

function setPosition(pos) {
  here = pos;
  hereTime = Date.now();
  if (sharing) renderPeople();
}

// The map moved to another airport, so positions on the scope change.
function mapChanged() { if (sharing) renderPeople(); }

// ── For the settings page ───────────────────────────────────────────────────
var DRAWABLE = ['shortText', 'numericValue', 'timestamp', 'boolean'];

function installedPlugins() {
  var plugins = [];
  try { plugins = Pebble.enumeratePlugins(); } catch (e) {}
  return Array.isArray(plugins) ? plugins : [];
}

// Is a plugin installed that can tell where people are?
function sharingInstalled() {
  if (sharing && sharing.length) return true;      // it has answered
  return installedPlugins().some(function(plugin) {
    return (plugin.sources || []).some(function(source) {
      return source.category === 'people' && (source.items || []).indexOf('location') !== -1;
    });
  });
}

// [{ label, value }] for every reading the installed plugins offer.
function pluginOptions() {
  var out = [], seen = {};
  installedPlugins().forEach(function(plugin) {
    (plugin.sources || []).forEach(function(source) {
      if (source.category === 'people' || source.category === 'preferences') return;
      (source.items || []).forEach(function(item) {
        var props = source.properties || {};
        Object.keys(props).forEach(function(prop) {
          var ok = (props[prop] || []).some(function(s) { return DRAWABLE.indexOf(s) !== -1; });
          var value = 'x:' + source.category + '/' + item + '/' + prop;
          if (!ok || seen[value]) return;
          seen[value] = true;
          out.push({ label: words(item) + ': ' + words(prop), value: value });
        });
      });
    });
  });
  return out.sort(function(a, b) { return a.label < b.label ? -1 : a.label > b.label ? 1 : 0; });
}

module.exports = {
  start: start, setPosition: setPosition, mapChanged: mapChanged,
  pluginOptions: pluginOptions, sharingInstalled: sharingInstalled, cachedPeople: cachedPeople,
  readingText: readingText, parseReading: parseReading
};
