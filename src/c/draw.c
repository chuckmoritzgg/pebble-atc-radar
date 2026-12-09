// draw.c — dithered lines and fills (stand-ins for alpha), and status icons.
#include "draw.h"
#include "state.h"

GPoint polar(int cx, int cy, int r, int cwdeg) {
  int32_t a = DEG_ANG(cwdeg);
  return GPoint(cx + r * sin_lookup(a) / TRIG_MAX_RATIO,
                cy - r * cos_lookup(a) / TRIG_MAX_RATIO);
}

int isqrt32(int32_t v) {
  if (v <= 0) return 0;
  int32_t x = v, y = (x + 1) / 2;
  while (y < x) { x = y; y = (x + v / x) / 2; }
  return (int)x;
}

static void alpha_pattern(AlphaLevel alpha, int *keep, int *period) {
  switch (alpha) {
    case ALPHA_75: *keep = 3; *period = 4; break;
    case ALPHA_50: *keep = 1; *period = 2; break;
    case ALPHA_25: *keep = 1; *period = 4; break;
    case ALPHA_12: *keep = 1; *period = 8; break;
    default:       *keep = 1; *period = 1; break;
  }
}

void draw_line_alpha(GContext *ctx, GPoint a, GPoint b, GColor col, AlphaLevel alpha) {
  graphics_context_set_stroke_color(ctx, col);
  graphics_context_set_stroke_width(ctx, 1);
  if (alpha == ALPHA_100) {
    graphics_draw_line(ctx, a, b);
    return;
  }
  int keep, period;
  alpha_pattern(alpha, &keep, &period);
  int dx = b.x - a.x, dy = b.y - a.y;
  int steps = abs(dx) > abs(dy) ? abs(dx) : abs(dy);
  if (steps == 0) return;
  for (int i = 0; i <= steps; i++) {
    if (i % period < keep) {
      graphics_draw_pixel(ctx, GPoint(a.x + dx * i / steps, a.y + dy * i / steps));
    }
  }
}

void draw_dashed_bold_line(GContext *ctx, GPoint a, GPoint b, GColor col, int width, int on_px, int off_px) {
  int dx = b.x - a.x, dy = b.y - a.y;
  int steps = abs(dx) > abs(dy) ? abs(dx) : abs(dy);
  if (steps == 0) return;
  int period = on_px + off_px;
  if (period <= 0) period = 1;
  graphics_context_set_stroke_color(ctx, col);
  for (int w = -(width / 2); w <= width / 2; w++) {
    for (int i = 0; i <= steps; i++) {
      if ((i % period) >= on_px) continue;
      int x = a.x + dx * i / steps;
      int y = a.y + dy * i / steps;
      if (abs(dx) > abs(dy)) y += w;
      else                   x += w;
      graphics_draw_pixel(ctx, GPoint(x, y));
    }
  }
}

void fill_rect_alpha(GContext *ctx, GRect r, GColor col, AlphaLevel alpha) {
  if (alpha == ALPHA_100) {
    graphics_context_set_fill_color(ctx, col);
    graphics_fill_rect(ctx, r, 0, GCornerNone);
    return;
  }
  int keep, period;
  alpha_pattern(alpha, &keep, &period);
  graphics_context_set_stroke_color(ctx, col);
  for (int y = r.origin.y; y < r.origin.y + r.size.h; y++) {
    for (int x = r.origin.x; x < r.origin.x + r.size.w; x++) {
      if (((x + y) % period) < keep) graphics_draw_pixel(ctx, GPoint(x, y));
    }
  }
}

