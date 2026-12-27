// settings.c
#include "settings.h"
#include "state.h"

#define PERSIST_KEY_SWEEP_MODE  10
#define PERSIST_KEY_TARGET_TTL  11
#define PERSIST_KEY_STEPS_GOAL  12
#define PERSIST_KEY_DARK_MODE   13
#define PERSIST_KEY_HIDE_HANDS  14
#define PERSIST_KEY_HIDE_TOWN   15
#define PERSIST_KEY_FULL_RADAR  16
#define PERSIST_KEY_LECO_CLOCK  17
#define PERSIST_KEY_HIDE_CIRCLE 18
#define PERSIST_KEY_WX_TEMP     20
#define PERSIST_KEY_WX_COND     21
#define PERSIST_KEY_WX_CITY     22

static void sanitize(void) {
  int mode = (int)g_state.sweep_mode;   // may hold any stored or sent value
  if (mode < SWEEP_ALWAYS || mode > SWEEP_NEVER) g_state.sweep_mode = DEFAULT_SWEEP_MODE;
  if (g_state.target_ttl < 2 || g_state.target_ttl > 20) g_state.target_ttl = DEFAULT_TARGET_TTL;
  if (g_state.steps_goal <= 0) g_state.steps_goal = DEFAULT_STEPS_GOAL;
}

static bool read_bool(uint32_t key, bool fallback) {
  return persist_exists(key) ? persist_read_bool(key) : fallback;
}

void settings_load(void) {
  g_state.sweep_mode = DEFAULT_SWEEP_MODE;
  g_state.target_ttl = DEFAULT_TARGET_TTL;
  g_state.steps_goal = DEFAULT_STEPS_GOAL;
  if (persist_exists(PERSIST_KEY_SWEEP_MODE)) g_state.sweep_mode = (SweepMode)persist_read_int(PERSIST_KEY_SWEEP_MODE);
  if (persist_exists(PERSIST_KEY_TARGET_TTL)) g_state.target_ttl = persist_read_int(PERSIST_KEY_TARGET_TTL);
  if (persist_exists(PERSIST_KEY_STEPS_GOAL)) g_state.steps_goal = persist_read_int(PERSIST_KEY_STEPS_GOAL);
  g_state.dark_mode  = persist_read_bool(PERSIST_KEY_DARK_MODE);
  g_state.hide_hands = read_bool(PERSIST_KEY_HIDE_HANDS, true);
  g_state.hide_town  = persist_read_bool(PERSIST_KEY_HIDE_TOWN);
  g_state.full_radar = persist_read_bool(PERSIST_KEY_FULL_RADAR);
  g_state.leco_clock = read_bool(PERSIST_KEY_LECO_CLOCK, true);
  g_state.hide_circle = read_bool(PERSIST_KEY_HIDE_CIRCLE, true);
  sanitize();

  snprintf(g_state.conditions, sizeof(g_state.conditions), "WX --");
  if (persist_exists(PERSIST_KEY_WX_TEMP) && persist_exists(PERSIST_KEY_WX_COND)) {
    g_state.temp_c = persist_read_int(PERSIST_KEY_WX_TEMP);
    persist_read_string(PERSIST_KEY_WX_COND, g_state.conditions, sizeof(g_state.conditions));
    g_state.wx_valid = true;
  }
  if (persist_exists(PERSIST_KEY_WX_CITY))
    persist_read_string(PERSIST_KEY_WX_CITY, g_state.city, sizeof(g_state.city));
}

// The settings page sends selects as strings and sliders as numbers.
static int tuple_int(const Tuple *t) {
  if (t->type == TUPLE_CSTRING) return atoi(t->value->cstring);
  switch (t->length) {
    case 1:  return t->type == TUPLE_INT ? t->value->int8  : t->value->uint8;
    case 2:  return t->type == TUPLE_INT ? t->value->int16 : t->value->uint16;
    default: return (int)t->value->int32;
  }
}

