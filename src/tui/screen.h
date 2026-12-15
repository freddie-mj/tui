#ifndef SCREEN_H
#define SCREEN_H

#include <stdint.h>

enum {
    ATTR_BOLD      = 1 << 0,
    ATTR_ITALIC    = 1 << 1,
    ATTR_UNDERLINE = 1 << 2,
    ATTR_BLINK     = 1 << 3,
    ATTR_REVERSE   = 1 << 4,
    ATTR_DIM       = 1 << 5,
    ATTR_INVISIBLE = 1 << 6,
};

typedef struct {
    uint32_t ch;
    uint32_t fg;
    uint32_t bg;
    uint8_t attr;
} Cell;

static inline bool cell_equals(const Cell *a, const Cell *b) {
    return a->ch == b->ch && a->fg == b->fg && a->bg == b->bg && a->attr == b->attr;
}

typedef struct {
    int cols, rows;
    Cell *back;
    Cell *front;
} Screen;

typedef struct {
    int row, col;
    int rows, cols;
} Rect;

// Allocates both grids at the new size. Returns -1 and leaves the screen alone if that fails.
// Start with a zeroed Screen. The next draw() sends every cell again.
int screen_resize(Screen *scr, int rows, int cols);
void screen_free(Screen *scr);
Rect screen_area(const Screen *scr);

// Returns the number of bytes written, or -1 with the reason in errno.
int draw(const Screen *scr, uint32_t *last_fg, uint32_t *last_bg, uint8_t *last_attr);

// The back cell at row, col counted from the top left of area, or nullptr if that is outside it.
Cell *cell_at(const Screen *scr, Rect area, int row, int col);

int move_cursor(int flat_pos, char *out, int space, int cols);
int set_fg(uint32_t fg, char *out, int space);
int set_bg(uint32_t fg, char *out, int space);
int set_attr(uint8_t attr, char *out, int space);

#define CELL(buf, s, x, y) ((buf)[(y) * (s)->cols + (x)])

#endif //SCREEN_H
