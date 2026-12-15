#ifndef GLYPHS_H
#define GLYPHS_H

#include <stdint.h>

enum {
    BLK_EMPTY  = 0x0020,
    BLK_LIGHT  = 0x2591,
    BLK_MEDIUM = 0x2592,
    BLK_DARK   = 0x2593,
    BLK_FULL   = 0x2588,
    BLK_UPPER_HALF = 0x2580,
    BLK_LEFT_HALF  = 0x258C,
};

enum {
    BOX_HORIZONTAL   = 0x2500,
    BOX_VERTICAL     = 0x2502,
    BOX_TOP_LEFT     = 0x256D,
    BOX_TOP_RIGHT    = 0x256E,
    BOX_BOTTOM_RIGHT = 0x256F,
    BOX_BOTTOM_LEFT  = 0x2570,
};

static constexpr uint32_t BLK_SHADE[] = {
    BLK_EMPTY, BLK_LIGHT, BLK_MEDIUM, BLK_DARK, BLK_FULL,
};

#define BLK_SHADE_LEVELS (sizeof(BLK_SHADE) / sizeof(BLK_SHADE[0]))

#define UTF8_MAX_BYTES 4

// Returns 0 for marks that join the character before, 2 for wide characters such as emoji, or 1.
int glyph_cells(uint32_t cp);

int utf8_encode(uint32_t cp, char *out);

// Returns the number of bytes used, 0 if the character is cut short, or -1 if it is invalid.
int utf8_decode(const char *bytes, int count, uint32_t *cp);

#endif //GLYPHS_H
