#ifndef HEADER_H
#define HEADER_H

#include "theme.h"

// Decides which frame of each of the theme's animations is showing. They all run side by side.
typedef struct {
    HeaderState state;
    const Theme *theme; // whose animations are running
    int64_t started_ms;
    int64_t tick; // since then
    int64_t starts[MAX_ANIMATIONS]; // the tick each RANDOM or ONCE animation starts, or -1 for never
    bool visible;
    bool entering; // play the theme's entrance at the next chance
} Header;

void header_init(Header *header);

// Call before each paint. now_ms is a clock that never jumps, time is the time of day.
void header_update(Header *header, const Theme *theme, Mode mode, bool visible, int64_t now_ms, time_t time);

// How long until something moves, but never more than limit. Nothing does while it isn't visible.
int header_timeout(const Header *header, int64_t now_ms, int limit);

#endif //HEADER_H
