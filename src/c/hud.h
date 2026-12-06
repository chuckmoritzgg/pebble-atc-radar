// hud.h — text around the scope: ICAO code, local time and date (drawn under
// the radar), and the status corners: battery, Bluetooth, steps, heart rate,
// weather and UTC (drawn on top).
#pragma once
#include <pebble.h>

void hud_draw_header(GContext *ctx);
void hud_draw_status(GContext *ctx);
