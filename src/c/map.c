// map.c — decode and draw the aerodrome map.
//
// Wire format (all integers little endian, coordinates in metres relative to
// the aerodrome reference point, x east, y north):
//
//   AIRPORT_ICAO   cstring, e.g. "EDDL"
//   AIRPORT_RANGE  int, radar range in NM (1..40)
//   RUNWAYS        bytes: count, then per runway
//                  x1 y1 x2 y2 (int16 each), width_m (uint8),
//                  designator of end 1 (3 chars), of end 2 (3 chars), NUL padded
//   RIVERS         bytes: line count, then per line
//                  point count (uint8), then x y (int16 each) per point
#include "map.h"
#include "draw.h"
#include "layout.h"

#define PERSIST_KEY_MAP_ICAO        30
#define PERSIST_KEY_MAP_RANGE       31
#define PERSIST_KEY_MAP_RUNWAYS     32
#define PERSIST_KEY_MAP_RIVER_LEN   33
#define PERSIST_KEY_MAP_RIVER_CHUNK 34   // 34..37

#define RUNWAY_REC_LEN   15
#define MAX_RUNWAYS      12
#define RUNWAY_BLOB_MAX  (1 + MAX_RUNWAYS * RUNWAY_REC_LEN)   // 181, fits one persist key
#define RIVER_BLOB_MAX   1024
#define RIVER_CHUNKS     4

#define DEFAULT_RANGE_NM 2
#define MAX_RANGE_NM     40

static char    s_icao[8] = "----";
static char    s_status[20] = "";
static int     s_range_nm = DEFAULT_RANGE_NM;
static uint8_t s_rwy[RUNWAY_BLOB_MAX];
static int     s_rwy_len = 0;
static uint8_t s_river[RIVER_BLOB_MAX];
static int     s_river_len = 0;

