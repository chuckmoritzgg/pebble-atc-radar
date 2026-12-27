// slots.c
#include "slots.h"
#include "draw.h"
#include "layout.h"
#include "people.h"
#include "state.h"

#define PERSIST_KEY_SLOT_KINDS 50
#define PERSIST_KEY_SLOT_TEXT  51    // 51..64, the last four for the address lines
#define LABEL_SIZE 16
#define VALUE_SIZE 64
#define TEXT_COUNT (SLOT_COUNT + LINE_COUNT)

typedef struct {
  char     label[LABEL_SIZE];
  char     value[VALUE_SIZE];
  uint32_t time;                     // when the reading was taken, 0 if unknown
} SlotText;

static uint8_t  s_kind[SLOT_COUNT] = { SLOT_STEPS, SLOT_HR, SLOT_UTC, SLOT_WX };   // the rest SLOT_OFF
static SlotText s_text[TEXT_COUNT];

// Where slot 1..4 sit. label_y is the small upper line, value_y the main one.
typedef struct {
  int16_t x, w, label_y, value_y;
  GTextAlignment align;
} SlotPlace;

#if defined(PBL_ROUND)
static const SlotPlace PLACES[SLOT_COUNT] = {
  // x, w, label_y, value_y
  {   2, 50, 108, 122, GTextAlignmentCenter },   // upper left
  {   2, 50, 150, 166, GTextAlignmentCenter },   // lower left
  { 194, 52,  98, 112, GTextAlignmentCenter },   // upper right
  { 200, 52, 138, 154, GTextAlignmentCenter },   // lower right
  {  52, 50, 194, 208, GTextAlignmentCenter },   // bottom left
  { 158, 50, 194, 208, GTextAlignmentCenter },   // bottom right
  { 104, 52, 216, 230, GTextAlignmentCenter },   // bottom centre
  {  56, 46, 138, 151, GTextAlignmentCenter },   // inner left
  { 156, 46, 138, 151, GTextAlignmentCenter },   // inner right
  { 104, 52,  88, 101, GTextAlignmentCenter },   // top centre
};
#else
static const SlotPlace PLACES[SLOT_COUNT] = {
  {   2, 60,  67,  81, GTextAlignmentLeft  },    // top left, below the ICAO code
  { 138, 60,  64,  79, GTextAlignmentRight },    // top right
  {   2, 68, 186, 202, GTextAlignmentLeft  },    // bottom left
  { 130, 68, 186, 202, GTextAlignmentRight },    // bottom right
  {   2, 56, 104, 118, GTextAlignmentLeft  },    // upper middle left
  { 142, 56, 104, 118, GTextAlignmentRight },    // upper middle right
  {  72, 56, 186, 202, GTextAlignmentCenter },   // bottom centre
  {   2, 56, 145, 159, GTextAlignmentLeft  },    // lower middle left
  { 142, 56, 145, 159, GTextAlignmentRight },    // lower middle right
  {  72, 56,  60,  73, GTextAlignmentCenter },   // top centre, below the date
};
#endif

static SlotKind kind_from_text(const char *s) {
  if (!strcmp(s, "off"))   return SLOT_OFF;
  if (!strcmp(s, "steps")) return SLOT_STEPS;
  if (!strcmp(s, "hr"))    return SLOT_HR;
  if (!strcmp(s, "utc"))   return SLOT_UTC;
  if (!strcmp(s, "wx"))    return SLOT_WX;
  if (!strcmp(s, "alarm")) return SLOT_ALARM;
  if (!strcmp(s, "p1"))    return SLOT_PERSON_1;
  if (!strcmp(s, "p2"))    return SLOT_PERSON_2;
  if (!strcmp(s, "p3"))    return SLOT_PERSON_3;
  if (!strcmp(s, "p4"))    return SLOT_PERSON_4;
  return SLOT_PLUGIN;
}

// 0 to 3 for a person, else -1
static int person_of(int kind) {
  switch (kind) {
    case SLOT_PERSON_1: return 0;
    case SLOT_PERSON_2: return 1;
    case SLOT_PERSON_3: return 2;
    case SLOT_PERSON_4: return 3;
    default:            return -1;
  }
}

