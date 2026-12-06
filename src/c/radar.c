// radar.c
#include "radar.h"
#include "draw.h"
#include "layout.h"
#include "map.h"
#include "state.h"

#define MAX_TARGETS 8

typedef struct {
  GPoint pos;
  int    ttl;
  char   call[8];
} GhostTarget;

static const struct { int az; int r_pct; const char *call; } SPAWN_TABLE[] = {
  {  18, 56, "DLH1A" }, {  62, 72, "EZY3B" }, { 108, 50, "RYR7C" }, { 156, 64, "AFL2D" },
  { 205, 58, "TUI5E" }, { 246, 69, "WZZ9F" }, { 292, 43, "CLX6H" }, { 334, 61, "HLX4G" }
};
#define N_SPAWNS ((int)(sizeof(SPAWN_TABLE) / sizeof(SPAWN_TABLE[0])))

static GhostTarget s_targets[MAX_TARGETS];
static int         s_prev_sweep = -1;

void radar_clear_targets(void) {
  memset(s_targets, 0, sizeof(s_targets));
  s_prev_sweep = -1;
}

static void draw_rings(GContext *ctx) {
  int ppnm  = map_px_per_nm();
  int range = map_range_nm();
  for (int nm = 1; nm <= range; nm++) {
    int r = nm * ppnm;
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
  graphics_context_set_stroke_width(ctx, 1);
  graphics_draw_line(ctx, GPoint(CX, CY), polar(CX, CY, RADAR_R_MAX, sweep_deg));
}

static void spawn_targets(int sweep_deg) {
  if (s_prev_sweep >= 0) {
    for (int s = 0; s < N_SPAWNS; s++) {
      int  saz  = SPAWN_TABLE[s].az;
      int  prev = s_prev_sweep;
      bool crossed = (sweep_deg >= prev) ? (saz >= prev && saz < sweep_deg)
                                         : (saz >= prev || saz < sweep_deg);
      if (!crossed) continue;
      int slot = 0;
      for (int t = 0; t < MAX_TARGETS; t++) {
        if (s_targets[t].ttl == 0) { slot = t; break; }
      }
      s_targets[slot].pos = polar(CX, CY, SPAWN_TABLE[s].r_pct * RADAR_R_MAX / 100, saz);
      s_targets[slot].ttl = g_state.target_ttl;
      strncpy(s_targets[slot].call, SPAWN_TABLE[s].call, sizeof(s_targets[slot].call) - 1);
      s_targets[slot].call[sizeof(s_targets[slot].call) - 1] = '\0';
    }
  }
  s_prev_sweep = sweep_deg;
}

static void draw_targets(GContext *ctx) {
  GFont f9 = fonts_get_system_font(FONT_KEY_GOTHIC_09);
  for (int t = 0; t < MAX_TARGETS; t++) {
    if (s_targets[t].ttl == 0) continue;
    int        fade_idx = g_state.target_ttl - s_targets[t].ttl;
    AlphaLevel al = (fade_idx <= 1) ? ALPHA_100 :
                    (fade_idx <= 3) ? ALPHA_75  :
                    (fade_idx <= 5) ? ALPHA_50  : ALPHA_25;
    GPoint p = s_targets[t].pos;
    fill_rect_alpha(ctx, GRect(p.x - 2, p.y - 2, 5, 5), GColorJaegerGreen, al);
    if (al == ALPHA_100 || al == ALPHA_75) {
      graphics_context_set_text_color(ctx, GColorBlack);
      graphics_draw_text(ctx, s_targets[t].call, f9, GRect(p.x + 5, p.y - 5, 30, 10),
                         GTextOverflowModeFill, GTextAlignmentLeft, NULL);
    }
    s_targets[t].ttl--;
  }
}

void radar_draw_scope(GContext *ctx) {
  draw_rings(ctx);
  if (state_sweep_visible()) {
    int sweep_deg = g_state.now.tm_sec * 6;
    draw_sweep(ctx, sweep_deg);
    spawn_targets(sweep_deg);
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
  int r_hr    = 34 * RADAR_R_MAX / 100;
  int r_min   = 86 * RADAR_R_MAX / 100;

  GPoint hr_pt   = polar(CX, CY, r_hr,  hr_ang);
  GPoint min_pt  = polar(CX, CY, r_min, min_ang);
  GPoint hr_vec  = polar(hr_pt.x,  hr_pt.y,  18 * RADAR_R_MAX / 100, hr_ang);
  GPoint min_vec = polar(min_pt.x, min_pt.y, 24 * RADAR_R_MAX / 100, min_ang);

  draw_dashed_bold_line(ctx, GPoint(CX, CY), hr_pt,  GColorDarkCandyAppleRed, 3, 6, 3);
  draw_dashed_bold_line(ctx, GPoint(CX, CY), min_pt, GColorOxfordBlue,        3, 6, 3);
  draw_blip(ctx, hr_pt,  hr_vec,  GColorDarkCandyAppleRed);
  draw_blip(ctx, min_pt, min_vec, GColorOxfordBlue);

  GFont f9 = fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD);
  char hcall[8], mcall[8];
  snprintf(hcall, sizeof(hcall), "DLH%02d", now->tm_hour % 100);
  snprintf(mcall, sizeof(mcall), "KLM%02d", now->tm_min  % 100);
  // Callsign labels sit beside each blip, offset across the hand.
  GPoint htxt = polar(hr_pt.x,  hr_pt.y,  16, hr_ang + 90);
  GPoint mtxt = polar(min_pt.x, min_pt.y, 16, min_ang + 90);
  graphics_context_set_text_color(ctx, GColorDarkCandyAppleRed);
  graphics_draw_text(ctx, hcall, f9, GRect(htxt.x - 20, htxt.y - 9, 40, 16),
                     GTextOverflowModeFill, GTextAlignmentCenter, NULL);
  graphics_context_set_text_color(ctx, GColorOxfordBlue);
  graphics_draw_text(ctx, mcall, f9, GRect(mtxt.x - 20, mtxt.y - 9, 40, 16),
                     GTextOverflowModeFill, GTextAlignmentCenter, NULL);

  graphics_context_set_fill_color(ctx, GColorJaegerGreen);
  graphics_fill_circle(ctx, GPoint(CX, CY), 4);
  graphics_context_set_fill_color(ctx, GColorWhite);
  graphics_fill_circle(ctx, GPoint(CX, CY), 2);
}
