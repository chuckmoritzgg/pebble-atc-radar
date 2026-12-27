// hud.c
#include "hud.h"
#include "draw.h"
#include "layout.h"
#include "map.h"
#include "slots.h"
#include "state.h"

static const char *MONTH_ABBR[12] = {
  "Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"
};

static const char *DAY_ABBR[7] = { "Sun","Mon","Tue","Wed","Thu","Fri","Sat" };

// B612 Bold (the Airbus cockpit display font, SIL OFL), digits and colon only.
static GFont s_clock_font;

void hud_init(void) {
#if defined(PBL_ROUND)
  s_clock_font = fonts_load_custom_font(resource_get_handle(RESOURCE_ID_FONT_CLOCK_58));
#else
  s_clock_font = fonts_load_custom_font(resource_get_handle(RESOURCE_ID_FONT_CLOCK_53));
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
#define CLOCK_RECT  GRect(0, 16, SCR_W, 66)
#define LECO_DX     0      // moves the clock when it is in LECO, whose digits
#define LECO_DY     -3     // are wider and sit lower in their box
#define ICAO_RECT   GRect(20, 64, 104, 28)
#define ICAO_ALIGN  GTextAlignmentRight
#define DATE_RECT   GRect(134, 69, 100, 22)
#define DATE_ALIGN  GTextAlignmentLeft
#define STATUS_Y    (g_state.rows ? ROWS_TOP - 31 : 214)     // map / ADS-B status, bottom of the scope
#define QUIET_Y     (g_state.rows ? ROWS_TOP - 15 : 232)     // STBY pill, below the scope
#else
#define CLOCK_RECT  GRect(0, -7, SCR_W, 64)
#define LECO_DX     6      // clear of the battery and Bluetooth icons
#define LECO_DY     -6
#define ICAO_RECT   GRect(4, 41, 96, 28)
#define ICAO_ALIGN  GTextAlignmentLeft
#define DATE_RECT   GRect(100, 46, 96, 22)
#define DATE_ALIGN  GTextAlignmentRight
#define STATUS_Y    (g_state.rows ? ROWS_TOP - 34 : 193)
#define QUIET_Y     (g_state.rows ? ROWS_TOP - 17 : 210)
#endif


void hud_draw_header(GContext *ctx) {
  char ltime[12], ldate[20];
  if (clock_is_24h_style()) {
    snprintf(ltime, sizeof(ltime), "%02d:%02d", g_state.now.tm_hour, g_state.now.tm_min);
  } else {
    int h = g_state.now.tm_hour % 12;
    snprintf(ltime, sizeof(ltime), "%d:%02d", h == 0 ? 12 : h, g_state.now.tm_min);
  }
  GFont clock_font = s_clock_font;
  GRect clock_rect = CLOCK_RECT;
  if (g_state.leco_clock) {
    clock_font = fonts_get_system_font(FONT_KEY_LECO_60_BOLD_NUMBERS_AM_PM);
    clock_rect.origin.x += LECO_DX;
    clock_rect.origin.y += LECO_DY;
  }
  draw_text_boxed(ctx, ltime, clock_font, clock_rect, GTextAlignmentCenter, TH_FG);

  // ICAO code, or the lookup status until the phone has found an airport.
  // Once there is an airport, a status (e.g. a failed river lookup) shows
  // small underneath.
  if (map_has_airport()) {
    text(ctx, map_icao(), FONT_KEY_GOTHIC_28_BOLD, ICAO_RECT, ICAO_ALIGN, THEME(GColorCobaltBlue, GColorPictonBlue));
  } else {
    text(ctx, map_status()[0] ? map_status() : map_icao(), FONT_KEY_GOTHIC_18_BOLD,
         GRect(ICAO_RECT.origin.x, ICAO_RECT.origin.y + 6, ICAO_RECT.size.w, 22), ICAO_ALIGN, THEME(GColorCobaltBlue, GColorPictonBlue));
  }

  int m = g_state.now.tm_mon, wd = g_state.now.tm_wday;
  if (m < 0 || m > 11) m = 0;
  if (wd < 0 || wd > 6) wd = 0;
  snprintf(ldate, sizeof(ldate), "%s %d. %s", DAY_ABBR[wd], g_state.now.tm_mday, MONTH_ABBR[m]);
  text(ctx, ldate, FONT_KEY_GOTHIC_18_BOLD, DATE_RECT, DATE_ALIGN, THEME(GColorDarkGreen, GColorGreen));

  // The boxes behind the ICAO code and the date reach into the clock's
  // digits, so the digits go on top once more, without a box.
  graphics_context_set_text_color(ctx, TH_FG);
  graphics_draw_text(ctx, ltime, clock_font, clock_rect, GTextOverflowModeFill, GTextAlignmentCenter, NULL);
}

// ── Status ──────────────────────────────────────────────────────────────────
void hud_draw_status(GContext *ctx) {
  // Both notes move up when the bottom centre holds a complication.
  int free_y = slots_bottom_centre_top();
  // Map or ADS-B status (e.g. "ADSB NET") at the bottom of the scope
  if (map_has_airport() && map_status()[0]) {
    text(ctx, map_status(), FONT_KEY_GOTHIC_14_BOLD, GRect(CX - 50, free_y - 34 < STATUS_Y ? free_y - 34 : STATUS_Y, 100, 16),
         GTextAlignmentCenter, TH_DIM);
  }

  // Quiet Time: the watch is silent, like a transponder set to standby.
  if (g_state.quiet)
    draw_pill(ctx, "STBY", fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD), CX, free_y - 18 < QUIET_Y ? free_y - 18 : QUIET_Y, 18, GColorWhite, GColorOrange);

#if defined(PBL_ROUND)
  // Battery and Bluetooth, top centre above the clock
  draw_battery_icon(ctx, GRect(108, 6, 16, 8), g_state.battery, g_state.charging);
  draw_bt_icon(ctx, 134, 3, g_state.bt_ok ? HAND_MIN_COL : GColorRed);
#else
  // Battery and Bluetooth, top left beside the clock
  draw_battery_icon(ctx, GRect(4, 6, 16, 8), g_state.battery, g_state.charging);
  draw_bt_icon(ctx, 7, 18, g_state.bt_ok ? HAND_MIN_COL : GColorRed);
#endif
  slots_draw(ctx);
}
