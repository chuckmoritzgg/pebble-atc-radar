// draw.h — small drawing helpers shared by the layers.
#pragma once
#include <pebble.h>

typedef enum { ALPHA_100, ALPHA_75, ALPHA_50, ALPHA_25, ALPHA_12 } AlphaLevel;

#define DEG_ANG(d) ((TRIG_MAX_ANGLE * (d)) / 360)

// Point at distance r from (cx, cy), at a clockwise bearing in degrees (0 = up).
GPoint polar(int cx, int cy, int r, int cwdeg);

int  isqrt32(int32_t v);

void draw_line_alpha(GContext *ctx, GPoint a, GPoint b, GColor col, AlphaLevel alpha);
void draw_dashed_bold_line(GContext *ctx, GPoint a, GPoint b, GColor col, int width, int on_px, int off_px);
void fill_rect_alpha(GContext *ctx, GRect r, GColor col, AlphaLevel alpha);

void draw_battery_icon(GContext *ctx, GRect r, int pct, bool charging);
void draw_steps_icon(GContext *ctx, int x, int y, GColor col);
// Text on a tight white box, so it reads over the scope behind it.
void draw_text_boxed(GContext *ctx, const char *s, GFont font, GRect r, GTextAlignment align, GColor col);
// Text on a rounded pill of colour bg, h px tall, centred on cx, top at y.
void draw_pill(GContext *ctx, const char *s, GFont font, int cx, int y, int h, GColor fg, GColor bg);
void draw_bt_icon(GContext *ctx, int x, int y, GColor col);
