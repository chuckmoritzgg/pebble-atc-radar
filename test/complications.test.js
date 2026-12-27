// Tests for the complications and shared locations. Run: node test/complications.test.js
// The plugin updates are synthetic, shaped like the Location Sharing plugin's.
var assert = require('assert');
var path = require('path');
var Module = require('module');

var KEYS = {};
require('../package.json').pebble.messageKeys.forEach(function(k, i) { KEYS[k] = 10000 + i; });
var load = Module._load;
Module._load = function(req) { return req === 'message_keys' ? KEYS : load.apply(this, arguments); };

var store = {}, subs = [], messages = [], failSends = false;
global.localStorage = {
  getItem: function(k) { return store.hasOwnProperty(k) ? store[k] : null; },
  setItem: function(k, v) { store[k] = String(v); }
};
global.Pebble = {
  subscribeToSource: function(r) { subs.push(r); return { unsubscribe: function() { r.closed = true; } }; },
  sendAppMessage: function(d, ok, bad) { messages.push(d); if (failSends) bad({}); else ok(); },
  enumeratePlugins: function() {
    return [{ uuid: 'u', name: 'Stocks', sources: [
      { category: 'finance', items: ['stock'], properties: { price: ['numericValue'], chart: ['image'] } },
      { category: 'people', items: ['location'], properties: { name: ['shortText'] } }
    ] }];
  }
};
function src(f) { return require(path.join(__dirname, '../src/pkjs', f)); }
var people = src('people.js'), comp = src('complications.js'), config = src('config.js'), settings = src('settings.js');

function reset(clay) {
  store = {
    'clay-settings': JSON.stringify(clay || {}),
    'atc-radar-airport-v4': JSON.stringify({ map: { icao: 'EDDL', lat: 51.2895, lon: 6.7668 } })
  };
  subs = []; messages = []; failSends = false;
}
function open(category) { return subs.filter(function(s) { return !s.closed && s.category === category; }); }
function slot(n) {
  return messages.filter(function(m) { return m[KEYS.COMP_SLOT] === n; }).map(function(m) {
    return m[KEYS.COMP_LABEL] + '|' + m[KEYS.COMP_VALUE];
  });
}
function person(id, name, lat, lon, extra) {
  var p = { name: { shortText: { text: name } }, latitude: { numericValue: { value: lat } },
            longitude: { numericValue: { value: lon } }, updatedAt: { timestamp: { value: 1700000100 } } };
  Object.keys(extra || {}).forEach(function(k) { p[k] = { shortText: { text: extra[k] } }; });
  return { instanceId: id, properties: p };
}

var tests = [];
function test(name, fn) { tests.push([name, fn]); }

test('defaults keep the old readouts and need no slot subscription', function() {
  reset();
  assert.deepStrictEqual(settings.get().slots, ['steps', 'hr', 'utc', 'wx', 'off', 'off', 'off', 'off', 'off', 'off']);
  assert.strictEqual(settings.get().showPeople, true);
  comp.start();
  assert.strictEqual(subs.length, 1);
  assert.strictEqual(subs[0].category + '/' + subs[0].item, 'people/location');
});

test('picking two people', function() {
  var a = { id: 'a' }, b = { id: 'b' }, c = { id: 'c' }, all = [a, b, c];
  assert.deepStrictEqual(people.pick(all, ['auto', 'auto']), [a, b]);
  assert.deepStrictEqual(people.pick(all, ['auto', 'a']), [b, a]);
  assert.deepStrictEqual(people.pick(all, ['off', 'auto']), [null, a]);
  assert.deepStrictEqual(people.pick(all, ['gone', 'c']), [null, c]);
  assert.deepStrictEqual(people.pick([a], ['auto', 'auto']), [a, null]);
});

test('distances', function() {
  assert.strictEqual(people.distanceText(40, 'km'), 'here');
  assert.strictEqual(people.distanceText(840, 'km'), '850m');
  assert.strictEqual(people.distanceText(3240, 'km'), '3.2km');
  assert.strictEqual(people.distanceText(9960, 'km'), '10km');
  assert.strictEqual(people.distanceText(18520, 'nm'), '10NM');
});

