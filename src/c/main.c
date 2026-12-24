// main.c — ATC Radar watchface: window, layers and system event wiring.
//
//   bg layer     rivers
//   rwy layer    runways of the nearest aerodrome and its neighbours
//   scope layer  range rings, aircraft targets and shared locations
//   blip layer   hour and minute hands as radar blips, with their labels
//   sweep layer  the radar sweep, over everything on the scope
//   hud layer    clock, ICAO, date, battery, Bluetooth and the four
//                configurable slots: on boxes, in front of the scope
#include <pebble.h>
#include "hud.h"
#include "map.h"
#include "people.h"
#include "radar.h"
#include "settings.h"
#include "slots.h"
#include "state.h"

AppState g_state;

static Window   *s_window;
static Layer    *s_bg_layer, *s_rwy_layer, *s_scope_layer, *s_blip_layer, *s_sweep_layer, *s_hud_layer;
static TimeUnits s_tick_unit = 0;
static AppTimer *s_live_timer = NULL;

static void tick_handler(struct tm *t, TimeUnits changed);

// Ask the phone for live traffic (it answers with TRAFFIC).
static void request_traffic(void) {
  DictionaryIterator *iter;
  if (app_message_outbox_begin(&iter) != APP_MSG_OK) return;
  dict_write_uint8(iter, MESSAGE_KEY_REQUEST_TRAFFIC, 1);
  app_message_outbox_send();
}

// ── Live traffic window ─────────────────────────────────────────────────────
// Traffic is fetched only after a wrist flick: once right away, then every
// LIVE_REFRESH_MS until LIVE_WINDOW_SECONDS after the last flick. Without a
// flick the phone asks no feed (one lookup when the watchface opens).
static void live_timer_cb(void *data) {
  s_live_timer = NULL;
  if (time(NULL) >= g_state.live_until) return;
  request_traffic();
  s_live_timer = app_timer_register(LIVE_REFRESH_MS, live_timer_cb, NULL);
}

static void start_live_window(void) {
  g_state.live_until = time(NULL) + LIVE_WINDOW_SECONDS;
  if (s_live_timer) return;     // already live: the flick only extends it
  request_traffic();
  s_live_timer = app_timer_register(LIVE_REFRESH_MS, live_timer_cb, NULL);
}

// Quiet Time has no event; it is checked on every tick.
static void update_quiet(void) {
  bool q = quiet_time_is_active();
  if (q == g_state.quiet) return;
  g_state.quiet = q;
  if (s_hud_layer) layer_mark_dirty(s_hud_layer);
}

bool state_sweep_visible(void) {
  switch (g_state.sweep_mode) {
    case SWEEP_ALWAYS:   return true;
    case SWEEP_ON_FLICK: return time(NULL) < g_state.live_until;
    default:             return false;
  }
}

static void mark_all_dirty(void) {
  layer_mark_dirty(s_bg_layer);
  layer_mark_dirty(s_rwy_layer);
  layer_mark_dirty(s_scope_layer);
  layer_mark_dirty(s_blip_layer);
  layer_mark_dirty(s_sweep_layer);
  layer_mark_dirty(s_hud_layer);
}

// Second ticks only while the sweep is visible; minute ticks otherwise.
static void update_tick_subscription(void) {
  TimeUnits needed = state_sweep_visible() ? SECOND_UNIT : MINUTE_UNIT;
  if (needed == s_tick_unit) return;
  tick_timer_service_subscribe(needed, tick_handler);
  s_tick_unit = needed;
}

static void tick_handler(struct tm *t, TimeUnits changed) {
  g_state.now = *t;
  update_quiet();
  if (s_tick_unit == SECOND_UNIT && !state_sweep_visible()) {
    // Flick sweep ran out: drop back to minute ticks.
    update_tick_subscription();
    layer_mark_dirty(s_sweep_layer);
  }
  if (changed & MINUTE_UNIT) mark_all_dirty();
  else                       layer_mark_dirty(s_sweep_layer);
}

// A wrist flick starts (or extends) the live traffic window; in flick mode
// the sweep runs for as long as the window lasts.
static void tap_handler(AccelAxisType axis, int32_t direction) {
  start_live_window();
  if (g_state.sweep_mode != SWEEP_ON_FLICK) return;
  update_tick_subscription();
  layer_mark_dirty(s_sweep_layer);
}

// Apply settings that change which services run.
static void apply_settings(void) {
  update_tick_subscription();
  if (s_window) window_set_background_color(s_window, TH_BG);
}

static void battery_handler(BatteryChargeState state) {
  g_state.battery  = state.charge_percent;
  g_state.charging = state.is_charging;
  layer_mark_dirty(s_hud_layer);
}

static void bt_handler(bool connected) {
  g_state.bt_ok = connected;
  if (!connected) vibes_short_pulse();
  layer_mark_dirty(s_hud_layer);
}

#if defined(PBL_HEALTH)
static void health_handler(HealthEventType event, void *ctx) {
  time_t start = time_start_of_today();
  time_t end   = time(NULL);
  if (event == HealthEventMovementUpdate || event == HealthEventSignificantUpdate) {
    if (health_service_metric_accessible(HealthMetricStepCount, start, end) & HealthServiceAccessibilityMaskAvailable) {
      g_state.steps = (int)health_service_sum_today(HealthMetricStepCount);
      layer_mark_dirty(s_hud_layer);
    }
  }
  if (event == HealthEventHeartRateUpdate || event == HealthEventSignificantUpdate) {
    if (health_service_metric_accessible(HealthMetricHeartRateBPM, end, end) & HealthServiceAccessibilityMaskAvailable) {
      HealthValue v = health_service_peek_current_value(HealthMetricHeartRateBPM);
      if (v > 0) g_state.hr = (int)v;
      layer_mark_dirty(s_hud_layer);
    }
  }
}
#endif

