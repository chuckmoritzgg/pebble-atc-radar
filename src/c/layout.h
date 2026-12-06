// layout.h — screen geometry for each platform.
#pragma once

#if defined(PBL_ROUND)
// gabbro: 260 x 260 round
#define SCR_W 260
#define SCR_H 260
#define CX 130
#define CY 120
#else
// emery: 200 x 228 rectangular
#define SCR_W 200
#define SCR_H 228
#define CX 100
#define CY 110
#endif

// Radius of the outermost range ring, in pixels. The airport map is scaled so
// that the selected range (in NM, sent by the phone) fills this radius.
#if defined(PBL_ROUND)
#define RADAR_R_MAX 116
#else
#define RADAR_R_MAX 92
#endif