test('scope record: position, far away, name bytes', function() {
  var ad = { lat: 51.2895, lon: 6.7668 };
  var p = { lat: 51.2895 + 0.09, lon: 6.7668, time: 1700000100, label: 'Jürgen-Karl' };
  var b = people.encode([null, p], ad);
  assert.strictEqual(b.length, 20);
  assert.deepStrictEqual(b.slice(0, 4), [1, 1, 0, 0]);
  assert(Math.abs(b[4] + 256 * b[5] - 1000) < 5);                    // 10 km north
  assert(b.every(function(v) { return v >= 0 && v < 256; }));
  assert.strictEqual(Buffer.from(b.slice(10)).toString('utf8'), 'Jürgen-Ka');   // ü is two bytes
  var far = people.encode([{ lat: -33.9, lon: 151.2, time: 0, label: 'S' }], ad);
  var x = Buffer.from(far).readInt16LE(2), y = Buffer.from(far).readInt16LE(4);
  assert(Math.max(Math.abs(x), Math.abs(y)) === 30000);
  assert.deepStrictEqual(people.encode([p], null), [0]);             // no airport yet
});

test('two people in slots and on the scope, without repeats', function() {
  reset({ SLOT_1: 'p1', SLOT_4: 'p2' });
  global.navigator || Object.defineProperty(global, 'navigator', { value: {}, configurable: true });
  comp.start();
  comp.setPosition({ lat: 51.2, lon: 6.8 });
  var update = { instances: [
    person('1', 'Anna Example', 51.2, 6.9, { nickname: 'my wife' }),
    person('2', 'Ben Example', 51.3, 6.8, { place: 'Home' })
  ] };
  open('people')[0].onData(update);
  assert.deepStrictEqual(slot(0), ['wife|7.0km']);                  // no address
  assert.deepStrictEqual([slot(10), slot(11)], [['wife|7.0km'], ['Ben|Home']]);
  assert.deepStrictEqual(slot(3), ['Ben|Home']);
  var n = messages.length;
  assert.strictEqual(messages[n - 1][KEYS.PEOPLE][0], 2);
  open('people')[0].onData(update);
  assert.strictEqual(messages.length, n);                            // nothing changed
  open('people')[0].onError({ code: 'TIMEOUT' });
  assert.strictEqual(messages.length, n);                            // keeps the last positions
  assert.deepStrictEqual(comp.cachedPeople()[0], { id: '1', name: 'Anna Example' });
});

test('four people: a line each, and only for those there are', function() {
  function who(n) { return person(String(n), 'P' + n + ' Example', 51.2 + n / 100, 6.9, { place: 'Place ' + n }); }
  reset({ SLOT_5: 'p4' });
  comp.start();
  open('people')[0].onData({ instances: [who(1)] });
  assert.deepStrictEqual([10, 11, 12, 13].map(function(n) { return slot(n).pop(); }), ['P1|Place 1', '|', '|', '|']);
  assert.strictEqual(slot(4).pop(), 'Person 4|--');
  open('people')[0].onData({ instances: [1, 2, 3, 4, 5].map(who) });
  assert.deepStrictEqual([10, 11, 12, 13].map(function(n) { return slot(n).pop(); }),
                         ['P1|Place 1', 'P2|Place 2', 'P3|Place 3', 'P4|Place 4']);
  assert.strictEqual(slot(4).pop(), 'P4|Place 4');
  var rec = messages.filter(function(m) { return m[KEYS.PEOPLE]; }).pop()[KEYS.PEOPLE];
  assert.deepStrictEqual([rec[0], rec.length, rec[1 + 3 * 19]], [4, 77, 3]);
});

test('address: named place first, then street and town', function() {
  var p = { place: '', address: 'Example Str. 12, 40212 Düsseldorf, Germany', lat: 51.2, lon: 6.9 };
  assert.strictEqual(people.whereText(p, null, 'km'), 'Example Str. 12, Düsseldorf');
  assert.strictEqual(people.valueText(p, null, 'km', false), 'Example Str. 12');
  assert.strictEqual(people.valueText(p, { lat: 51.2, lon: 6.8 }, 'km', true), '7.0km');
  assert.strictEqual(people.valueText({ address: 'Friedrich-Ebert-Straße 124\n40210 Düsseldorf' }, null, 'km'), 'Friedrich-Ebert-Str. 124');
  assert.strictEqual(people.whereText({ address: 'Hauptstrasse 1\n40210 Köln' }, null, 'km'), 'Hauptstrasse 1, Köln');
  p.place = 'Home';
  assert.strictEqual(people.whereText(p, null, 'km'), 'Home');
  assert.strictEqual(people.whereText({ place: '', address: '1 Washington Sq, San Jose, CA 95192' }, null, 'km'),
                     '1 Washington Sq, San Jose');
});

