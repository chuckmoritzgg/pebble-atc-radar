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
  draw_text_boxed(ctx, s, fonts_get_system_font(font), r, align, col);
}

// ── Header: clock, ICAO, date ───────────────────────────────────────────────
#if defined(PBL_ROUND)
#define CLOCK_RECT  GRect(0, 12, SCR_W, 56)
#define ICAO_RECT   GRect(20, 54, 104, 28)
#define ICAO_ALIGN  GTextAlignmentRight
#define DATE_RECT   GRect(134, 59, 100, 22)
#define DATE_ALIGN  GTextAlignmentLeft
#define QUIET_RECT  GRect(4, 88, 46, 16)      // left of the scope, above the steps
#define QUIET_ALIGN GTextAlignmentCenter
#else
#define CLOCK_RECT  GRect(0, -4, SCR_W, 52)
#define ICAO_RECT   GRect(4, 38, 96, 28)
#define ICAO_ALIGN  GTextAlignmentLeft
#define DATE_RECT   GRect(100, 43, 96, 22)
#define DATE_ALIGN  GTextAlignmentRight
#define QUIET_RECT  GRect(160, 2, 38, 16)     // top right, beside the clock
#define QUIET_ALIGN GTextAlignmentRight
#endif

void hud_draw_header(GContext *ctx) {
  char ltime[12], ldate[16];
  if (clock_is_24h_style()) {
    snprintf(ltime, sizeof(ltime), "%02d:%02d", g_state.now.tm_hour, g_state.now.tm_min);
  } else {
    int h = g_state.now.tm_hour % 12;
    snprintf(ltime, sizeof(ltime), "%d:%02d", h == 0 ? 12 : h, g_state.now.tm_min);
  }
  draw_text_boxed(ctx, ltime, s_clock_font, CLOCK_RECT, GTextAlignmentCenter, GColorBlack);

  // ICAO code, or the lookup status until the phone has found an airport.
  // Once there is an airport, a status (e.g. a failed river lookup) shows
  // small underneath.
  if (map_has_airport()) {
    text(ctx, map_icao(), FONT_KEY_GOTHIC_28_BOLD, ICAO_RECT, ICAO_ALIGN, GColorCobaltBlue);
  } else {
    text(ctx, map_status()[0] ? map_status() : map_icao(), FONT_KEY_GOTHIC_18_BOLD,
         GRect(ICAO_RECT.origin.x, ICAO_RECT.origin.y + 6, ICAO_RECT.size.w, 22), ICAO_ALIGN, GColorCobaltBlue);
  }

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

  // Map status (e.g. "RIV TIMEOUT") on the scope, lower left
  if (map_has_airport() && map_status()[0]) {
    GPoint p = polar(CX, CY, RADAR_R_MAX - 18, 205);
    text(ctx, map_status(), FONT_KEY_GOTHIC_14_BOLD, GRect(p.x - 30, p.y - 9, 150, 16),
         GTextAlignmentLeft, GColorDarkGray);
  }
  GFont  f20 = fonts_get_system_font(FONT_KEY_LECO_20_BOLD_NUMBERS);

  // Quiet Time: the watch is silent, like a transponder set to standby.
  if (g_state.quiet)
    text(ctx, "STBY", FONT_KEY_GOTHIC_14_BOLD, QUIET_RECT, QUIET_ALIGN, GColorOrange);

#if defined(PBL_ROUND)
  // Battery and Bluetooth, top centre above the clock
  draw_battery_icon(ctx, GRect(108, 6, 16, 8), g_state.battery, g_state.charging);
  draw_bt_icon(ctx, 134, 3, g_state.bt_ok ? GColorOxfordBlue : GColorRed);

  // Left of the scope: steps and heart rate
  draw_steps_icon(ctx, 22, 112, GColorBlack);
  text(ctx, stepbuf, FONT_KEY_GOTHIC_18_BOLD, GRect(2, 122, 50, 22), GTextAlignmentCenter, steps_col);
  text(ctx, "\u2764", FONT_KEY_GOTHIC_18_BOLD, GRect(2, 150, 50, 20), GTextAlignmentCenter, GColorDarkCandyAppleRed);
  text(ctx, hrbuf, FONT_KEY_GOTHIC_18_BOLD, GRect(2, 166, 50, 22), GTextAlignmentCenter, GColorBlack);

  // Right of the scope: UTC, weather, town
  draw_text_boxed(ctx, utime, f20, GRect(190, 96, 60, 20), GTextAlignmentCenter, GColorBlack);
  text(ctx, "UTC", FONT_KEY_GOTHIC_14_BOLD, GRect(194, 114, 50, 16), GTextAlignmentCenter, GColorDarkGreen);
  if (tempbuf[0])
    text(ctx, tempbuf, FONT_KEY_GOTHIC_18_BOLD, GRect(202, 134, 50, 22), GTextAlignmentCenter, GColorBlack);
  text(ctx, g_state.conditions, FONT_KEY_GOTHIC_18_BOLD, GRect(200, 154, 52, 22), GTextAlignmentCenter, GColorBlack);
  text(ctx, g_state.city, FONT_KEY_GOTHIC_14_BOLD, GRect(196, 176, 54, 18), GTextAlignmentCenter, GColorDarkGreen);
#else
  // Battery and Bluetooth, top left beside the clock
  draw_battery_icon(ctx, GRect(4, 6, 16, 8), g_state.battery, g_state.charging);
  draw_bt_icon(ctx, 7, 18, g_state.bt_ok ? GColorOxfordBlue : GColorRed);

  // Top corners beside the scope: steps left; town and heart rate right
  draw_steps_icon(ctx, 4, 68, GColorBlack);
  text(ctx, stepbuf, FONT_KEY_GOTHIC_18_BOLD, GRect(2, 76, 50, 22), GTextAlignmentLeft, steps_col);
  text(ctx, g_state.city, FONT_KEY_GOTHIC_14_BOLD, GRect(130, 61, 68, 18), GTextAlignmentRight, GColorDarkGreen);
  text(ctx, "\u2764", FONT_KEY_GOTHIC_18_BOLD, GRect(180, 78, 18, 20), GTextAlignmentRight, GColorDarkCandyAppleRed);
  text(ctx, hrbuf, FONT_KEY_GOTHIC_18_BOLD, GRect(140, 78, 40, 22), GTextAlignmentRight, GColorBlack);

  // Bottom corners, no bar: UTC left, weather right. The scope stays whole.
  text(ctx, "UTC", FONT_KEY_GOTHIC_14_BOLD, GRect(4, 186, 40, 16), GTextAlignmentLeft, GColorDarkGreen);
  draw_text_boxed(ctx, utime, f20, GRect(2, 202, 60, 20), GTextAlignmentLeft, GColorBlack);
  if (tempbuf[0])
    text(ctx, tempbuf, FONT_KEY_GOTHIC_18_BOLD, GRect(144, 182, 54, 22), GTextAlignmentRight, GColorBlack);
  text(ctx, g_state.conditions, FONT_KEY_GOTHIC_18_BOLD, GRect(138, 202, 60, 22), GTextAlignmentRight, GColorBlack);
#endif
}
