// hud.c
#include "hud.h"
#include "draw.h"
#include "layout.h"
#include "map.h"
#include "state.h"

static const char *MONTH_ABBR[12] = {
  "Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"
};

// B612 Bold (the Airbus cockpit display font, SIL OFL), digits and colon only.
static GFont s_clock_font;

void hud_init(void) {
#if defined(PBL_ROUND)
  s_clock_font = fonts_load_custom_font(resource_get_handle(RESOURCE_ID_FONT_CLOCK_48));
#else
  s_clock_font = fonts_load_custom_font(resource_get_handle(RESOURCE_ID_FONT_CLOCK_44));
#endif
}

void hud_deinit(void) {
  fonts_unload_custom_font(s_clock_font);
}

static void text(GContext *ctx, const char *s, const char *font, GRect r, GTextAlignment align, GColor col) {
  graphics_context_set_text_color(ctx, col);
  graphics_draw_text(ctx, s, fonts_get_system_font(font), r, GTextOverflowModeFill, align, NULL);
}

// ── Header: clock, ICAO, date ───────────────────────────────────────────────
#if defined(PBL_ROUND)
#define CLOCK_RECT  GRect(0, 12, SCR_W, 56)
#define ICAO_RECT   GRect(20, 62, 104, 28)
#define ICAO_ALIGN  GTextAlignmentRight
#define DATE_RECT   GRect(134, 67, 100, 22)
#define DATE_ALIGN  GTextAlignmentLeft
#else
#define CLOCK_RECT  GRect(0, -4, SCR_W, 52)
#define ICAO_RECT   GRect(4, 38, 96, 28)
#define ICAO_ALIGN  GTextAlignmentLeft
#define DATE_RECT   GRect(100, 43, 96, 22)
#define DATE_ALIGN  GTextAlignmentRight
#endif

void hud_draw_header(GContext *ctx) {
  char ltime[12], ldate[16];
  if (clock_is_24h_style()) {
    snprintf(ltime, sizeof(ltime), "%02d:%02d", g_state.now.tm_hour, g_state.now.tm_min);
  } else {
    int h = g_state.now.tm_hour % 12;
    snprintf(ltime, sizeof(ltime), "%d:%02d", h == 0 ? 12 : h, g_state.now.tm_min);
  }
  graphics_context_set_text_color(ctx, GColorBlack);
  graphics_draw_text(ctx, ltime, s_clock_font, CLOCK_RECT,
                     GTextOverflowModeFill, GTextAlignmentCenter, NULL);

  // ICAO code, or the lookup status until the phone has found an airport
  const char *icao = map_has_airport() ? map_icao()
                   : (map_status()[0] != '\0' ? map_status() : map_icao());
  text(ctx, icao, map_has_airport() ? FONT_KEY_GOTHIC_28_BOLD : FONT_KEY_GOTHIC_18_BOLD,
       map_has_airport() ? ICAO_RECT : GRect(ICAO_RECT.origin.x, ICAO_RECT.origin.y + 6,
                                             ICAO_RECT.size.w, 22),
       ICAO_ALIGN, GColorOxfordBlue);

  int m = g_state.now.tm_mon;
  if (m < 0 || m > 11) m = 0;
  snprintf(ldate, sizeof(ldate), "%d. %s", g_state.now.tm_mday, MONTH_ABBR[m]);
  text(ctx, ldate, FONT_KEY_GOTHIC_18_BOLD, DATE_RECT, DATE_ALIGN, GColorDarkGreen);
}

// ── Status ──────────────────────────────────────────────────────────────────
static void format_steps(char *buf, size_t size) {
  if (g_state.steps >= 1000)
    snprintf(buf, size, "%d.%dk", g_state.steps / 1000, (g_state.steps % 1000) / 100);
  else
    snprintf(buf, size, "%d", g_state.steps);
}

static void format_utc(char *buf, size_t size) {
  time_t now_utc = time(NULL);
  struct tm *utc_tm = gmtime(&now_utc);
  if (utc_tm) snprintf(buf, size, "%02d:%02d", utc_tm->tm_hour, utc_tm->tm_min);
  else        snprintf(buf, size, "--:--");
}