// Slots whose text comes from the phone
static bool has_text(int kind) { return kind == SLOT_PLUGIN || person_of(kind) >= 0; }

static void update_rows(void) {
  g_state.rows = 0;
  for (int i = 0; i < LINE_COUNT; i++) if (s_text[SLOT_COUNT + i].value[0]) g_state.rows++;
}

void slots_load(void) {
  uint8_t kinds[SLOT_COUNT];
  int n = persist_read_data(PERSIST_KEY_SLOT_KINDS, kinds, sizeof(kinds));
  for (int i = 0; i < n && i < SLOT_COUNT; i++) if (kinds[i] <= SLOT_PERSON_4) s_kind[i] = kinds[i];
  for (int i = 0; i < TEXT_COUNT; i++) {
    if (persist_read_data(PERSIST_KEY_SLOT_TEXT + i, &s_text[i], sizeof(SlotText)) != (int)sizeof(SlotText))
      memset(&s_text[i], 0, sizeof(SlotText));
    s_text[i].label[LABEL_SIZE - 1] = '\0';
    s_text[i].value[VALUE_SIZE - 1] = '\0';
  }
  update_rows();
}

void slots_save(void) {
  for (int i = 0; i < TEXT_COUNT; i++) {
    bool used = i < SLOT_COUNT ? has_text(s_kind[i]) : s_text[i].value[0] != '\0';
    if (used) persist_write_data(PERSIST_KEY_SLOT_TEXT + i, &s_text[i], sizeof(SlotText));
    else if (persist_exists(PERSIST_KEY_SLOT_TEXT + i)) persist_delete(PERSIST_KEY_SLOT_TEXT + i);
  }
}

static void copy_text(char *dst, size_t size, const Tuple *t) {
  if (!t || t->type != TUPLE_CSTRING) return;
  strncpy(dst, t->value->cstring, size - 1);
  dst[size - 1] = '\0';
}

bool slots_update_from_dict(DictionaryIterator *iter) {
  const uint32_t setting[SLOT_COUNT] = {
    MESSAGE_KEY_SLOT_1, MESSAGE_KEY_SLOT_2, MESSAGE_KEY_SLOT_3, MESSAGE_KEY_SLOT_4,
    MESSAGE_KEY_SLOT_5, MESSAGE_KEY_SLOT_6, MESSAGE_KEY_SLOT_7, MESSAGE_KEY_SLOT_8,
    MESSAGE_KEY_SLOT_9, MESSAGE_KEY_SLOT_10
  };
  bool changed = false;
  for (int i = 0; i < SLOT_COUNT; i++) {
    Tuple *t = dict_find(iter, setting[i]);
    if (!t || t->type != TUPLE_CSTRING) continue;
    s_kind[i] = kind_from_text(t->value->cstring);
    changed = true;
  }
  if (changed) persist_write_data(PERSIST_KEY_SLOT_KINDS, s_kind, sizeof(s_kind));

  Tuple *t = dict_find(iter, MESSAGE_KEY_COMP_SLOT);
  if (t) {
    int slot = (int)t->value->int32;
    if (slot >= 0 && slot < TEXT_COUNT) {
      copy_text(s_text[slot].label, LABEL_SIZE, dict_find(iter, MESSAGE_KEY_COMP_LABEL));
      copy_text(s_text[slot].value, VALUE_SIZE, dict_find(iter, MESSAGE_KEY_COMP_VALUE));
      Tuple *when = dict_find(iter, MESSAGE_KEY_COMP_TIME);
      s_text[slot].time = when ? when->value->uint32 : 0;
      update_rows();
      changed = true;
    }
  }
  return changed;
}

// ── Drawing ─────────────────────────────────────────────────────────────────
static int text_width(const char *s, GFont font) {
  return graphics_text_layout_get_content_size(s, font, GRect(0, 0, 1000, 30),
                                               GTextOverflowModeFill, GTextAlignmentLeft).w;
}

