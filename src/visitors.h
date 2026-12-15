#ifndef VISITORS_H
#define VISITORS_H

#include "sky.h"

// What passes through the screen saver every minute or two, never two at once.

typedef enum { VISITOR_OWL, VISITOR_CAT, VISITOR_STROLL, VISITOR_MOTH, VISITOR_SHOOTING_STAR, VISITOR_COUNT } Visitor;

typedef struct {
    Visitor visitor;
    int ms;       // how long ago it arrived
    bool flipped; // comes from the other side
} Visit;

// Returns false if nothing is there. Each seed gives a different order and different waits.
bool visit_at(int seed, int64_t elapsed_ms, Visit *visit);

// Only the top sky_rows rows are free for flying in. Nothing shows on a screen too small to keep clear of the clock.
void visit_paint(const Sky *sky, ThemeId theme, Mode mode, const Visit *visit, int sky_rows);

#endif //VISITORS_H
