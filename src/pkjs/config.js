// config.js — the settings page shown in the Pebble app (Clay).
// Watchfaces do not receive button presses, so all settings live here.
var DEFAULT_SLOTS = require('./settings').DEFAULT_SLOTS;

// Slot n is the same reading on both watches, but not the same corner.
var PLACES = {
  rect: ['Top left', 'Top right', 'Bottom left', 'Bottom right',
         'Extra: upper middle left', 'Extra: upper middle right', 'Extra: bottom centre',
         'Extra: lower middle left', 'Extra: lower middle right', 'Extra: top centre'],
  round: ['Upper left', 'Lower left', 'Upper right', 'Lower right',
          'Extra: bottom left', 'Extra: bottom right', 'Extra: bottom centre',
          'Extra: inner left', 'Extra: inner right', 'Extra: top centre']
};

// Names come from plugins and end up inside the page's script.
function clean(s) { return String(s).replace(/[<>&"$\\]/g, ''); }

// A select drops a value it has no option for, so a stored choice whose
// plugin or person is missing right now stays in the list.
function keep(options, value, label) {
  var found = options.some(function(o) {
    return Array.isArray(o.value) ? o.value.some(function(x) { return x.value === value; }) : o.value === value;
  });
  return found || !value ? options : options.concat([{ label: label, value: value }]);
}

function missingLabel(choice) {
  if (/^p[1-4]$/.test(choice)) return 'Person ' + choice.charAt(1) + ' (plugin missing)';
  return clean(String(choice).replace(/^x:/, ''));
}

function complicationsSection(ctx) {
  var options = [
    { label: 'Nothing', value: 'off' },
    { label: 'Steps', value: 'steps' },
    { label: 'Heart rate', value: 'hr' },
    { label: 'UTC time', value: 'utc' },
    { label: 'Weather', value: 'wx' },
    { label: 'Next alarm on the watch', value: 'alarm' },
    { label: 'Chosen in the Pebble app', value: [0, 1, 2, 3, 4].map(function(n) {
      return { label: 'Pebble complication ' + (n + 1), value: 'pref:' + n };
    }) }
  ];
  if (ctx.sharing) {
    options.push({ label: 'Location sharing', value: [1, 2, 3, 4].map(function(n) {
      return { label: 'Person ' + n, value: 'p' + n };
    }) });
  }
  if (ctx.plugins.length) {
    options.push({ label: 'Plugins', value: ctx.plugins.map(function(o) {
      return { label: clean(o.label), value: clean(o.value) };
    }) });
  }
  var places = ctx.round ? PLACES.round : PLACES.rect;
  return {
    type: 'section',
    items: [
      { type: 'heading', defaultValue: 'Complications' },
      { type: 'text', defaultValue: 'What each place on the watchface shows. The six extra places are empty until you fill them, and cover a bit of the radar. Readings from plugins appear here once the plugin is installed and turned on in the Pebble app.' }
    ].concat(DEFAULT_SLOTS.map(function(def, i) {
      var now = ctx.current && ctx.current.slots[i];
      return {
        type: 'select',
        messageKey: 'SLOT_' + (i + 1),
        label: places[i],
        defaultValue: def,
        options: keep(options, now, missingLabel(now))
      };
    }))
  };
}

function peopleSection(ctx) {
  function person(n) {
    var options = [
      { label: 'Automatic', value: 'auto' },
      { label: 'Nobody', value: 'off' }
    ].concat(ctx.people.map(function(p) { return { label: clean(p.name), value: clean(p.id) }; }));
    return {
      type: 'select',
      messageKey: 'PERSON_' + n,
      label: 'Person ' + n,
      defaultValue: 'auto',
      options: keep(options, ctx.current && ctx.current.people[n - 1], 'Someone not sharing now')
    };
  }
  return {
    type: 'section',
    items: [
      { type: 'heading', defaultValue: 'Location sharing' },
      { type: 'text', defaultValue: 'Shows up to four people who share their location with you in Google Maps. Sign in to Google in the Location Sharing plugin first. Automatic takes the first people the plugin finds. New names appear here after the watchface has read them once.' },
      person(1),
      person(2),
      person(3),
      person(4),
      {
        type: 'toggle',
        messageKey: 'ADDRESS_LINES',
        label: 'Show where they are at the bottom',
        description: 'One line each: the place you named in the Location Sharing plugin, such as Home, or else the address. Each line makes the radar a little smaller. With three or four lines, Pebble Time 2 has no room for the lower middle complications.',
        defaultValue: true
      },
      {
        type: 'toggle',
        messageKey: 'HIDE_NAMES',
        label: 'Hide their names',
        description: 'Colours tell them apart: person 1 is purple or pink, 2 brown or orange, 3 teal or cyan, 4 olive or yellow.',
        defaultValue: false
      },
      {
        type: 'toggle',
        messageKey: 'SHOW_PEOPLE',
        label: 'Show them on the radar',
        description: 'Someone outside the radar range appears as an arrow at the edge, pointing their way.',
        defaultValue: true
      },
      {
        type: 'select',
        messageKey: 'PERSON_SHOWS',
        label: 'In a corner, show',
        description: 'For a corner set to a person. Long street names are cut short there.',
        defaultValue: 'address',
        options: [
          { label: 'Named place, else the street', value: 'address' },
          { label: 'Named place, else the distance', value: 'distance' }
        ]
      },
      {
        type: 'select',
        messageKey: 'DISTANCE_UNIT',
        label: 'Distance in',
        defaultValue: 'km',
        options: [
          { label: 'Kilometres', value: 'km' },
          { label: 'Nautical miles', value: 'nm' },
          { label: 'Miles', value: 'mi' }
        ]
      }
    ]
  };
}

// ctx (all optional): sharing (the Location Sharing plugin is installed), round, plugins [{ label, value }], people [{ id, name }],
// current (settings.get()).
function build(ctx) {
  ctx = ctx || {};
  ctx.plugins = ctx.plugins || [];
  ctx.people = ctx.people || [];
  return [
    { type: 'heading', defaultValue: 'ATC Radar' },
    {
      type: 'section',
      items: [
        { type: 'heading', defaultValue: 'Airport' },
        {
          type: 'radiogroup',
          messageKey: 'AIRPORT_TYPES',
          label: 'Show the nearest',
          defaultValue: 'LM',
          options: [
            { label: 'Large or medium airport', value: 'LM' },
            { label: 'Large airport only', value: 'L' }
          ]
        },
        {
          type: 'select',
          messageKey: 'RADAR_RANGE',
          label: 'Radar range',
          description: 'Auto fits the runways. A wider range shows more traffic.',
          defaultValue: '5',
          options: [
            { label: 'Auto', value: '0' },
            { label: '5 NM', value: '5' },
            { label: '10 NM', value: '10' },
            { label: '20 NM', value: '20' },
            { label: '40 NM', value: '40' }
          ]
        }
      ]
    },
    {
      type: 'section',
      items: [
        { type: 'heading', defaultValue: 'Display' },
        {
          type: 'toggle',
          messageKey: 'DARK_MODE',
          label: 'Dark mode',
          description: 'A black scope with light text and lines.',
          defaultValue: false
        },
        {
          type: 'select',
          messageKey: 'CLOCK_FONT',
          label: 'Clock font',
          defaultValue: '1',
          options: [
            { label: 'LECO (classic Pebble digits)', value: '1' },
            { label: 'B612 (Airbus cockpit displays)', value: '0' }
          ]
        },
        {
          type: 'toggle',
          messageKey: 'HIDE_HANDS',
          label: 'Hide the hour and minute hands',
          description: 'The big digital clock still shows the time.',
          defaultValue: true
        },
        {
          type: 'toggle',
          messageKey: 'HIDE_CIRCLE',
          label: 'Hide the range circle',
          description: 'The circle around the radar with its range in NM, or the ring on the full-screen radar.',
          defaultValue: true
        },
        {
          type: 'toggle',
          messageKey: 'FULL_RADAR',
          label: 'Full-screen radar',
          description: 'The map fills the whole screen behind the clock instead of a circle.',
          defaultValue: false
        },
        {
          type: 'toggle',
          messageKey: 'HIDE_TOWN',
          label: 'Hide the town name',
          description: 'On Pebble Time 2 it sits in the top right corner and shows only while that corner holds the heart rate or nothing.',
          defaultValue: false
        }
      ]
    },
    complicationsSection(ctx),
    ctx.sharing ? peopleSection(ctx) : null,
    {
      type: 'section',
      items: [
        { type: 'heading', defaultValue: 'Radar sweep' },
        {
          type: 'radiogroup',
          messageKey: 'SWEEP_MODE',
          label: 'Show the sweep',
          description: 'A wrist flick shows live traffic for 1 minute either way.',
          defaultValue: '2',
          options: [
            { label: 'Always (uses more battery)', value: '0' },
            { label: 'For 1 minute after a wrist flick, while traffic is live', value: '1' },
            { label: 'Never', value: '2' }
          ]
        }
      ]
    },
    {
      type: 'section',
      items: [
        { type: 'heading', defaultValue: 'Health' },
        {
          type: 'slider',
          messageKey: 'STEPS_GOAL',
          label: 'Daily step goal',
          description: 'The step count turns green once you reach it.',
          defaultValue: 10000,
          min: 2000,
          max: 30000,
          step: 500
        }
      ]
    },
    { type: 'submit', defaultValue: 'Save' }
  ].filter(Boolean);
}

module.exports = { build: build };
