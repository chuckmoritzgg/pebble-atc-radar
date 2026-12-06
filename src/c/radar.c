// radar.c
//
// Traffic comes from the phone (live ADS-B, see src/pkjs/traffic.js) as
// positions around the airport. A target only shows once the sweep passes
// its bearing, then fades over the "target fade" time, like a real scope.
#include "radar.h"
#include "draw.h"
#include "layout.h"
#include "map.h"
#include "state.h"

#define MAX_TRAFFIC   20
#define TRAFFIC_REC   14

typedef struct {
  int16_t  x10, y10;     // tens of metres from the airport
  uint8_t  track;        // degrees * 256 / 360
  uint16_t level;        // hundreds of feet
  char     call[8];
} Traffic;

typedef struct {
  GPoint pos;
  int    track_deg;
  int    level;
  int    ttl;
  char   call[8];
} Paint;

static Traffic s_traffic[MAX_TRAFFIC];
static int     s_traffic_n = 0;
static Paint   s_paint[MAX_TRAFFIC];
static int     s_prev_sweep = -1;

void radar_clear_targets(void) {
  memset(s_paint, 0, sizeof(s_paint));
  s_prev_sweep = -1;
}

bool radar_update_traffic(DictionaryIterator *iter) {
  Tuple *t = dict_find(iter, MESSAGE_KEY_TRAFFIC);
  if (!t || t->length < 1) return false;
  const uint8_t *b = t->value->data;
  int n = b[0];
  if (n > MAX_TRAFFIC) n = MAX_TRAFFIC;
  if (1 + n * TRAFFIC_REC > t->length) n = (t->length - 1) / TRAFFIC_REC;
  for (int i = 0; i < n; i++) {
    const uint8_t *r = b + 1 + i * TRAFFIC_REC;
    s_traffic[i].x10   = (int16_t)(r[0] | (r[1] << 8));
    s_traffic[i].y10   = (int16_t)(r[2] | (r[3] << 8));
    s_traffic[i].track = r[4];
    s_traffic[i].level = (uint16_t)(r[5] | (r[6] << 8));
    memcpy(s_traffic[i].call, r + 7, 7);
    s_traffic[i].call[7] = '\0';
  }
  s_traffic_n = n;
  return true;
}

// Ring spacing that keeps the scope readable at every range.
static int ring_step_nm(int range) {
  if (range <= 4)  return 1;
  if (range <= 10) return 2;
  if (range <= 20) return 5;
  return 10;
}

static void draw_rings(GContext *ctx) {
  int range = map_range_nm();
  int step  = ring_step_nm(range);
  for (int nm = step; nm < range; nm += step) {
    int r = nm * RADAR_R_MAX / range;
    for (int d = 0; d < 360; d += 2) {
      draw_line_alpha(ctx, polar(CX, CY, r, d), polar(CX, CY, r, d + 1), GColorDarkGray, ALPHA_100);
    }
  }
  for (int d = 0; d < 360; d += 5) {
    int tick_len = (d % 30 == 0) ? 6 : 3;
    draw_line_alpha(ctx, polar(CX, CY, RADAR_R_MAX - tick_len, d), polar(CX, CY, RADAR_R_MAX, d),
                    GColorBlack, ALPHA_100);
  }
  graphics_context_set_stroke_color(ctx, GColorBlack);
  graphics_context_set_stroke_width(ctx, 1);
  graphics_draw_circle(ctx, GPoint(CX, CY), RADAR_R_MAX);

  // Range label on the outer ring
  char lbl[8];
  snprintf(lbl, sizeof(lbl), "%dNM", range);
  graphics_context_set_text_color(ctx, GColorDarkGray);
  GPoint p = polar(CX, CY, RADAR_R_MAX - 12, 135);
  graphics_draw_text(ctx, lbl, fonts_get_system_font(FONT_KEY_GOTHIC_14), GRect(p.x - 16, p.y - 9, 32, 16),
                     GTextOverflowModeFill, GTextAlignmentCenter, NULL);
}

static void draw_sweep(GContext *ctx, int sweep_deg) {
  static const AlphaLevel trail_alpha[] = { ALPHA_75, ALPHA_50, ALPHA_50, ALPHA_25, ALPHA_12 };
  for (int lvl = 4; lvl >= 0; lvl--) {
    int trail_deg = sweep_deg - (lvl + 1) * 6;
    if (trail_deg < 0) trail_deg += 360;
    for (int d = trail_deg; d < trail_deg + 6; d += 2) {
      draw_line_alpha(ctx, GPoint(CX, CY), polar(CX, CY, RADAR_R_MAX, d % 360),
                      GColorJaegerGreen, trail_alpha[lvl]);
    }
  }
  graphics_context_set_stroke_color(ctx, GColorJaegerGreen);
  graphics_context_set_stroke_width(ctx, 2);
  graphics_draw_line(ctx, GPoint(CX, CY), polar(CX, CY, RADAR_R_MAX, sweep_deg));
  graphics_context_set_stroke_width(ctx, 1);
}

static int bearing_deg(GPoint p) {
  int dx = p.x - CX, dy = p.y - CY;
  int32_t a = atan2_lookup(dx, -dy);            // clockwise from north
  return (int)((a * 360 / TRIG_MAX_ANGLE) % 360);
}

