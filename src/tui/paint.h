#ifndef PAINT_H
#define PAINT_H

#include <stdint.h>

#include "screen.h"

#define ART_PIXEL_COLS 2 // terminal cells are about twice as tall as they are wide

// Drawing helpers. These only change scr->back, so call draw() to show the result.
// Positions count from the top left of area, and anything outside it is skipped.

// The colour `step` of the way from one colour to another, where `steps` is the whole way.
uint32_t mix_colour(uint32_t from, uint32_t to, int step, int steps);

// How far apart two colours are in brightness, from 1 to 21. Shapes need 3 to be easy to see.
double colour_contrast(uint32_t one, uint32_t two);
// Moves a colour towards another, only as far as it takes to stand out from bg.
uint32_t visible_colour(uint32_t colour, uint32_t towards, uint32_t bg);

void fill(const Screen *scr, Rect area, uint32_t cp, const uint32_t *fg, const uint32_t *bg, const uint8_t *attributes);
void fill_gradient(const Screen *scr, Rect area, uint32_t top, uint32_t bottom);
// Fills one row with a character, keeping the background that is already there.
void fill_row(const Screen *scr, Rect area, int row, uint32_t cp, uint32_t fg);

// Write UTF-8 text, one cell per character. Wide ones such as emoji would push the rest of the row
// out of line, so they show as a question mark. Pass nullptr for bg to keep the background that is already there.
void stamp(const Screen *scr, Rect area, const char *text, int row, int col, const uint32_t *fg, const uint32_t *bg, const uint8_t *attributes);
void stamp_centred(const Screen *scr, Rect area, const char *text, int row, const uint32_t *fg, const uint32_t *bg, const uint8_t *attributes);

// Cuts text with more cells than room, ending it with an ellipsis.
void stamp_cut(const Screen *scr, Rect area, const char *text, int row, int col, int room, const uint32_t *fg, const uint8_t *attributes);

// How many cells stamp() uses for text.
int text_cells(const char *text);

// Draws '#' as a solid square and leaves everything else see-through, blending colour left to right.
void stamp_art(const Screen *scr, Rect area, const char *const *art, int art_rows, int row, int col, uint32_t left, uint32_t right);

// Half-block pixels: two to a cell, one above the other, so pixel_row counts twice as fast as row.
// Each keeps whatever was in the other half of its cell.
void stamp_pixel(const Screen *scr, Rect area, int pixel_row, int col, uint32_t colour);
// '#' uses main, 'o' uses accent, and anything else is see-through.
void stamp_sprite(const Screen *scr, Rect area, const char *const *art, int art_rows, int pixel_row, int col, uint32_t main, uint32_t accent);

// Draws a line around the inside edge of area, keeping the background that is already there.
void stamp_box(const Screen *scr, Rect area, uint32_t fg);

#endif //PAINT_H
