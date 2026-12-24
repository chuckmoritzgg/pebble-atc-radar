// layout.h — screen geometry for each platform.
//
// The big digital clock sits at the top, the ICAO code and date below it,
// and the radar scope fills the rest. Status readouts use the corners the
// scope leaves free. With address lines at the bottom (g_state.compact) the
// scope is smaller and sits higher.
//
// RADAR_R_MAX is how many px the radar range takes, so it sets the scale; HAND_R
// is the room the hands have. They differ only when the radar fills the whole
// screen (g_state.full_radar), where the map is not cut at a circle.
#define COMPACT(normal, compact_) (g_state.compact ? (compact_) : (normal))
#pragma once
#include "state.h"

#if defined(PBL_ROUND)
// gabbro: 260 x 260 round
#define SCR_W 260
#define SCR_H 260
#define CX 130
#define CY COMPACT(140, 134)
#define HAND_R COMPACT(90, 76)
#define RADAR_R_MAX (g_state.full_radar ? 130 : HAND_R)
#else
// emery: 200 x 228 rectangular
#define SCR_W 200
#define SCR_H 228
#define CX 100
#define CY COMPACT(126, 121)
#define HAND_R COMPACT(88, 74)
#define RADAR_R_MAX (g_state.full_radar ? 110 : HAND_R)
#endif

// Is a point (at least margin px) inside the part of the screen the radar uses?
static inline bool scope_contains(GPoint p, int margin) {
  if (g_state.full_radar)
    return p.x >= margin && p.y >= margin && p.x < SCR_W - margin && p.y < SCR_H - margin;
  int dx = p.x - CX, dy = p.y - CY, r = RADAR_R_MAX - margin;
  return dx * dx + dy * dy <= r * r;
}
