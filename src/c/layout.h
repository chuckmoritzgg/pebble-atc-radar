// layout.h — screen geometry for each platform.
//
// The big digital clock sits at the top, the ICAO code and date below it,
// and the radar scope fills the rest. Status readouts use the corners the
// scope leaves free.
#pragma once

#if defined(PBL_ROUND)
// gabbro: 260 x 260 round
#define SCR_W 260
#define SCR_H 260
#define CX 130
#define CY 166
#define RADAR_R_MAX 78
#else
// emery: 200 x 228 rectangular
#define SCR_W 200
#define SCR_H 228
#define CX 100
#define CY 138
#define RADAR_R_MAX 78
#endif
