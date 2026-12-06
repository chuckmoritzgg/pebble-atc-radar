// map.h — the nearest aerodrome (ICAO code, runways, rivers), as sent by the
// phone and kept in persistent storage so it shows instantly after a restart.
#pragma once
#include <pebble.h>

void        map_load(void);
// Reads the map tuples from an AppMessage. Returns true if anything changed.
bool        map_update_from_dict(DictionaryIterator *iter);

const char *map_icao(void);       // "----" until the phone has sent an airport
bool        map_has_airport(void);
const char *map_status(void);     // lookup status from the phone, e.g. "SEARCH"
int         map_range_nm(void);   // radar range in NM (outer ring)
int         map_px_per_nm(void);   // may be 0 for wide ranges; prefer map_to_screen
// Metres from the airport (x east, y north) to screen pixels.
GPoint      map_to_screen(int32_t x_m, int32_t y_m);

void        map_draw_rivers(GContext *ctx);
void        map_draw_runways(GContext *ctx);
