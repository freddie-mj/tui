#ifndef THEMES_H
#define THEMES_H

#include "theme.h"

extern const Theme AFTERGLOW_THEME; // a place: drifting clouds, a sun that follows the hour, and a cat
extern const Theme EPHEMERIS_THEME; // a timekeeper: a flip date, the real moon, and an owl

// Their animals, one half-block pixel at a time, for the splash screen.
#define ANIMAL_COLS 9
#define CAT_PIXEL_ROWS 6
#define OWL_PIXEL_ROWS 7
// Looking left. Returns '#' for its body, 'o' for its eye, or '.' where there is nothing.
char cat_pixel(bool blinking, int row, int col);
// Looking right. Returns false where there is nothing.
bool owl_pixel(Mode mode, bool blinking, int row, int col, uint32_t *colour);

#endif //THEMES_H