// Paint every aircraft whose bearing the sweep passed since the last frame.
static void paint_targets(int sweep_deg) {
  if (s_prev_sweep >= 0) {
    for (int i = 0; i < s_traffic_n; i++) {
      GPoint p = map_to_screen(s_traffic[i].x10 * 10, s_traffic[i].y10 * 10);
      int dx = p.x - CX, dy = p.y - CY;
      if (dx * dx + dy * dy > RADAR_R_MAX * RADAR_R_MAX) continue;
      int az = bearing_deg(p);
      int prev = s_prev_sweep;
      bool crossed = (sweep_deg >= prev) ? (az >= prev && az < sweep_deg)
                                         : (az >= prev || az < sweep_deg);
      if (!crossed) continue;
      s_paint[i].pos       = p;
      s_paint[i].track_deg = s_traffic[i].track * 360 / 256;
      s_paint[i].level     = s_traffic[i].level;
      s_paint[i].ttl       = g_state.target_ttl;
      memcpy(s_paint[i].call, s_traffic[i].call, sizeof(s_paint[i].call));
    }
  }
  s_prev_sweep = sweep_deg;
}

static void draw_targets(GContext *ctx) {
  GFont f14 = fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD);
  for (int i = 0; i < MAX_TRAFFIC; i++) {
    Paint *t = &s_paint[i];
    if (t->ttl <= 0) continue;
    // Fade over the target fade time: full, then lighter steps.
    int        age = (g_state.target_ttl - t->ttl) * 100 / (g_state.target_ttl > 0 ? g_state.target_ttl : 1);
    AlphaLevel al = (age < 40) ? ALPHA_100 :
                    (age < 70) ? ALPHA_75  :
                    (age < 85) ? ALPHA_50  : ALPHA_25;
    GPoint p = t->pos;
    fill_rect_alpha(ctx, GRect(p.x - 2, p.y - 2, 5, 5), GColorIslamicGreen, al);
    if (al == ALPHA_100 || al == ALPHA_75) {
      // Track vector and data block: callsign over flight level
      draw_line_alpha(ctx, p, polar(p.x, p.y, 9, t->track_deg), GColorIslamicGreen, ALPHA_100);
      char lvl[8];
      if (t->level > 0) snprintf(lvl, sizeof(lvl), "%03d", t->level % 1000);
      else              snprintf(lvl, sizeof(lvl), "GND");
      graphics_context_set_text_color(ctx, GColorBlack);
      graphics_draw_text(ctx, t->call, f14, GRect(p.x + 4, p.y - 14, 50, 16),
                         GTextOverflowModeFill, GTextAlignmentLeft, NULL);
      graphics_draw_text(ctx, lvl, f14, GRect(p.x + 4, p.y - 2, 50, 16),
                         GTextOverflowModeFill, GTextAlignmentLeft, NULL);
    }
    t->ttl--;
  }
}

void radar_draw_scope(GContext *ctx) {
  draw_rings(ctx);
  if (state_sweep_visible()) {
    int sweep_deg = g_state.now.tm_sec * 6;
    draw_sweep(ctx, sweep_deg);
    paint_targets(sweep_deg);
    draw_targets(ctx);
  } else {
    s_prev_sweep = -1;
  }
}

static void draw_blip(GContext *ctx, GPoint p, GPoint vec, GColor col) {
  graphics_context_set_stroke_color(ctx, col);
  graphics_context_set_stroke_width(ctx, 2);
  graphics_draw_line(ctx, p, vec);
  graphics_context_set_fill_color(ctx, col);
  graphics_fill_rect(ctx, GRect(p.x - 5, p.y - 5, 11, 11), 0, GCornerNone);
  graphics_context_set_fill_color(ctx, GColorWhite);
  graphics_fill_rect(ctx, GRect(p.x - 1, p.y - 1, 3, 3), 0, GCornerNone);
}

void radar_draw_hands(GContext *ctx) {
  const struct tm *now = &g_state.now;
  int hr_ang  = (now->tm_hour % 12) * 30 + now->tm_min / 2;
  int min_ang = now->tm_min * 6;
  int r_hr    = 50 * RADAR_R_MAX / 100;
  int r_min   = 84 * RADAR_R_MAX / 100;

  GPoint hr_pt   = polar(CX, CY, r_hr,  hr_ang);
  GPoint min_pt  = polar(CX, CY, r_min, min_ang);
  GPoint hr_vec  = polar(hr_pt.x,  hr_pt.y,  12, hr_ang);
  GPoint min_vec = polar(min_pt.x, min_pt.y, 12, min_ang);

  draw_dashed_bold_line(ctx, GPoint(CX, CY), hr_pt,  GColorDarkCandyAppleRed, 3, 6, 3);
  draw_dashed_bold_line(ctx, GPoint(CX, CY), min_pt, GColorOxfordBlue,        3, 6, 3);
  draw_blip(ctx, hr_pt,  hr_vec,  GColorDarkCandyAppleRed);
  draw_blip(ctx, min_pt, min_vec, GColorOxfordBlue);

  graphics_context_set_fill_color(ctx, GColorJaegerGreen);
  graphics_fill_circle(ctx, GPoint(CX, CY), 4);
  graphics_context_set_fill_color(ctx, GColorWhite);
  graphics_fill_circle(ctx, GPoint(CX, CY), 2);
}