test('radar off keeps the address lines, and the other way round', function() {
  var update = { instances: [person('1', 'Anna', 51.2, 6.9, { address: 'Example Str. 1, 40212 Düsseldorf' })] };
  reset({ SHOW_PEOPLE: false });
  comp.start();
  open('people')[0].onData(update);
  assert.strictEqual(slot(10).pop(), 'Anna|Example Str. 1, Düsseldorf');
  assert(messages.every(function(m) { return !m[KEYS.PEOPLE] || m[KEYS.PEOPLE][0] === 0; }));
  reset({ ADDRESS_LINES: false });
  comp.start();
  open('people')[0].onData(update);
  assert.deepStrictEqual(slot(10), ['|']);
  assert.strictEqual(messages[messages.length - 1][KEYS.PEOPLE][0], 1);
});

test('hidden names', function() {
  reset({ HIDE_NAMES: true, SLOT_5: 'p1' });
  comp.start();
  open('people')[0].onData({ instances: [person('1', 'Anna', 51.2, 6.9, { place: 'Home' })] });
  assert.strictEqual(slot(4).pop(), '|Home');
  assert.strictEqual(slot(10).pop(), '|Home');
  assert.strictEqual(JSON.stringify(messages).indexOf('Anna'), -1);
  var rec = messages.filter(function(m) { return m[KEYS.PEOPLE]; }).pop()[KEYS.PEOPLE];
  assert.deepStrictEqual(rec.slice(10), [0, 0, 0, 0, 0, 0, 0, 0, 0, 0]);
  store['clay-settings'] = '{}';
  comp.start();                                                      // names come back at once
  assert.strictEqual(slot(10).pop(), 'Anna|Home');
});

test('hiding people clears the scope', function() {
  reset({ SHOW_PEOPLE: false, ADDRESS_LINES: false });
  comp.start();
  assert.strictEqual(subs.length, 0);
  assert.deepStrictEqual(messages[messages.length - 1][KEYS.PEOPLE], [0]);
  assert.deepStrictEqual([slot(10), slot(11)], [['|'], ['|']]);
});

test('a plugin reading, and a late answer to an old subscription', function() {
  reset({ SLOT_2: 'x:finance/stock/price', SHOW_PEOPLE: false, ADDRESS_LINES: false });
  comp.start();
  var old = open('finance')[0];
  old.onData({ instances: [{ instanceId: 'q', properties: {
    name: { shortText: { text: 'ACME' } }, price: { numericValue: { value: 123.4, unit: '€' } } } }] });
  assert.deepStrictEqual(slot(1), ['ACME|123€']);
  store['clay-settings'] = JSON.stringify({ SLOT_2: 'hr', SHOW_PEOPLE: false, ADDRESS_LINES: false });
  comp.start();
  assert(old.closed);
  messages = [];
  old.onData({ instances: [] });
  assert.strictEqual(messages.length, 0);
});

test('a complication chosen in the Pebble app', function() {
  reset({ SLOT_3: 'pref:1', SHOW_PEOPLE: false, ADDRESS_LINES: false });
  comp.start();
  function t(s) { return { shortText: { text: s } }; }
  function pref(c, i, p, n) {
    return { properties: { category: t(c), item: t(i), property: t(p), index: { numericValue: { value: n } } } };
  }
  open('preferences')[0].onData({ instances: [pref('a', 'b', 'c', 0), pref('weather', 'location', 'uv_index', 1)] });
  var w = open('weather');
  assert.strictEqual(w.length, 1);
  w[0].onData({ instances: [{ properties: {} }, { properties: { uv_index: { numericValue: { value: 3.26 } } } }] });
  assert.deepStrictEqual(slot(2), ['uv index|3.3']);
  open('preferences')[0].onData({ instances: [] });
  assert.strictEqual(open('weather').length, 0);
  assert.strictEqual(slot(2).pop(), 'Pebble 2|--');
});

