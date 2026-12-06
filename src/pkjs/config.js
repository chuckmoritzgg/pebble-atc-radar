// config.js — the settings page shown in the Pebble app (Clay).
// Watchfaces do not receive button presses, so all settings live here.
module.exports = [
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
        defaultValue: '0',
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
      { type: 'heading', defaultValue: 'Radar sweep' },
      {
        type: 'radiogroup',
        messageKey: 'SWEEP_MODE',
        label: 'Show the sweep',
        defaultValue: '1',
        options: [
          { label: 'Always (uses more battery)', value: '0' },
          { label: 'For 15 seconds after a wrist flick', value: '1' },
          { label: 'Never', value: '2' }
        ]
      },
      {
        type: 'slider',
        messageKey: 'TARGET_TTL',
        label: 'Target fade (seconds)',
        description: 'Targets are real aircraft from ADS-B, painted as the sweep passes.',
        defaultValue: 7,
        min: 2,
        max: 20,
        step: 1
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
];