static void inbox_handler(DictionaryIterator *iter, void *ctx) {
  bool settings_changed = settings_update_from_dict(iter);
  bool map_changed      = map_update_from_dict(iter);
  if (people_update_from_dict(iter)) layer_mark_dirty(s_scope_layer);
  if (slots_update_from_dict(iter))  mark_all_dirty();   // the scope may change size
  if (radar_update_traffic(iter)) layer_mark_dirty(s_scope_layer);
  if (settings_changed) apply_settings();
  if (settings_changed || map_changed) mark_all_dirty();
}

static void inbox_dropped_handler(AppMessageResult reason, void *ctx) {
  APP_LOG(APP_LOG_LEVEL_WARNING, "Inbox dropped: %d", (int)reason);
}

// ── Layer update procs ──────────────────────────────────────────────────────
static void bg_layer_draw(Layer *layer, GContext *ctx) {
  graphics_context_set_fill_color(ctx, TH_BG);
  graphics_fill_rect(ctx, layer_get_bounds(layer), 0, GCornerNone);
  map_draw_rivers(ctx);
}
static void rwy_layer_draw(Layer *layer, GContext *ctx)   { map_draw_runways(ctx); }
static void scope_layer_draw(Layer *layer, GContext *ctx) { radar_draw_scope(ctx); people_draw(ctx); }
static void blip_layer_draw(Layer *layer, GContext *ctx) {
  if (g_state.hide_hands) return;
  radar_draw_hands(ctx);
  radar_draw_hand_labels(ctx);
}
static void sweep_layer_draw(Layer *layer, GContext *ctx) { radar_draw_sweep(ctx); }
static void hud_layer_draw(Layer *layer, GContext *ctx) {
  hud_draw_header(ctx);
  hud_draw_status(ctx);
}

static Layer *add_layer(Layer *root, GRect b, LayerUpdateProc proc) {
  Layer *l = layer_create(b);
  layer_set_update_proc(l, proc);
  layer_add_child(root, l);
  return l;
}

static void window_load(Window *win) {
  Layer *root = window_get_root_layer(win);
  GRect  b    = layer_get_bounds(root);
  window_set_background_color(win, TH_BG);

  s_bg_layer    = add_layer(root, b, bg_layer_draw);
  s_rwy_layer   = add_layer(root, b, rwy_layer_draw);
  s_scope_layer = add_layer(root, b, scope_layer_draw);
  s_blip_layer  = add_layer(root, b, blip_layer_draw);
  s_sweep_layer = add_layer(root, b, sweep_layer_draw);
  s_hud_layer   = add_layer(root, b, hud_layer_draw);

  time_t now = time(NULL);
  struct tm *t = localtime(&now);
  if (t) g_state.now = *t;

  BatteryChargeState bat = battery_state_service_peek();
  g_state.battery  = bat.charge_percent;
  g_state.charging = bat.is_charging;
  g_state.bt_ok    = connection_service_peek_pebble_app_connection();
}

static void window_unload(Window *win) {
  layer_destroy(s_hud_layer);
  layer_destroy(s_sweep_layer);
  layer_destroy(s_blip_layer);
  layer_destroy(s_scope_layer);
  layer_destroy(s_rwy_layer);
  layer_destroy(s_bg_layer);
}

static void init(void) {
  settings_load();
  map_load();
  slots_load();
  people_load();
  hud_init();

  s_window = window_create();
  window_set_window_handlers(s_window, (WindowHandlers){
    .load   = window_load,
    .unload = window_unload,
  });
  window_stack_push(s_window, true);

  apply_settings();
  accel_tap_service_subscribe(tap_handler);
  update_quiet();

  battery_state_service_subscribe(battery_handler);
  connection_service_subscribe((ConnectionHandlers){
    .pebble_app_connection_handler = bt_handler
  });
#if defined(PBL_HEALTH)
  health_service_events_subscribe(health_handler, NULL);
  health_handler(HealthEventSignificantUpdate, NULL);
#endif

  // The phone sends the map in two messages (airport and runways; rivers
  // and neighbouring airports), each under 1 KB. The settings page sends all
  // settings at once, with a plugin reading's name for each slot.
  app_message_register_inbox_received(inbox_handler);
  app_message_register_inbox_dropped(inbox_dropped_handler);
  uint32_t inbox = app_message_inbox_size_maximum();
  if (inbox > 2048) inbox = 2048;
  app_message_open(inbox, 64);
  request_traffic();
}

static void deinit(void) {
  slots_save();
  people_save();
  tick_timer_service_unsubscribe();
  accel_tap_service_unsubscribe();
  if (s_live_timer) app_timer_cancel(s_live_timer);
  battery_state_service_unsubscribe();
  connection_service_unsubscribe();
#if defined(PBL_HEALTH)
  health_service_events_unsubscribe();
#endif
  window_destroy(s_window);
  hud_deinit();
}

int main(void) {
  init();
  app_event_loop();
  deinit();
}