static void copy_str(char *dst, size_t size, const Tuple *t) {
  strncpy(dst, t->value->cstring, size - 1);
  dst[size - 1] = '\0';
}

bool settings_update_from_dict(DictionaryIterator *iter) {
  bool changed = false, settings_changed = false;
  Tuple *t;

  if ((t = dict_find(iter, MESSAGE_KEY_SWEEP_MODE)))  { g_state.sweep_mode = (SweepMode)tuple_int(t); settings_changed = true; }
  if ((t = dict_find(iter, MESSAGE_KEY_TARGET_TTL)))  { g_state.target_ttl = tuple_int(t);            settings_changed = true; }
  if ((t = dict_find(iter, MESSAGE_KEY_STEPS_GOAL)))  { g_state.steps_goal = tuple_int(t);            settings_changed = true; }
  if ((t = dict_find(iter, MESSAGE_KEY_DARK_MODE)))   { g_state.dark_mode  = tuple_int(t) != 0;       settings_changed = true; }
  if ((t = dict_find(iter, MESSAGE_KEY_HIDE_HANDS)))  { g_state.hide_hands = tuple_int(t) != 0;       settings_changed = true; }
  if ((t = dict_find(iter, MESSAGE_KEY_HIDE_TOWN)))   { g_state.hide_town  = tuple_int(t) != 0;       settings_changed = true; }
  if ((t = dict_find(iter, MESSAGE_KEY_FULL_RADAR)))  { g_state.full_radar = tuple_int(t) != 0;       settings_changed = true; }
  if ((t = dict_find(iter, MESSAGE_KEY_CLOCK_FONT)))  { g_state.leco_clock = tuple_int(t) == 1;       settings_changed = true; }
  if ((t = dict_find(iter, MESSAGE_KEY_HIDE_CIRCLE))) { g_state.hide_circle = tuple_int(t) != 0;      settings_changed = true; }
  if (settings_changed) {
    sanitize();
    persist_write_int(PERSIST_KEY_SWEEP_MODE, (int)g_state.sweep_mode);
    persist_write_int(PERSIST_KEY_TARGET_TTL, g_state.target_ttl);
    persist_write_int(PERSIST_KEY_STEPS_GOAL, g_state.steps_goal);
    persist_write_bool(PERSIST_KEY_DARK_MODE, g_state.dark_mode);
    persist_write_bool(PERSIST_KEY_HIDE_HANDS, g_state.hide_hands);
    persist_write_bool(PERSIST_KEY_HIDE_TOWN, g_state.hide_town);
    persist_write_bool(PERSIST_KEY_FULL_RADAR, g_state.full_radar);
    persist_write_bool(PERSIST_KEY_LECO_CLOCK, g_state.leco_clock);
    persist_write_bool(PERSIST_KEY_HIDE_CIRCLE, g_state.hide_circle);
    changed = true;
  }

  Tuple *temp = dict_find(iter, MESSAGE_KEY_TEMPERATURE);
  Tuple *cond = dict_find(iter, MESSAGE_KEY_CONDITIONS);
  if (cond) {
    copy_str(g_state.conditions, sizeof(g_state.conditions), cond);
    if (temp) {
      g_state.temp_c   = tuple_int(temp);
      g_state.wx_valid = true;
      persist_write_int(PERSIST_KEY_WX_TEMP, g_state.temp_c);
      persist_write_string(PERSIST_KEY_WX_COND, g_state.conditions);
    } else {
      // A condition without a temperature is a status such as "NO WX".
      g_state.wx_valid = false;
    }
    changed = true;
  }
  if ((t = dict_find(iter, MESSAGE_KEY_CITY))) {
    copy_str(g_state.city, sizeof(g_state.city), t);
    persist_write_string(PERSIST_KEY_WX_CITY, g_state.city);
    changed = true;
  }
  return changed;
}
