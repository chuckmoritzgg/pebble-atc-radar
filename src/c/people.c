// people.c
//
// Wire format of PEOPLE (little endian): count, then per person
//   index (0 or 1), x y (int16, tens of metres from the airport, x east,
//   y north), time of the position (uint32, epoch seconds, 0 if unknown),
//   name (10 bytes UTF-8, NUL padded)
#include "people.h"
#include "draw.h"
#include "layout.h"
#include "map.h"
#include "state.h"

#define PERSIST_KEY_PEOPLE 60
#define MAX_PEOPLE   2
#define NAME_LEN     10
#define PERSON_REC   (9 + NAME_LEN)
#define PEOPLE_BLOB  (1 + MAX_PEOPLE * PERSON_REC)
#define OLD_S        (45 * 60)         // drawn dimmed
#define GONE_S       (24 * 60 * 60)    // no longer drawn on the scope

static uint8_t s_blob[PEOPLE_BLOB];
static int     s_len = 0;

GColor people_color(int index) {
  return index == 0 ? THEME(GColorPurple, GColorShockingPink) : THEME(GColorWindsorTan, GColorChromeYellow);
}

static bool older_than(uint32_t t, int seconds) {
  return (int32_t)((uint32_t)time(NULL) - t) > seconds;
}

bool people_is_old(uint32_t t) { return older_than(t, OLD_S); }

void people_load(void) {
  int n = persist_read_data(PERSIST_KEY_PEOPLE, s_blob, sizeof(s_blob));
  s_len = n > 0 ? n : 0;
}

void people_save(void) {
  if (s_len > 0) persist_write_data(PERSIST_KEY_PEOPLE, s_blob, s_len);
  else if (persist_exists(PERSIST_KEY_PEOPLE)) persist_delete(PERSIST_KEY_PEOPLE);
}

bool people_update_from_dict(DictionaryIterator *iter) {
  Tuple *t = dict_find(iter, MESSAGE_KEY_PEOPLE);
  if (!t || t->type != TUPLE_BYTE_ARRAY) return false;
  s_len = t->length > PEOPLE_BLOB ? PEOPLE_BLOB : t->length;
  memcpy(s_blob, t->value->data, s_len);
  return true;
}

// at: a diamond, or with rim set the direction (ux, uy) of an arrow at the edge.
static void draw_name(GContext *ctx, const char *name, GPoint at, bool rim, float ux, float uy, GColor col) {
  GFont font = fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD);
  int w = graphics_text_layout_get_content_size(name, font, GRect(0, 0, 200, 18),
                                                GTextOverflowModeFill, GTextAlignmentLeft).w + 2;
  int x = at.x > CX ? at.x - 9 - w : at.x + 9, y = at.y - 10;
  if (rim) {
    // Straight in from the arrow, so it stays clear of the corners.
    float in = 14 + (ux < 0 ? -ux : ux) * w / 2 + (uy < 0 ? -uy : uy) * 8;
    x = CX + (int)(ux * (RADAR_R_MAX - in)) - w / 2;
    y = CY + (int)(uy * (RADAR_R_MAX - in)) - 10;
  }
  draw_text_boxed(ctx, name, font, GRect(x, y, w, 18), GTextAlignmentLeft, col);
}

// A diamond on the scope, on a halo so it stands out from aircraft squares.
static void draw_diamond(GContext *ctx, GPoint p, GColor col) {
  for (int pass = 0; pass < 2; pass++) {
    int r = pass == 0 ? 8 : 6;
    graphics_context_set_stroke_color(ctx, pass == 0 ? TH_BG : col);
    graphics_context_set_stroke_width(ctx, 1);
    for (int dy = -r; dy <= r; dy++) {
      int half = r - abs(dy);
      graphics_draw_line(ctx, GPoint(p.x - half, p.y + dy), GPoint(p.x + half, p.y + dy));
    }
  }
  graphics_context_set_fill_color(ctx, TH_BG);
  graphics_fill_rect(ctx, GRect(p.x - 1, p.y - 1, 3, 3), 0, GCornerNone);
}

// An arrow on the rim, pointing out along the unit vector (ux, uy).
static void draw_rim_arrow(GContext *ctx, float ux, float uy, GColor col) {
  graphics_context_set_stroke_color(ctx, col);
  graphics_context_set_stroke_width(ctx, 2);
  for (int back = 1; back <= 11; back++) {
    float r = RADAR_R_MAX - back, half = back * 0.55f;
    graphics_draw_line(ctx,
      GPoint(CX + (int)(ux * r - uy * half), CY + (int)(uy * r + ux * half)),
      GPoint(CX + (int)(ux * r + uy * half), CY + (int)(uy * r - ux * half)));
  }
  graphics_context_set_stroke_width(ctx, 1);
}

void people_draw(GContext *ctx) {
  if (s_len < 1 || !map_has_airport()) return;
  int n = s_blob[0];
  for (int i = 0; i < n && 1 + (i + 1) * PERSON_REC <= s_len; i++) {
    const uint8_t *r = s_blob + 1 + i * PERSON_REC;
    uint32_t t = (uint32_t)r[5] | ((uint32_t)r[6] << 8) | ((uint32_t)r[7] << 16) | ((uint32_t)r[8] << 24);
    if (t && older_than(t, GONE_S)) continue;
    GColor col = t && people_is_old(t) ? TH_DIM : people_color(r[0] ? 1 : 0);
    char name[NAME_LEN + 1];
    memcpy(name, r + 9, NAME_LEN);
    name[NAME_LEN] = '\0';

    // In floats: someone 300 km away would overflow map_to_screen's int32.
    float k = 10.0f * RADAR_R_MAX / (1852.0f * map_range_nm());
    float dx = (int16_t)(r[1] | (r[2] << 8)) * k, dy = -(int16_t)(r[3] | (r[4] << 8)) * k;
    if (dx * dx + dy * dy <= (float)(RADAR_R_MAX - 6) * (RADAR_R_MAX - 6)) {
      GPoint at = GPoint(CX + (int)dx, CY + (int)dy);
      draw_diamond(ctx, at, col);
      draw_name(ctx, name, at, false, 0, 0, col);
    } else {
      // Integer square root of a length kept in range by scaling first.
      float big = (dx < 0 ? -dx : dx) > (dy < 0 ? -dy : dy) ? (dx < 0 ? -dx : dx) : (dy < 0 ? -dy : dy);
      float sx = dx / big * 1000, sy = dy / big * 1000;
      float len = isqrt32((int32_t)(sx * sx + sy * sy));
      draw_rim_arrow(ctx, sx / len, sy / len, col);
      draw_name(ctx, name, GPoint(0, 0), true, sx / len, sy / len, col);
    }
  }
}