void draw_battery_icon(GContext *ctx, GRect r, int pct, bool charging) {
  graphics_context_set_stroke_color(ctx, TH_FG);
  graphics_context_set_stroke_width(ctx, 1);
  graphics_draw_rect(ctx, r);
  graphics_draw_line(ctx, GPoint(r.origin.x + r.size.w,     r.origin.y + 2),
                          GPoint(r.origin.x + r.size.w,     r.origin.y + r.size.h - 3));
  graphics_draw_line(ctx, GPoint(r.origin.x + r.size.w + 1, r.origin.y + 3),
                          GPoint(r.origin.x + r.size.w + 1, r.origin.y + r.size.h - 4));
  int fill = (pct * (r.size.w - 2)) / 100;
  if (fill < 0) fill = 0;
  if (fill > r.size.w - 2) fill = r.size.w - 2;
  graphics_context_set_fill_color(ctx, pct > 20 ? GColorJaegerGreen : GColorRed);
  graphics_fill_rect(ctx, GRect(r.origin.x + 1, r.origin.y + 1, fill, r.size.h - 2), 0, GCornerNone);
  if (charging) {
    GPoint bolt[] = {
      GPoint(r.origin.x + r.size.w / 2,     r.origin.y + 1),
      GPoint(r.origin.x + r.size.w / 2 - 2, r.origin.y + r.size.h / 2),
      GPoint(r.origin.x + r.size.w / 2 + 1, r.origin.y + r.size.h / 2),
      GPoint(r.origin.x + r.size.w / 2 - 1, r.origin.y + r.size.h - 1)
    };
    graphics_context_set_stroke_color(ctx, TH_FG);
    graphics_draw_line(ctx, bolt[0], bolt[1]);
    graphics_draw_line(ctx, bolt[1], bolt[2]);
    graphics_draw_line(ctx, bolt[2], bolt[3]);
  }
}

void draw_steps_icon(GContext *ctx, int x, int y, GColor col) {
  graphics_context_set_fill_color(ctx, col);
  graphics_fill_circle(ctx, GPoint(x + 3, y + 3), 2);
  graphics_fill_rect(ctx, GRect(x + 2, y + 4, 4, 6), 1, GCornersAll);
  graphics_fill_circle(ctx, GPoint(x + 10, y + 2), 2);
  graphics_fill_rect(ctx, GRect(x + 9, y + 3, 4, 5), 1, GCornersAll);
}

// Bluetooth rune, 9 x 14 px: a vertical stem, two arrowheads on the right,
// and two strokes crossing to the left.
void draw_bt_icon(GContext *ctx, int x, int y, GColor col) {
  GPoint top  = GPoint(x + 4, y);
  GPoint bot  = GPoint(x + 4, y + 13);
  GPoint rtop = GPoint(x + 8, y + 3);
  GPoint rbot = GPoint(x + 8, y + 10);
  GPoint ltop = GPoint(x, y + 3);
  GPoint lbot = GPoint(x, y + 10);
  graphics_context_set_stroke_color(ctx, col);
  graphics_context_set_stroke_width(ctx, 1);
  graphics_draw_line(ctx, top, bot);      // stem
  graphics_draw_line(ctx, top, rtop);     // upper arrowhead
  graphics_draw_line(ctx, rtop, lbot);    // ...crossing down to the left
  graphics_draw_line(ctx, bot, rbot);     // lower arrowhead
  graphics_draw_line(ctx, rbot, ltop);    // ...crossing up to the left
}

void draw_text_boxed(GContext *ctx, const char *s, GFont font, GRect r, GTextAlignment align, GColor col) {
  if (!s || !s[0]) return;
  GSize sz = graphics_text_layout_get_content_size(s, font, r, GTextOverflowModeFill, align);
  int x = r.origin.x;
  if (align == GTextAlignmentCenter)     x += (r.size.w - sz.w) / 2;
  else if (align == GTextAlignmentRight) x += r.size.w - sz.w;
  // System fonts leave a few empty pixels above the glyphs; skip them.
  int top = sz.h > 30 ? 6 : 3;
  graphics_context_set_fill_color(ctx, TH_BG);
  graphics_fill_rect(ctx, GRect(x - 2, r.origin.y + top, sz.w + 4, sz.h - top + 1), 2, GCornersAll);
  graphics_context_set_text_color(ctx, col);
  graphics_draw_text(ctx, s, font, r, GTextOverflowModeFill, align, NULL);
}

void draw_pill(GContext *ctx, const char *s, GFont font, int cx, int y, int h, GColor fg, GColor bg) {
  // System fonts sit a few px low in their box: lift the text to centre it.
  GRect big = GRect(cx - 60, y - h / 4 - 1, 120, h + 6);
  GSize sz = graphics_text_layout_get_content_size(s, font, big, GTextOverflowModeFill, GTextAlignmentCenter);
  int w = sz.w + 2 * h / 3;
  graphics_context_set_fill_color(ctx, bg);
  graphics_fill_rect(ctx, GRect(cx - w / 2, y, w, h), h / 2, GCornersAll);
  graphics_context_set_text_color(ctx, fg);
  graphics_draw_text(ctx, s, font, big, GTextOverflowModeFill, GTextAlignmentCenter, NULL);
}
