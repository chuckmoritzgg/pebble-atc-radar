// layout.h — screen geometry for each platform.
//
// The big digital clock sits at the top, the ICAO code and date below it,
// and the radar scope fills the rest. Status readouts use the corners the
// scope leaves free. Each address line at the bottom (g_state.rows) makes the
// scope smaller and moves it up.
//
// RADAR_R_MAX is how many px the radar range takes, so it sets the scale; HAND_R
// is the room the hands have. They differ only when the radar fills the whole
// screen (g_state.full_radar), where the map is not cut at a circle.
#pragma once
#include "state.h"

#define MAX_ROWS 4
#define ROW_H    16
// The value for the number of address lines shown, 0 to 4
#define BY_ROWS(...) (((const uint8_t[MAX_ROWS + 1]){ __VA_ARGS__ })[g_state.rows])

#if defined(PBL_ROUND)
// gabbro: 260 x 260 round
#define SCR_W 260
#define SCR_H 260
#define CX 130
#define CY BY_ROWS(140, 134, 134, 128, 122)
#define HAND_R BY_ROWS(90, 81, 76, 66, 56)
#define ROWS_TOP (g_state.rows == 1 ? 214 : 241 - ROW_H * g_state.rows)   // one row alone sits higher, where it is wider
#define RADAR_R_MAX (g_state.full_radar ? 130 : HAND_R)
#else
// emery: 200 x 228 rectangular
#define SCR_W 200
#define SCR_H 228
#define CX 100
#define CY BY_ROWS(126, 126, 121, 116, 109)
#define HAND_R BY_ROWS(88, 84, 74, 63, 54)
#define ROWS_TOP (226 - ROW_H * g_state.rows)
#define RADAR_R_MAX (g_state.full_radar ? 110 : HAND_R)
#endif

// Is a point (at least margin px) inside the part of the screen the radar uses?
static inline bool scope_contains(GPoint p, int margin) {
  if (g_state.full_radar)
    return p.x >= margin && p.y >= margin && p.x < SCR_W - margin && p.y < SCR_H - margin;
  int dx = p.x - CX, dy = p.y - CY, r = RADAR_R_MAX - margin;
  return dx * dx + dy * dy <= r * r;
}
