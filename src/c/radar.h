// radar.h — range rings, the sweep painting real aircraft, and the clock
// hands drawn as two radar blips.
#pragma once
#include <pebble.h>

void radar_draw_scope(GContext *ctx);   // rings, ticks, sweep, targets
void radar_draw_hands(GContext *ctx);
void radar_draw_hand_labels(GContext *ctx);   // on top of everything
void radar_clear_targets(void);
// Reads TRAFFIC from an AppMessage. Returns true if it was there.
bool radar_update_traffic(DictionaryIterator *iter);
