// hud.c
#include "hud.h"
#include "draw.h"
#include "layout.h"
#include "map.h"
#include "state.h"

static const char *MONTH_ABBR[12] = {
  "Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"
};

#if defined(PBL_ROUND)
#define Y_TIME 34
#define Y_DATE 67
#else
#define Y_TIME 24
#define Y_DATE 57
#endif

void hud_draw_header(GContext *ctx) {
  graphics_context_set_text_color(ctx, GColorChromeYellow);
  graphics_draw_text(ctx, map_icao(), fonts_get_system_font(FONT_KEY_BITHAM_30_BLACK),
                     GRect(0, -2, SCR_W, 24), GTextOverflowModeFill, GTextAlignmentCenter, NULL);

  char ltime[12], ldate[16];
  if (clock_is_24h_style()) {
    snprintf(ltime, sizeof(ltime), "%02d:%02d", g_state.now.tm_hour, g_state.now.tm_min);
  } else {
    int h = g_state.now.tm_hour % 12;
    snprintf(ltime, sizeof(ltime), "%d:%02d", h == 0 ? 12 : h, g_state.now.tm_min);
  }
  int m = g_state.now.tm_mon;
  if (m < 0 || m > 11) m = 0;
  snprintf(ldate, sizeof(ldate), "%d. %s", g_state.now.tm_mday, MONTH_ABBR[m]);

  graphics_context_set_text_color(ctx, GColorBlack);
  graphics_draw_text(ctx, ltime, fonts_get_system_font(FONT_KEY_LECO_28_LIGHT_NUMBERS),
                     GRect(0, Y_TIME, SCR_W, 28), GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
  graphics_context_set_text_color(ctx, GColorDarkGreen);
  graphics_draw_text(ctx, ldate, fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD),
                     GRect(0, Y_DATE, SCR_W, 20), GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
}

static void draw_corner_status(GContext *ctx) {
  draw_battery_icon(ctx, GRect(6, 6, 16, 8), g_state.battery, g_state.charging);
  draw_bt_icon(ctx, 6, 18, g_state.bt_ok ? GColorOxfordBlue : GColorRed);
}

static void draw_utc(GContext *ctx, GFont f9) {
  time_t now_utc = time(NULL);
  struct tm *utc_tm = gmtime(&now_utc);
  char utime[12];
  if (utc_tm) snprintf(utime, sizeof(utime), "%02d:%02d", utc_tm->tm_hour, utc_tm->tm_min);
  else        snprintf(utime, sizeof(utime), "--:--");
  GFont f20 = fonts_get_system_font(FONT_KEY_LECO_20_BOLD_NUMBERS);

#if defined(PBL_ROUND)
  int y = SCR_H - 26;
  graphics_context_set_fill_color(ctx, GColorWhite);
  graphics_fill_rect(ctx, GRect(CX - 60, y, 120, 26), 0, GCornerNone);
  graphics_context_set_text_color(ctx, GColorBlack);
  graphics_draw_text(ctx, utime, f20, GRect(CX - 58, y + 1, 70, 18),
                     GTextOverflowModeFill, GTextAlignmentLeft, NULL);
  graphics_context_set_text_color(ctx, GColorDarkGreen);
  graphics_draw_text(ctx, "UTC", f9, GRect(CX + 12, y + 3, 24, 10),
                     GTextOverflowModeFill, GTextAlignmentLeft, NULL);
#else
  int y = SCR_H - 24;
  graphics_context_set_fill_color(ctx, GColorWhite);
  graphics_fill_rect(ctx, GRect(0, y, SCR_W, 24), 0, GCornerNone);
  graphics_context_set_text_color(ctx, GColorBlack);
  graphics_draw_text(ctx, utime, f20, GRect(4, y + 2, 70, 18),
                     GTextOverflowModeFill, GTextAlignmentLeft, NULL);
  graphics_context_set_text_color(ctx, GColorDarkGreen);
  graphics_draw_text(ctx, "UTC", f9, GRect(78, y + 3, 40, 10),
                     GTextOverflowModeFill, GTextAlignmentLeft, NULL);
#endif
}

void hud_draw_status(GContext *ctx) {
  GFont f9  = fonts_get_system_font(FONT_KEY_GOTHIC_09);
  GFont f18 = fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD);
  draw_corner_status(ctx);

  char stepbuf[12];
  if (g_state.steps >= 1000)
    snprintf(stepbuf, sizeof(stepbuf), "%d.%dk", g_state.steps / 1000, (g_state.steps % 1000) / 100);
  else
    snprintf(stepbuf, sizeof(stepbuf), "%d", g_state.steps);

  char hrbuf[12];
  if (g_state.hr > 0) snprintf(hrbuf, sizeof(hrbuf), "%d", g_state.hr);
  else                snprintf(hrbuf, sizeof(hrbuf), "--");

  char wxbuf[32];
  if (g_state.wx_valid) snprintf(wxbuf, sizeof(wxbuf), "%dC %s", g_state.temp_c, g_state.conditions);
  else                  snprintf(wxbuf, sizeof(wxbuf), "%s", g_state.conditions);

#if defined(PBL_ROUND)
  const int y_hr = 44, hr_icon_x = SCR_W - 24, hr_icon_w = 22, hr_val_w = 50;
  const int y_wx_label = SCR_H - 60, y_wx = SCR_H - 48;
#else
  const int y_hr = 42, hr_icon_x = SCR_W - 22, hr_icon_w = 20, hr_val_w = 52;
  const int y_wx_label = SCR_H - 32, y_wx = SCR_H - 20;   // right of the UTC readout
#endif

  // Steps, top right; green once the daily goal is reached
  bool goal = g_state.steps >= g_state.steps_goal;
  graphics_context_set_text_color(ctx, GColorBlack);
  graphics_draw_text(ctx, "STEPS", f9, GRect(SCR_W - 78, 6, 72, 12),
                     GTextOverflowModeFill, GTextAlignmentRight, NULL);
  graphics_context_set_text_color(ctx, goal ? GColorIslamicGreen : GColorBlack);
  graphics_draw_text(ctx, stepbuf, f18, GRect(SCR_W - 78, 18, 72, 22),
                     GTextOverflowModeFill, GTextAlignmentRight, NULL);

  // Heart rate
  graphics_context_set_text_color(ctx, GColorDarkCandyAppleRed);
  graphics_draw_text(ctx, "❤", f18, GRect(hr_icon_x, y_hr, hr_icon_w, 22),
                     GTextOverflowModeFill, GTextAlignmentLeft, NULL);
  graphics_context_set_text_color(ctx, GColorBlack);
  graphics_draw_text(ctx, hrbuf, f18, GRect(SCR_W - 78, y_hr, hr_val_w, 22),
                     GTextOverflowModeFill, GTextAlignmentRight, NULL);

  // UTC strip first, so it overlays the scope edge; weather sits beside it
  draw_utc(ctx, f9);

  // Weather
  graphics_context_set_text_color(ctx, GColorDarkGreen);
  graphics_draw_text(ctx, g_state.city[0] != '\0' ? g_state.city : "WX", f9,
                     GRect(SCR_W - 92, y_wx_label, 90, 12),
                     GTextOverflowModeFill, GTextAlignmentRight, NULL);
  graphics_draw_text(ctx, wxbuf, f18, GRect(SCR_W - 92, y_wx, 90, 22),
                     GTextOverflowModeFill, GTextAlignmentRight, NULL);
}