// One line of text in the slot: in the big font if it fits, else the small
// one, else cut short with an ellipsis.
static void draw_line_fit(GContext *ctx, const SlotPlace *p, const char *text, bool big, int y, GColor col) {
  char s[VALUE_SIZE + 4];
  strncpy(s, text, VALUE_SIZE - 1);
  s[VALUE_SIZE - 1] = '\0';
  GFont small = fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD);
  GFont font  = big ? fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD) : small;
  if (big && text_width(s, font) > p->w) { font = small; y += 3; }
  size_t n = strlen(s);
  while (n > 1 && text_width(s, font) > p->w) {
    do { n--; } while (n > 1 && ((uint8_t)s[n] & 0xC0) == 0x80);   // whole UTF-8 characters
    while (n > 1 && (s[n - 1] == ' ' || s[n - 1] == ',' || s[n - 1] == '-')) n--;
    strcpy(s + n, "\u2026");
  }
  // Two px of slack, so rounding never wraps the line.
  int slack = p->align == GTextAlignmentLeft ? 0 : (p->align == GTextAlignmentRight ? 2 : 1);
  draw_text_boxed(ctx, s, font, GRect(p->x - slack, y, p->w + 2, font == small ? 18 : 22), p->align, col);
}

static void draw_steps(GContext *ctx, const SlotPlace *p) {
  char buf[12];
  if (g_state.steps >= 1000) snprintf(buf, sizeof(buf), "%d.%dk", g_state.steps / 1000, (g_state.steps % 1000) / 100);
  else                       snprintf(buf, sizeof(buf), "%d", g_state.steps);
  int x = p->x + 2;
  if (p->align == GTextAlignmentCenter)     x = p->x + p->w / 2 - 7;
  else if (p->align == GTextAlignmentRight) x = p->x + p->w - 15;
#if defined(PBL_ROUND)
  int y = p->value_y - 10;
#else
  int y = p->value_y - 8;
#endif
  draw_steps_icon(ctx, x, y, TH_FG);
  draw_line_fit(ctx, p, buf, true, p->value_y,
                g_state.steps >= g_state.steps_goal ? THEME(GColorIslamicGreen, GColorGreen) : TH_FG);
}

static void draw_hr(GContext *ctx, const SlotPlace *p) {
  char buf[12];
  if (g_state.hr > 0) snprintf(buf, sizeof(buf), "%d", g_state.hr);
  else                snprintf(buf, sizeof(buf), "--");
  if (p->align == GTextAlignmentCenter) {
    draw_line_fit(ctx, p, "\u2764", true, p->label_y, HAND_HR_COL);
    draw_line_fit(ctx, p, buf, true, p->value_y, TH_FG);
    return;
  }
  // Heart and number share a line, which leaves room for the town above.
  SlotPlace heart = *p, num = *p;
  heart.w = 18;
  num.w = p->w - 18;
  if (p->align == GTextAlignmentRight) heart.x = p->x + p->w - 18;
  else                                 num.x = p->x + 18;
  draw_line_fit(ctx, &heart, "\u2764", true, p->value_y, HAND_HR_COL);
  draw_line_fit(ctx, &num, buf, true, p->value_y, TH_FG);
}

static void draw_utc(GContext *ctx, const SlotPlace *p) {
  char buf[12] = "--:--";
  time_t now = time(NULL);
  struct tm *utc = gmtime(&now);
  if (utc) snprintf(buf, sizeof(buf), "%02d:%02d", utc->tm_hour, utc->tm_min);
#if defined(PBL_ROUND)
  int time_y = p->label_y - 2, label_y = p->value_y + 2;    // time first, as on the big clock
#else
  int time_y = p->value_y, label_y = p->label_y;
#endif
  draw_line_fit(ctx, p, "UTC", false, label_y, THEME(GColorDarkGreen, GColorGreen));
  draw_text_boxed(ctx, buf, fonts_get_system_font(FONT_KEY_LECO_20_BOLD_NUMBERS),
                  GRect(p->align == GTextAlignmentCenter ? p->x - 5 : p->x, time_y, p->align == GTextAlignmentCenter ? p->w + 10 : p->w, 20),
                  p->align, TH_FG);
}

