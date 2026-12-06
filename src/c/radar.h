// radar.h — range rings, the sweep with its ghost targets, and the clock hands
// drawn as two radar blips.
#pragma once
#include <pebble.h>

void radar_draw_scope(GContext *ctx);   // rings, ticks, sweep, targets
void radar_draw_hands(GContext *ctx);
void radar_clear_targets(void);
