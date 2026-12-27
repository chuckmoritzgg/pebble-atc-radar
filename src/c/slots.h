// slots.h — the configurable places (complications).
#pragma once
#include <pebble.h>

#define SLOT_COUNT 10   // four corners, then six extra places
#define LINE_COUNT 4    // address lines at the bottom; COMP_SLOT 10 to 13

typedef enum {
  SLOT_OFF = 0,
  SLOT_STEPS,
  SLOT_HR,
  SLOT_UTC,
  SLOT_WX,
  SLOT_PLUGIN,     // label and value sent by the phone (src/pkjs/complications.js)
  SLOT_PERSON_1,   // the same, for a person sharing their location
  SLOT_PERSON_2,
  SLOT_ALARM,      // the next alarm set on the watch
  SLOT_PERSON_3,   // after the others, because the numbers are stored
  SLOT_PERSON_4
} SlotKind;

void slots_load(void);
void slots_save(void);            // keeps the phone's texts for the next start
// Reads SLOT_n settings and COMP_* texts. Returns true if anything changed.
bool slots_update_from_dict(DictionaryIterator *iter);
void slots_draw(GContext *ctx);
int  slots_bottom_centre_top(void);   // top of the bottom centre slot, below the screen if it is empty