static int16_t rd16(const uint8_t *p) {
  return (int16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

int map_range_nm(void)  { return s_range_nm; }
int map_px_per_nm(void) { return RADAR_R_MAX / s_range_nm; }

GPoint map_to_screen(int32_t x_m, int32_t y_m) {
  int32_t div = 1852 * s_range_nm;
  return GPoint(CX + (int)(x_m * RADAR_R_MAX / div), CY - (int)(y_m * RADAR_R_MAX / div));
}
const char *map_icao(void) { return s_icao; }
const char *map_status(void) { return s_status; }
bool map_has_airport(void) { return strcmp(s_icao, "----") != 0; }

#define to_screen map_to_screen

// ── Persistence ─────────────────────────────────────────────────────────────
static void save_rivers(void) {
  persist_write_int(PERSIST_KEY_MAP_RIVER_LEN, s_river_len);
  for (int c = 0; c < RIVER_CHUNKS; c++) {
    int off = c * PERSIST_DATA_MAX_LENGTH;
    int n   = s_river_len - off;
    if (n > PERSIST_DATA_MAX_LENGTH) n = PERSIST_DATA_MAX_LENGTH;
    if (n > 0) persist_write_data(PERSIST_KEY_MAP_RIVER_CHUNK + c, s_river + off, n);
    else       persist_delete(PERSIST_KEY_MAP_RIVER_CHUNK + c);
  }
}

void map_load(void) {
  if (persist_exists(PERSIST_KEY_MAP_ICAO))
    persist_read_string(PERSIST_KEY_MAP_ICAO, s_icao, sizeof(s_icao));
  if (persist_exists(PERSIST_KEY_MAP_RANGE))
    s_range_nm = persist_read_int(PERSIST_KEY_MAP_RANGE);
  if (s_range_nm < 1 || s_range_nm > MAX_RANGE_NM) s_range_nm = DEFAULT_RANGE_NM;
  if (persist_exists(PERSIST_KEY_MAP_RUNWAYS)) {
    s_rwy_len = persist_get_size(PERSIST_KEY_MAP_RUNWAYS);
    if (s_rwy_len > RUNWAY_BLOB_MAX) s_rwy_len = 0;
    else persist_read_data(PERSIST_KEY_MAP_RUNWAYS, s_rwy, s_rwy_len);
  }
  if (persist_exists(PERSIST_KEY_MAP_RIVER_LEN)) {
    int len = persist_read_int(PERSIST_KEY_MAP_RIVER_LEN);
    if (len < 0 || len > RIVER_BLOB_MAX) len = 0;
    for (int c = 0; c < RIVER_CHUNKS; c++) {
      int off = c * PERSIST_DATA_MAX_LENGTH;
      int n   = len - off;
      if (n > PERSIST_DATA_MAX_LENGTH) n = PERSIST_DATA_MAX_LENGTH;
      if (n <= 0) break;
      if (persist_read_data(PERSIST_KEY_MAP_RIVER_CHUNK + c, s_river + off, n) != n) { len = 0; break; }
    }
    s_river_len = len;
  }
}

bool map_update_from_dict(DictionaryIterator *iter) {
  bool changed = false;
  Tuple *t;
  if ((t = dict_find(iter, MESSAGE_KEY_AIRPORT_ICAO))) {
    strncpy(s_icao, t->value->cstring, sizeof(s_icao) - 1);
    s_icao[sizeof(s_icao) - 1] = '\0';
    persist_write_string(PERSIST_KEY_MAP_ICAO, s_icao);
    changed = true;
  }
  if ((t = dict_find(iter, MESSAGE_KEY_AIRPORT_STATUS))) {
    strncpy(s_status, t->value->cstring, sizeof(s_status) - 1);
    s_status[sizeof(s_status) - 1] = '\0';
    changed = true;
  }
  if ((t = dict_find(iter, MESSAGE_KEY_AIRPORT_RANGE))) {
    int r = (int)t->value->int32;
    if (r >= 1 && r <= MAX_RANGE_NM) {
      s_range_nm = r;
      persist_write_int(PERSIST_KEY_MAP_RANGE, s_range_nm);
      changed = true;
    }
  }
  if ((t = dict_find(iter, MESSAGE_KEY_RUNWAYS))) {
    int n = t->length;
    if (n > RUNWAY_BLOB_MAX) n = RUNWAY_BLOB_MAX;
    memcpy(s_rwy, t->value->data, n);
    s_rwy_len = n;
    if (n > 0) persist_write_data(PERSIST_KEY_MAP_RUNWAYS, s_rwy, n);
    else       persist_delete(PERSIST_KEY_MAP_RUNWAYS);
    changed = true;
  }
  if ((t = dict_find(iter, MESSAGE_KEY_RIVERS))) {
    int n = t->length;
    if (n > RIVER_BLOB_MAX) n = RIVER_BLOB_MAX;
    memcpy(s_river, t->value->data, n);
    s_river_len = n;
    save_rivers();
    changed = true;
  }
  return changed;
}

// ── Drawing ─────────────────────────────────────────────────────────────────
// Clip segment a-b to the scope circle. Returns false if nothing is inside.
static bool clip_to_scope(GPoint *a, GPoint *b) {
  float ax = a->x - CX, ay = a->y - CY, dx = b->x - a->x, dy = b->y - a->y;
  float r2 = (float)RADAR_R_MAX * RADAR_R_MAX;
  float A = dx * dx + dy * dy;
  float B = 2 * (ax * dx + ay * dy);
  float C = ax * ax + ay * ay - r2;
  if (A < 0.5f) return C <= 0;
  float disc = B * B - 4 * A * C;
  if (disc < 0) return false;
  // sqrt by Newton's method (no libm needed)
  float sq = disc > 1 ? disc / 2 : 1;
  for (int i = 0; i < 20; i++) sq = 0.5f * (sq + disc / sq);
  float t0 = (-B - sq) / (2 * A), t1 = (-B + sq) / (2 * A);
  if (t0 < 0) t0 = 0;
  if (t1 > 1) t1 = 1;
  if (t0 > t1) return false;
  GPoint na = GPoint(a->x + (int)(dx * t0), a->y + (int)(dy * t0));
  GPoint nb = GPoint(a->x + (int)(dx * t1), a->y + (int)(dy * t1));
  *a = na; *b = nb;
  return true;
}

void map_draw_rivers(GContext *ctx) {
  if (s_river_len < 1) return;
  graphics_context_set_stroke_color(ctx, GColorPictonBlue);
  graphics_context_set_stroke_width(ctx, 5);
  int lines = s_river[0];
  int off   = 1;
  for (int l = 0; l < lines && off < s_river_len; l++) {
    int pts = s_river[off++];
    if (off + pts * 4 > s_river_len) break;
    GPoint prev = to_screen(rd16(s_river + off), rd16(s_river + off + 2));
    for (int i = 1; i < pts; i++) {
      const uint8_t *p = s_river + off + i * 4;
      GPoint cur = to_screen(rd16(p), rd16(p + 2));
      GPoint a = prev, b = cur;
      if (clip_to_scope(&a, &b)) graphics_draw_line(ctx, a, b);
      prev = cur;
    }
    off += pts * 4;
  }
  graphics_context_set_stroke_width(ctx, 1);
}

static bool inside_radar(GPoint p) {
  int dx = p.x - CX, dy = p.y - CY;
  return dx * dx + dy * dy <= RADAR_R_MAX * RADAR_R_MAX;
}

// Extended centre line from a threshold outward (ux, uy: unit vector * 1024).
// solid, total: lengths in px of the solid part and of the whole line.
static void draw_extension(GContext *ctx, GPoint thr, int ux, int uy, int solid, int total) {
  GPoint end = GPoint(thr.x + ux * solid / 1024, thr.y + uy * solid / 1024);
  draw_line_alpha(ctx, thr, end, GColorDarkGray, ALPHA_100);
  for (int s = solid + 3; s + 4 < total; s += 8) {
    GPoint a = GPoint(thr.x + ux * s / 1024,       thr.y + uy * s / 1024);
    GPoint b = GPoint(thr.x + ux * (s + 4) / 1024, thr.y + uy * (s + 4) / 1024);
    if (!inside_radar(b)) break;
    draw_line_alpha(ctx, a, b, GColorDarkGray, ALPHA_100);
  }
}

// Runway numbers: placed beyond each threshold, trying a few spots until one
// does not overlap a number already placed.
#define MAX_LABELS 24
static GRect s_labels[MAX_LABELS];
static int   s_label_n;

static bool overlaps(GRect a, GRect b) {
  return a.origin.x < b.origin.x + b.size.w && b.origin.x < a.origin.x + a.size.w &&
         a.origin.y < b.origin.y + b.size.h && b.origin.y < a.origin.y + a.size.h;
}

// side: +1 or -1, which side of the extension to try first (away from the
// other runways).
static void draw_designator(GContext *ctx, const uint8_t *src, GPoint thr, int ux, int uy, int side) {
  char id[4];
  memcpy(id, src, 3);
  id[3] = '\0';
  if (id[0] == '\0') return;
  static const int along[] = { 9, 9, 18, 18, 27, 27 };
  static const int across[] = { 7, -7, 7, -7, 7, -7 };
  GRect box = GRect(0, 0, 0, 0);
  for (int i = 0; i < 6; i++) {
    int a = along[i], c = across[i] * side;
    int x = thr.x + (ux * a - uy * c) / 1024;
    int y = thr.y + (uy * a + ux * c) / 1024;
    box = GRect(x - 8, y - 5, 16, 10);
    bool clear = true;
    for (int k = 0; k < s_label_n; k++) if (overlaps(box, s_labels[k])) { clear = false; break; }
    if (clear) break;
  }
  if (s_label_n < MAX_LABELS) s_labels[s_label_n++] = box;
  graphics_context_set_text_color(ctx, GColorDarkGray);
  graphics_draw_text(ctx, id, fonts_get_system_font(FONT_KEY_GOTHIC_09),
                     GRect(box.origin.x - 3, box.origin.y - 2, 28, 12),
                     GTextOverflowModeFill, GTextAlignmentCenter, NULL);
}

#define MIN_AIRPORT_PX 30   // the longest runway is never drawn shorter

void map_draw_runways(GContext *ctx) {
  if (s_rwy_len < 1) return;
  int count = s_rwy[0];
  if (count * RUNWAY_REC_LEN + 1 > s_rwy_len) count = (s_rwy_len - 1) / RUNWAY_REC_LEN;
  if (count > MAX_RUNWAYS) count = MAX_RUNWAYS;
  GPoint ends[MAX_RUNWAYS][2];

  // Screen positions, and the longest runway for the minimum size
  GPoint arp = to_screen(0, 0);
  int longest = 0;
  for (int r = 0; r < count; r++) {
    const uint8_t *rec = s_rwy + 1 + r * RUNWAY_REC_LEN;
    ends[r][0] = to_screen(rd16(rec),     rd16(rec + 2));
    ends[r][1] = to_screen(rd16(rec + 4), rd16(rec + 6));
    int dx = ends[r][1].x - ends[r][0].x, dy = ends[r][1].y - ends[r][0].y;
    int len = isqrt32((int32_t)dx * dx + (int32_t)dy * dy);
    if (len > longest) longest = len;
  }
  // Zoomed out: scale the airport up around its reference point.
  int scale_num = 1, scale_den = 1;
  if (longest > 0 && longest < MIN_AIRPORT_PX) { scale_num = MIN_AIRPORT_PX; scale_den = longest; }
  else if (longest == 0) { scale_num = 0; }
  int cxs = 0, cys = 0;
  for (int r = 0; r < count; r++) {
    for (int e = 0; e < 2; e++) {
      ends[r][e].x = arp.x + (ends[r][e].x - arp.x) * scale_num / scale_den;
      ends[r][e].y = arp.y + (ends[r][e].y - arp.y) * scale_num / scale_den;
      cxs += ends[r][e].x; cys += ends[r][e].y;
    }
  }
  GPoint centre = count ? GPoint(cxs / (2 * count), cys / (2 * count)) : arp;
  bool zoomed = scale_num > scale_den;

  s_label_n = 0;
  for (int r = 0; r < count; r++) {
    const uint8_t *rec = s_rwy + 1 + r * RUNWAY_REC_LEN;
    GPoint p1 = ends[r][0], p2 = ends[r][1];
    int width_m = rec[8];

    int dx = p2.x - p1.x, dy = p2.y - p1.y;
    int len = isqrt32((int32_t)dx * dx + (int32_t)dy * dy);
    if (len < 1) len = 1;
    int ux = dx * 1024 / len, uy = dy * 1024 / len;   // along the runway, p1 -> p2

    // Half width in px: real width, at least 2 px so it reads, at most 4.
    int hw = zoomed ? 2 : width_m * RADAR_R_MAX / (2 * 1852 * s_range_nm);
    if (hw < 2) hw = 2;
    if (hw > 4) hw = 4;

    // Runway: a solid dark grey strip with a dashed white centre line.
    graphics_context_set_stroke_color(ctx, GColorDarkGray);
    graphics_context_set_stroke_width(ctx, 2 * hw + 1);
    graphics_draw_line(ctx, p1, p2);
    graphics_context_set_stroke_width(ctx, 1);
    for (int s = 3; s + 4 < len - 3; s += 7) {
      draw_line_alpha(ctx,
        GPoint(p1.x + ux * s / 1024,       p1.y + uy * s / 1024),
        GPoint(p1.x + ux * (s + 4) / 1024, p1.y + uy * (s + 4) / 1024),
        GColorWhite, ALPHA_100);
    }

    // Extended centre lines: 0.5 NM solid then dashed to 1.7 NM at true
    // scale; in proportion to the runway when the airport is scaled up.
    int solid = zoomed ? len / 4 : RADAR_R_MAX / (2 * s_range_nm);
    int total = zoomed ? len * 3 / 4 : RADAR_R_MAX * 17 / (10 * s_range_nm);
    draw_extension(ctx, p1, -ux, -uy, solid, total);
    draw_extension(ctx, p2,  ux,  uy, solid, total);
    // Put numbers on the side away from the other runways.
    int mx = (p1.x + p2.x) / 2 - centre.x, my = (p1.y + p2.y) / 2 - centre.y;
    int cross = mx * (-uy) + my * ux;      // >0: runway lies to the left of its direction
    int side = cross >= 0 ? 1 : -1;
    draw_designator(ctx, rec + 9,  p1, -ux, -uy, -side);
    draw_designator(ctx, rec + 12, p2,  ux,  uy,  side);
  }
}