// The next alarm set on the watch, with its weekday if it is over a day away.
static void draw_alarm(GContext *ctx, const SlotPlace *p) {
  char label[16] = "Alarm", value[12] = "--";
  time_t at;
  if (alarm_service_peek_next(&at)) {
    struct tm *t = localtime(&at);
    if (t) {
      strftime(value, sizeof(value), clock_is_24h_style() ? "%H:%M" : "%l:%M%P", t);
      if (at - time(NULL) >= 24 * 60 * 60) strftime(label, sizeof(label), "Alm %a", t);
    }
  }
  draw_line_fit(ctx, p, label, false, p->label_y, THEME(GColorDarkGreen, GColorGreen));
  draw_line_fit(ctx, p, value[0] == ' ' ? value + 1 : value, true, p->value_y, TH_FG);
}

static void draw_wx(GContext *ctx, const SlotPlace *p) {
  char buf[12];
  if (g_state.wx_valid) {
    snprintf(buf, sizeof(buf), "%d°C", g_state.temp_c);
#if defined(PBL_ROUND)
    int y = p->label_y - 4;
#else
    int y = p->value_y - (p->value_y - p->label_y < 16 ? 15 : 20);   // closer where rows are tight
#endif
    draw_line_fit(ctx, p, buf, true, y, TH_FG);
  }
  draw_line_fit(ctx, p, g_state.conditions, true, p->value_y, TH_FG);
}

// Pebble Time 2 has no room for the lower middle places above three or more
// address lines.
static bool no_room(int i) {
#if defined(PBL_ROUND)
  return false;
#else
  return (i == 7 || i == 8) && g_state.rows > 2;
#endif
}

static SlotPlace place_of(int i) {
  SlotPlace p = PLACES[i];
  if (!g_state.rows) return p;
  // Everything moves up to make room for the address lines.
#if defined(PBL_ROUND)
  int bottom = ROWS_TOP - 33;
  if (i >= 4 && i <= 6) {
    p.x += i == 4 ? 4 : (i == 6 ? 2 : 0);
    p.w = i == 6 ? 48 : 46;
    p.label_y = bottom;
    p.value_y = bottom + 14;
  } else if (i == 7 || i == 8) {
    int y = bottom - 38 < p.label_y ? bottom - 38 : p.label_y;
    p.value_y += y - p.label_y;
    p.label_y = y;
  } else if (i <= 1 && g_state.rows == MAX_ROWS) {
    p.label_y -= 12;
    p.value_y -= 12;
  }
#else
  int up = ROW_H * g_state.rows - 5;
  if (p.label_y > 180)      { p.label_y -= up; p.value_y -= up; }
  else if (p.label_y > 140) { p.label_y = BY_ROWS(145, 138, 128, 0, 0); p.value_y = p.label_y + 13; }
  else if (p.label_y > 100) { p.label_y = BY_ROWS(104, 101, 97, 97, 96); p.value_y = p.label_y + 13; }
#endif
  return p;
}

#define BOTTOM_CENTRE 6

// A text too long for its place may reach further in over the radar, never out
// over the edge of the screen. Not where another place could be in the way.
#define WIDE_W 96
static SlotPlace widened(int slot, const char *text) {
  SlotPlace p = place_of(slot);
  if (text_width(text, fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD)) <= p.w) return p;
#if defined(PBL_ROUND)
  if (slot > 3) return p;
  bool left = slot < 2;
  if (s_kind[left ? 7 : 8] != SLOT_OFF) return p;       // the inner place on that side
  int dy = p.value_y + 18 - SCR_H / 2;
  int half = isqrt32((SCR_W / 2) * (SCR_W / 2) - dy * dy) - 4;     // to the round edge
  p.align = left ? GTextAlignmentLeft : GTextAlignmentRight;
  p.x = left ? SCR_W / 2 - half : SCR_W / 2 + half - WIDE_W;
#else
  if (p.align == GTextAlignmentCenter) return p;
  if ((slot == 2 || slot == 3) && s_kind[BOTTOM_CENTRE] != SLOT_OFF) return p;
  if (p.align == GTextAlignmentRight) p.x -= WIDE_W - p.w;
#endif
  p.w = WIDE_W;
  return p;
}