void hud_draw_status(GContext *ctx) {
  char stepbuf[12], hrbuf[12], tempbuf[12], utime[12];
  format_steps(stepbuf, sizeof(stepbuf));
  if (g_state.hr > 0) snprintf(hrbuf, sizeof(hrbuf), "%d", g_state.hr);
  else                snprintf(hrbuf, sizeof(hrbuf), "--");
  if (g_state.wx_valid) snprintf(tempbuf, sizeof(tempbuf), "%d°C", g_state.temp_c);
  else                  tempbuf[0] = '\0';
  format_utc(utime, sizeof(utime));

  GColor steps_col = g_state.steps >= g_state.steps_goal ? GColorIslamicGreen : GColorBlack;
  GFont  f20 = fonts_get_system_font(FONT_KEY_LECO_20_BOLD_NUMBERS);

#if defined(PBL_ROUND)
  // Battery and Bluetooth, top centre above the clock
  draw_battery_icon(ctx, GRect(110, 6, 16, 8), g_state.battery, g_state.charging);
  draw_bt_icon(ctx, 134, 4, g_state.bt_ok ? GColorOxfordBlue : GColorRed);

  // Left of the scope: steps and heart rate
  draw_steps_icon(ctx, 22, 126, GColorBlack);
  text(ctx, stepbuf, FONT_KEY_GOTHIC_18_BOLD, GRect(2, 136, 50, 22), GTextAlignmentCenter, steps_col);
  text(ctx, "❤", FONT_KEY_GOTHIC_18_BOLD, GRect(2, 164, 50, 20), GTextAlignmentCenter, GColorDarkCandyAppleRed);
  text(ctx, hrbuf, FONT_KEY_GOTHIC_18_BOLD, GRect(2, 180, 50, 22), GTextAlignmentCenter, GColorBlack);

  // Right of the scope: town, temperature, conditions
  if (tempbuf[0])
    text(ctx, tempbuf, FONT_KEY_GOTHIC_18_BOLD, GRect(208, 132, 50, 22), GTextAlignmentCenter, GColorBlack);
  text(ctx, g_state.conditions, FONT_KEY_GOTHIC_18_BOLD, GRect(206, 154, 54, 22), GTextAlignmentCenter, GColorBlack);
  text(ctx, g_state.city, FONT_KEY_GOTHIC_14_BOLD, GRect(206, 178, 54, 18), GTextAlignmentCenter, GColorDarkGreen);

  // UTC, bottom centre over the scope edge
  graphics_context_set_fill_color(ctx, GColorWhite);
  graphics_fill_rect(ctx, GRect(CX - 44, 234, 88, 22), 0, GCornerNone);
  graphics_context_set_text_color(ctx, GColorBlack);
  graphics_draw_text(ctx, utime, f20, GRect(CX - 42, 234, 60, 20), GTextOverflowModeFill, GTextAlignmentLeft, NULL);
  text(ctx, "UTC", FONT_KEY_GOTHIC_14_BOLD, GRect(CX + 16, 236, 28, 16), GTextAlignmentLeft, GColorDarkGreen);
#else
  // Battery and Bluetooth, top left beside the clock
  draw_battery_icon(ctx, GRect(4, 6, 16, 8), g_state.battery, g_state.charging);
  draw_bt_icon(ctx, 6, 18, g_state.bt_ok ? GColorOxfordBlue : GColorRed);

  // Town, top right under the date
  text(ctx, g_state.city, FONT_KEY_GOTHIC_14_BOLD, GRect(140, 62, 58, 18), GTextAlignmentRight, GColorDarkGreen);

  // Bottom corners beside the scope: steps left, heart rate right
  draw_steps_icon(ctx, 4, 172, GColorBlack);
  text(ctx, stepbuf, FONT_KEY_GOTHIC_18_BOLD, GRect(2, 180, 50, 22), GTextAlignmentLeft, steps_col);
  text(ctx, "❤", FONT_KEY_GOTHIC_18_BOLD, GRect(176, 164, 22, 20), GTextAlignmentRight, GColorDarkCandyAppleRed);
  text(ctx, hrbuf, FONT_KEY_GOTHIC_18_BOLD, GRect(150, 180, 48, 22), GTextAlignmentRight, GColorBlack);

  // Bottom strip: UTC left, weather right
  int y = SCR_H - 24;
  graphics_context_set_fill_color(ctx, GColorWhite);
  graphics_fill_rect(ctx, GRect(0, y, SCR_W, 24), 0, GCornerNone);
  graphics_context_set_stroke_color(ctx, GColorBlack);
  graphics_draw_line(ctx, GPoint(0, y), GPoint(SCR_W, y));
  graphics_context_set_text_color(ctx, GColorBlack);
  graphics_draw_text(ctx, utime, f20, GRect(4, y + 2, 60, 20), GTextOverflowModeFill, GTextAlignmentLeft, NULL);
  text(ctx, "UTC", FONT_KEY_GOTHIC_14_BOLD, GRect(62, y + 4, 28, 16), GTextAlignmentLeft, GColorDarkGreen);
  char wxbuf[32];
  snprintf(wxbuf, sizeof(wxbuf), "%s%s%s", tempbuf, tempbuf[0] ? " " : "", g_state.conditions);
  text(ctx, wxbuf, FONT_KEY_GOTHIC_18_BOLD, GRect(90, y + 1, 106, 22), GTextAlignmentRight, GColorBlack);
#endif
}
