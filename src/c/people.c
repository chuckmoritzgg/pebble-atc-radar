// people.c
//
// Wire format of PEOPLE (little endian): count, then per person
//   index (0 to 3), x y (int16, tens of metres from the airport, x east,
//   y north), time of the position (uint32, epoch seconds, 0 if unknown),
//   name (10 bytes UTF-8, NUL padded)
#include "people.h"
#include "draw.h"
#include "layout.h"
#include "map.h"
#include "state.h"

#define PERSIST_KEY_PEOPLE 70
#define MAX_PEOPLE   4
#define NAME_LEN     10
#define PERSON_REC   (9 + NAME_LEN)
#define PEOPLE_BLOB  (1 + MAX_PEOPLE * PERSON_REC)
#define OLD_S        (45 * 60)         // drawn dimmed
#define GONE_S       (24 * 60 * 60)    // no longer drawn on the scope

static uint8_t s_blob[PEOPLE_BLOB];
static int     s_len = 0;

GColor people_color(int index) {
  switch (index) {
    case 0:  return THEME(GColorPurple, GColorShockingPink);
    case 1:  return THEME(GColorWindsorTan, GColorChromeYellow);
    case 2:  return THEME(GColorMidnightGreen, GColorCyan);
    default: return THEME(GColorArmyGreen, GColorIcterine);
  }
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

// Boxes of the diamonds and the names drawn so far, so that people close
// together stay readable.
static GRect s_taken[2 * MAX_PEOPLE];
static int   s_taken_n;

static void take(GRect box) {
  if (s_taken_n < 2 * MAX_PEOPLE) s_taken[s_taken_n++] = box;
}

static bool name_spot_free(GRect a) {
  if (a.origin.x < 2 || a.origin.x + a.size.w > SCR_W - 2) return false;
  for (int i = 0; i < s_taken_n; i++) {
    GRect b = s_taken[i];
    if (a.origin.x < b.origin.x + b.size.w && b.origin.x < a.origin.x + a.size.w &&
        a.origin.y < b.origin.y + 13 && b.origin.y < a.origin.y + 13) return false;
  }
  return true;
}

// at: a diamond, or with rim > 0 (px from the centre) an arrow in direction (ux, uy).
static void draw_name(GContext *ctx, const char *name, GPoint at, float rim, float ux, float uy, GColor col) {
  if (!name[0]) return;      // names are hidden in the settings
  GFont font = fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD);
  int w = graphics_text_layout_get_content_size(name, font, GRect(0, 0, 200, 18),
                                                GTextOverflowModeFill, GTextAlignmentLeft).w + 2;
  int x = at.x > CX ? at.x - 9 - w : at.x + 9, y = at.y - 10;
  if (rim > 0) {
    // Straight in from the arrow, so it stays clear of the corners.
    float in = 14 + (ux < 0 ? -ux : ux) * w / 2 + (uy < 0 ? -uy : uy) * 8;
    x = CX + (int)(ux * (rim - in)) - w / 2;
    y = CY + (int)(uy * (rim - in)) - 10;
  }
  // First choice, the diamond's other side, then a line or two up or down.
  int other = rim > 0 ? x : (at.x > CX ? at.x + 9 : at.x - 9 - w);
  const GRect spots[] = {
    GRect(x, y, w, 18), GRect(other, y, w, 18), GRect(x, y - 13, w, 18), GRect(x, y + 13, w, 18),
    GRect(x, y - 26, w, 18), GRect(x, y + 26, w, 18), GRect(other, y - 13, w, 18), GRect(other, y + 13, w, 18)
  };
  GRect box = spots[0];
  for (unsigned i = 0; i < ARRAY_LENGTH(spots); i++) if (name_spot_free(spots[i])) { box = spots[i]; break; }
  take(box);
  draw_text_boxed(ctx, name, font, box, GTextAlignmentLeft, col);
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

// How far from the centre the arrow in direction (ux, uy) points. A full-screen
// radar has no rim: there it is the edge of the area free of clock and address
// lines.
static float rim_distance(float ux, float uy) {
  if (!g_state.full_radar) return RADAR_R_MAX;
#if defined(PBL_ROUND)
  const float side = 112, top = 92, bottom = g_state.rows ? ROWS_TOP - 3 : 250;
  float t = 116;
#else
  const float side = 96, top = 66, bottom = g_state.rows ? ROWS_TOP - 2 : 224;
  float t = 1000;
#endif
  float ax = ux < 0 ? -ux : ux;
  if (ax > 0.01f && side / ax < t) t = side / ax;
  if (uy < -0.01f && (CY - top) / -uy < t) t = (CY - top) / -uy;
  if (uy > 0.01f && (bottom - CY) / uy < t) t = (bottom - CY) / uy;
  return t;
}

// An arrow at rim px from the centre, pointing out along the unit vector (ux, uy).
static void draw_rim_arrow(GContext *ctx, float rim, float ux, float uy, GColor col) {
  graphics_context_set_stroke_color(ctx, col);
  graphics_context_set_stroke_width(ctx, 2);
  for (int back = 1; back <= 11; back++) {
    float r = rim - back, half = back * 0.55f;
    graphics_draw_line(ctx,
      GPoint(CX + (int)(ux * r - uy * half), CY + (int)(uy * r + ux * half)),
      GPoint(CX + (int)(ux * r + uy * half), CY + (int)(uy * r - ux * half)));
  }
  graphics_context_set_stroke_width(ctx, 1);
}

// The diamonds and arrows, or the names beside them.
static void draw_people(GContext *ctx, bool names) {
  int n = s_blob[0];
  for (int i = 0; i < n && 1 + (i + 1) * PERSON_REC <= s_len; i++) {
    const uint8_t *r = s_blob + 1 + i * PERSON_REC;
    uint32_t t = (uint32_t)r[5] | ((uint32_t)r[6] << 8) | ((uint32_t)r[7] << 16) | ((uint32_t)r[8] << 24);
    if (t && older_than(t, GONE_S)) continue;
    GColor col = t && people_is_old(t) ? TH_DIM : people_color(r[0]);
    char name[NAME_LEN + 1];
    memcpy(name, r + 9, NAME_LEN);
    name[NAME_LEN] = '\0';

    // In floats: someone 300 km away would overflow map_to_screen's int32.
    float k = 10.0f * RADAR_R_MAX / (1852.0f * map_range_nm());
    float dx = (int16_t)(r[1] | (r[2] << 8)) * k, dy = -(int16_t)(r[3] | (r[4] << 8)) * k;
    // Length by integer square root, kept in range by scaling first.
    float adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
    float big = adx > ady ? adx : ady;
    float ux = 0, uy = 0, len = 0;
    if (big >= 1) {
      float sx = dx / big * 1000, sy = dy / big * 1000;
      float n1000 = isqrt32((int32_t)(sx * sx + sy * sy));
      ux = sx / n1000;
      uy = sy / n1000;
      len = big * n1000 / 1000;
    }
    float rim = rim_distance(ux, uy);
    if (len <= rim - 6) {
      GPoint at = GPoint(CX + (int)dx, CY + (int)dy);
      if (names) {
        draw_name(ctx, name, at, 0, 0, 0, col);
      } else {
        draw_diamond(ctx, at, col);
        take(GRect(at.x - 7, at.y - 10, 15, 18));
      }
    } else if (names) {
      draw_name(ctx, name, GPoint(0, 0), rim, ux, uy, col);
    } else {
      draw_rim_arrow(ctx, rim, ux, uy, col);
    }
  }
}

void people_draw(GContext *ctx) {
  if (s_len < 1 || !map_has_airport()) return;
  s_taken_n = 0;
  draw_people(ctx, false);
  draw_people(ctx, true);
}
