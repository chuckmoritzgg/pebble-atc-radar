// settings.h — user settings (from the phone settings page) and the last
// weather report, both kept in persistent storage.
#pragma once
#include <pebble.h>

void settings_load(void);
// Reads settings and weather tuples. Returns true if anything changed.
bool settings_update_from_dict(DictionaryIterator *iter);
