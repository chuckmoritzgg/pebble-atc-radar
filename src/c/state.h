// state.h — everything the layers draw from, in one place.
#pragma once
#include <pebble.h>

typedef enum {
  SWEEP_ALWAYS   = 0,  // sweep runs continuously (second ticks, higher drain)
  SWEEP_ON_FLICK = 1,  // sweep runs while traffic is live after a wrist flick
  SWEEP_NEVER    = 2
} SweepMode;

#define DEFAULT_SWEEP_MODE  SWEEP_NEVER
#define DEFAULT_TARGET_TTL  7
#define DEFAULT_STEPS_GOAL  10000
#define LIVE_WINDOW_SECONDS 60     // traffic stays live this long after a flick
#define LIVE_REFRESH_MS     10000  // and is refreshed this often meanwhile

typedef struct {
  struct tm now;

  // Settings (phone settings page, persisted on the watch)
  SweepMode sweep_mode;
  int       target_ttl;
  int       steps_goal;
  bool      dark_mode;   // black scope, light ink
  bool      hide_hands;  // no hour and minute blips
  bool      hide_town;
  bool      full_radar;  // the radar fills the screen instead of a circle
  bool      leco_clock;  // big clock in LECO instead of B612
  bool      hide_circle; // no range circle
  int       rows;        // address lines at the bottom, 0..4; the scope makes room

  // Live traffic: fetched every LIVE_REFRESH_MS until this time. In
  // SWEEP_ON_FLICK mode the sweep runs until then too.
  time_t    live_until;

  // Watch status
  int  battery;
  bool charging;
  bool bt_ok;
  int  steps;
  int  hr;
  bool quiet;      // Quiet Time is on

  // Weather, pushed by the phone (Pebble app weather plugin)
  bool wx_valid;
  int  temp_c;
  char conditions[16];
  char city[24];
} AppState;

extern AppState g_state;

bool state_sweep_visible(void);

// Pick a colour for the light or the dark theme.
#define THEME(light, dark) (g_state.dark_mode ? (dark) : (light))
#define TH_BG  THEME(GColorWhite, GColorBlack)
#define TH_FG  THEME(GColorBlack, GColorWhite)
#define TH_DIM THEME(GColorDarkGray, GColorLightGray)
#define HAND_HR_COL  THEME(GColorDarkCandyAppleRed, GColorRed)
#define HAND_MIN_COL THEME(GColorOxfordBlue, GColorPictonBlue)