test('missing plugin and permission are named', function() {
  reset({ SLOT_2: 'x:finance/stock/price', SHOW_PEOPLE: false, ADDRESS_LINES: false });
  comp.start();
  open('finance')[0].onError({ code: 'PLUGIN_UNAVAILABLE' });
  open('finance')[0].onError({ code: 'PERMISSION_DENIED' });
  assert.deepStrictEqual(slot(1), ['price|SETUP', 'price|ALLOW']);
});

test('settings page lists plugins and people, and keeps a missing choice', function() {
  reset({ SLOT_1: 'x:gone/thing/value', PERSON_1: '77' });
  var opts = comp.pluginOptions();
  assert.deepStrictEqual(opts, [{ label: 'stock: price', value: 'x:finance/stock/price' }]);
  var page = config.build({ sharing: true, plugins: opts, people: [{ id: '5', name: '</script>$&Eve' }], current: settings.get() });
  var items = [].concat.apply([], page.map(function(s) { return s.items || []; }));
  function item(k) { return items.filter(function(i) { return i.messageKey === k; })[0]; }
  function values(k) {
    return [].concat.apply([], item(k).options.map(function(o) {
      return Array.isArray(o.value) ? o.value.map(function(x) { return x.value; }) : [o.value];
    }));
  }
  assert(values('SLOT_1').indexOf('x:gone/thing/value') !== -1);
  assert(values('SLOT_2').indexOf('x:finance/stock/price') !== -1);
  assert.deepStrictEqual(values('PERSON_1'), ['auto', 'off', '5', '77']);
  assert(JSON.stringify(page).indexOf('</script') === -1 && JSON.stringify(page).indexOf('$&') === -1);
  items.forEach(function(i) { if (i.messageKey) assert(KEYS[i.messageKey], i.messageKey + ' is in package.json'); });
});

test('location sharing settings need the plugin', function() {
  reset({ SLOT_1: 'p1' });
  assert.strictEqual(comp.sharingInstalled(), true);
  var off = JSON.stringify(config.build({ sharing: false }));
  ['PERSON_1', 'SHOW_PEOPLE', '"p1"', 'Location sharing'].forEach(function(t) { assert.strictEqual(off.indexOf(t), -1, t); });
  assert(JSON.stringify(config.build({ sharing: true })).indexOf('PERSON_1') !== -1);
  assert(JSON.stringify(config.build({ current: settings.get() })).indexOf('Person 1 (plugin missing)') !== -1);
});

test('saving without the section keeps its choices', function() {
  reset({ PERSON_1: '77', HIDE_NAMES: true, DARK_MODE: false });
  var before = settings.stored();
  store['clay-settings'] = JSON.stringify({ DARK_MODE: true });       // what Clay stores
  settings.keepSharing(before);
  assert.deepStrictEqual(settings.stored(), { DARK_MODE: true, PERSON_1: '77', HIDE_NAMES: true });
});

test('a message that got lost goes out again', function() {
  reset({ SHOW_PEOPLE: false, ADDRESS_LINES: false, SLOT_2: 'x:finance/stock/price' });
  var timeout = global.setTimeout;
  global.setTimeout = function(fn, ms) { if (ms === 1000) fn(); return 0; };   // retry at once
  try {
    comp.start();
    failSends = true;
    messages = [];
    var data = { instances: [{ properties: { price: { numericValue: { value: 50 } } } }] };
    open('finance')[0].onData(data);
    assert.strictEqual(slot(1).length, 3);
    failSends = false;
    open('finance')[0].onData(data);
    assert.strictEqual(slot(1).length, 4);
  } finally { global.setTimeout = timeout; }
});

var failed = 0;
tests.forEach(function(t) {
  try { t[1](); console.log('ok   ' + t[0]); }
  catch (e) { failed++; console.log('FAIL ' + t[0] + '\n     ' + e.stack); }
});
if (failed) { console.log(failed + ' failed'); process.exit(1); }
console.log('all ' + tests.length + ' passed');
