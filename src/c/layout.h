// layout.h — screen geometry for each platform.
//
// The big digital clock sits at the top, the ICAO code and date below it,
// and the radar scope fills the rest. Status readouts use the corners the
// scope leaves free. With address lines at the bottom (g_state.compact) the
// scope is smaller and sits higher.
#define COMPACT(normal, compact_) (g_state.compact ? (compact_) : (normal))
#pragma once
#include "state.h"

#if defined(PBL_ROUND)
// gabbro: 260 x 260 round
#define SCR_W 260
#define SCR_H 260
#define CX 130
#define CY COMPACT(140, 134)
#define RADAR_R_MAX COMPACT(90, 76)
#else
// emery: 200 x 228 rectangular
#define SCR_W 200
#define SCR_H 228
#define CX 100
#define CY COMPACT(126, 121)
#define RADAR_R_MAX COMPACT(88, 74)
#endif
