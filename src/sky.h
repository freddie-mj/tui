#ifndef SKY_H
#define SKY_H

#include "theme.h"

// The rippling, starry sky that the splash screen and the screen saver share.

typedef struct {
    uint32_t shades[3]; // top, middle and bottom
    uint32_t star;
    uint32_t ink; // for large shapes drawn on it, such as the logo
} SkyColours;

typedef struct {
    const Screen *scr; // it fills the whole of it
    SkyColours colours;
    double seconds; // how long it has been moving. Run this slower for a calmer sky
} Sky;

#define SKY_DUSK 19.0
// Its colours follow the hour, from 0 to 24.
Sky sky_at(const Screen *scr, ThemeId theme, Mode mode, double hour, double seconds);
void sky_paint(const Sky *sky);

// The colour behind one half-block pixel.
uint32_t sky_colour(const Sky *sky, int pixel_row, int col);
// Draws the '#'s of some art in ink, where shown is how far it has faded in, from 0 to 1.
void sky_stamp(const Sky *sky, const char *const *art, int art_rows, int pixel_row, int col, double shown);
// One line of text in the middle, or nothing if it doesn't fit.
void sky_write(const Sky *sky, const char *text, int row, int nudge, uint32_t colour, double shown);

#endif //SKY_H
