// hud.h — the big digital clock, ICAO code and date (drawn under the scope),
// and the status readouts: battery, Bluetooth, steps, heart rate, weather and
// UTC (drawn on top).
#pragma once
#include <pebble.h>

void hud_init(void);
void hud_deinit(void);
void hud_draw_header(GContext *ctx);
void hud_draw_status(GContext *ctx);