static void draw_text_slot(GContext *ctx, int slot, const SlotText *t, SlotKind kind) {
  // With names hidden, the person's colour tells them apart.
  bool person = person_of(kind) >= 0;
  GColor label_col = person ? people_color(person_of(kind)) : THEME(GColorDarkGreen, GColorGreen);
  bool old = person && t->time && people_is_old(t->time);
  SlotPlace place = widened(slot, t->value);
  const SlotPlace *p = &place;
  draw_line_fit(ctx, p, t->label, false, p->label_y, label_col);
  draw_line_fit(ctx, p, t->value[0] ? t->value : "--", true, p->value_y, old ? TH_DIM : (t->label[0] ? TH_FG : label_col));
}

// The place for address line row (0 is the top one)
static SlotPlace line_place(int row) {
  int y = ROWS_TOP + row * ROW_H;
  SlotPlace p = { 3, 194, y, y, GTextAlignmentLeft };
#if defined(PBL_ROUND)
  int dy = y + 14 - SCR_H / 2;
  int half = isqrt32((SCR_W / 2) * (SCR_W / 2) - dy * dy) - 5;     // to the round edge
  p.x = SCR_W / 2 - half;
  p.w = 2 * half;
#endif
  return p;
}

// The people in full, a line each: name, then place or address.
static void draw_address_lines(GContext *ctx) {
  GFont bold = fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD);
  int row = 0;
  for (int i = 0; i < LINE_COUNT; i++) {
    const SlotText *t = &s_text[SLOT_COUNT + i];
    if (!t->value[0]) continue;
    SlotPlace name = line_place(row++);
    int full = name.w, nw = text_width(t->label, bold), vw = text_width(t->value, bold);
    if (nw + 5 + vw > full && nw > full / 3) nw = full / 3;       // a long address goes first
#if defined(PBL_ROUND)
    if (nw + 5 + vw < full) name.x += (full - nw - 5 - vw) / 2;   // centred when it is short
#endif
    SlotPlace value = name;
    name.w = nw;
    if (nw > 0) {
      value.x = name.x + nw + 5;
      value.w = full - nw - 5;
      draw_line_fit(ctx, &name, t->label, false, name.label_y, people_color(i));
    }
    GColor col = nw > 0 ? TH_FG : people_color(i);     // the colour stands in for a hidden name
    draw_line_fit(ctx, &value, t->value, false, value.value_y, t->time && people_is_old(t->time) ? TH_DIM : col);
  }
}

int slots_bottom_centre_top(void) {
  return s_kind[BOTTOM_CENTRE] == SLOT_OFF ? SCR_H + 40 : place_of(BOTTOM_CENTRE).label_y;
}

void slots_draw(GContext *ctx) {
  if (g_state.rows) draw_address_lines(ctx);
  for (int i = 0; i < SLOT_COUNT; i++) {
    if (no_room(i)) continue;
    SlotPlace place = place_of(i);
    const SlotPlace *p = &place;
    switch (s_kind[i]) {
      case SLOT_OFF:   break;
      case SLOT_STEPS: draw_steps(ctx, p); break;
      case SLOT_HR:    draw_hr(ctx, p);    break;
      case SLOT_UTC:   draw_utc(ctx, p);   break;
      case SLOT_WX:    draw_wx(ctx, p);    break;
      case SLOT_ALARM: draw_alarm(ctx, p); break;
      default:         draw_text_slot(ctx, i, &s_text[i], (SlotKind)s_kind[i]); break;
    }
  }

  if (g_state.hide_town) return;
#if defined(PBL_ROUND)
  if (g_state.rows == MAX_ROWS) return;      // the address lines take its place
  draw_text_boxed(ctx, g_state.city, fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD), GRect(196, 176, 54, 18),
                  GTextAlignmentCenter, THEME(GColorDarkGreen, GColorGreen));
#else
  // The town uses the upper line of the top right corner, when that is free.
  if (s_kind[1] == SLOT_HR || s_kind[1] == SLOT_OFF)
    draw_text_boxed(ctx, g_state.city, fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD), GRect(130, 64, 68, 18),
                    GTextAlignmentRight, THEME(GColorDarkGreen, GColorGreen));
#endif
}
