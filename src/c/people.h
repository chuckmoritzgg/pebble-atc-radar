// people.h — up to four people who share their location, drawn on the scope.
#pragma once
#include <pebble.h>

void   people_load(void);
void   people_save(void);
// Reads PEOPLE from an AppMessage. Returns true if it was there.
bool   people_update_from_dict(DictionaryIterator *iter);
void   people_draw(GContext *ctx);
GColor people_color(int index);        // 0 to 3
bool   people_is_old(uint32_t time);   // the position is no longer fresh
