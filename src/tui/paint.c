#include "paint.h"

#include <math.h>
#include <string.h>

#include "glyphs.h"

uint32_t mix_colour(const uint32_t from, const uint32_t to, const int step, const int steps)
{
    if (steps <= 0) {
        return from;
    }

    uint32_t mixed = 0;
    for (int shift = 0; shift <= 16; shift += 8) {
        const int a = (int)(from >> shift & 0xFF);
        const int b = (int)(to >> shift & 0xFF);
        mixed |= (uint32_t)(a + (b - a) * step / steps) << shift;
    }
    return mixed;
}

static double brightness(const uint32_t colour)
{
    static constexpr double WEIGHTS[] = { 0.0722, 0.7152, 0.2126 }; // blue, green, red
    double sum = 0;
    for (int i = 0; i < 3; i++) {
        const double part = (colour >> 8 * i & 0xFF) / 255.0;
        sum += WEIGHTS[i] * (part <= 0.04045 ? part / 12.92 : pow((part + 0.055) / 1.055, 2.4));
    }
    return sum;
}

double colour_contrast(const uint32_t one, const uint32_t two)
{
    const double a = brightness(one), b = brightness(two);
    return (fmax(a, b) + 0.05) / (fmin(a, b) + 0.05);
}

uint32_t visible_colour(const uint32_t colour, const uint32_t towards, const uint32_t bg)
{
    uint32_t mixed = colour;
    for (int step = 1; step <= 10 && colour_contrast(mixed, bg) < 3; step++) {
        mixed = mix_colour(colour, towards, step, 10);
    }
    return mixed;
}

void fill(const Screen *scr, const Rect area, const uint32_t cp, const uint32_t *fg, const uint32_t *bg, const uint8_t *attributes)
{
    for (int row = 0; row < area.rows; row++) {
        for (int col = 0; col < area.cols; col++) {
            Cell *cell = cell_at(scr, area, row, col);
            if (cell != nullptr) {
                *cell = (Cell){ .ch = cp, .fg = *fg, .bg = *bg, .attr = *attributes };
            }
        }
    }
}

void fill_gradient(const Screen *scr, const Rect area, const uint32_t top, const uint32_t bottom)
{
    const uint8_t attributes = 0;
    for (int row = 0; row < area.rows; row++) {
        const uint32_t colour = mix_colour(top, bottom, row, area.rows - 1);
        const Rect line = { .row = area.row + row, .col = area.col, .rows = 1, .cols = area.cols };
        fill(scr, line, BLK_EMPTY, &colour, &colour, &attributes);
    }
}

void fill_row(const Screen *scr, const Rect area, const int row, const uint32_t cp, const uint32_t fg)
{
    for (int col = 0; col < area.cols; col++) {
        Cell *cell = cell_at(scr, area, row, col);
        if (cell != nullptr) {
            cell->ch = cp;
            cell->fg = fg;
        }
    }
}

// Steps text past one character and gives what to show for it. Returns false at the end.
static bool next_glyph(const char **text, uint32_t *ch)
{
    while (**text != '\0') {
        const int size = utf8_decode(*text, (int)strnlen(*text, UTF8_MAX_BYTES), ch);
        *text += size > 0 ? size : 1;
        const bool printable = size > 0 && *ch >= 0x20 && (*ch < 0x7F || *ch >= 0xA0);
        const int cells = printable ? glyph_cells(*ch) : 2;
        if (cells == 0) {
            continue; // an accent on the character before, which already has the cell
        }
        if (cells == 2) {
            *ch = '?'; // too wide for a cell, unreadable, or a code the terminal would act on
        }
        return true;
    }
    return false;
}

void stamp(const Screen *scr, const Rect area, const char *text, const int row, int col, const uint32_t *fg, const uint32_t *bg, const uint8_t *attributes)
{
    uint32_t ch;
    while (next_glyph(&text, &ch)) {
        Cell *cell = cell_at(scr, area, row, col++);
        if (cell == nullptr) {
            continue;
        }

        cell->ch = ch;
        cell->fg = *fg;
        cell->attr = *attributes;
        if (bg != nullptr) {
            cell->bg = *bg;
        }
    }
}

int text_cells(const char *text)
{
    int cells = 0;
    uint32_t ch;
    while (next_glyph(&text, &ch)) {
        cells++;
    }
    return cells;
}

void stamp_cut(const Screen *scr, const Rect area, const char *text, const int row, const int col, const int room, const uint32_t *fg, const uint8_t *attributes)
{
    if (room <= 0) {
        return;
    }
    if (text_cells(text) <= room) {
        stamp(scr, area, text, row, col, fg, nullptr, attributes);
        return;
    }

    const int end = col + room - 1;
    const Rect clipped = { .row = area.row, .col = area.col, .rows = area.rows, .cols = end < area.cols ? end : area.cols };
    stamp(scr, clipped, text, row, col, fg, nullptr, attributes);
    int last = end;
    while (last > col) { // close up to the last letter
        const Cell *cell = cell_at(scr, clipped, row, last - 1);
        if (cell == nullptr || cell->ch != BLK_EMPTY) {
            break;
        }
        last--;
    }
    stamp(scr, area, "…", row, last, fg, nullptr, attributes);
}

void stamp_centred(const Screen *scr, const Rect area, const char *text, const int row, const uint32_t *fg, const uint32_t *bg, const uint8_t *attributes)
{
    stamp(scr, area, text, row, (area.cols - text_cells(text)) / 2, fg, bg, attributes);
}

void stamp_art(const Screen *scr, const Rect area, const char *const *art, const int art_rows, const int row, const int col, const uint32_t left, const uint32_t right)
{
    for (int y = 0; y < art_rows; y++) {
        const int width = (int)strlen(art[y]) * ART_PIXEL_COLS;
        for (int x = 0; x < width; x++) {
            Cell *cell = cell_at(scr, area, row + y, col + x);
            if (cell == nullptr || art[y][x / ART_PIXEL_COLS] != '#') {
                continue;
            }

            const uint32_t colour = mix_colour(left, right, x, width - 1);
            *cell = (Cell){ .ch = BLK_FULL, .fg = colour, .bg = colour };
        }
    }
}

void stamp_pixel(const Screen *scr, const Rect area, const int pixel_row, const int col, const uint32_t colour)
{
    if (pixel_row < 0) {
        return; // -1 / 2 is 0, which would land in the first row
    }
    Cell *cell = cell_at(scr, area, pixel_row / 2, col);
    if (cell == nullptr) {
        return;
    }

    uint32_t top = cell->ch == BLK_UPPER_HALF ? cell->fg : cell->bg;
    uint32_t bottom = cell->bg;
    if (pixel_row % 2 == 0) {
        top = colour;
    } else {
        bottom = colour;
    }
    *cell = (Cell){ .ch = top == bottom ? BLK_FULL : BLK_UPPER_HALF, .fg = top, .bg = bottom };
}

void stamp_sprite(const Screen *scr, const Rect area, const char *const *art, const int art_rows, const int pixel_row, const int col, const uint32_t main, const uint32_t accent)
{
    for (int y = 0; y < art_rows; y++) {
        for (int x = 0; art[y][x] != '\0'; x++) {
            if (art[y][x] == '#' || art[y][x] == 'o') {
                stamp_pixel(scr, area, pixel_row + y, col + x, art[y][x] == '#' ? main : accent);
            }
        }
    }
}

void stamp_box(const Screen *scr, const Rect area, const uint32_t fg)
{
    const int last_row = area.rows - 1;
    const int last_col = area.cols - 1;
    if (last_row < 1 || last_col < 1) {
        return;
    }

    for (int row = 0; row <= last_row; row++) {
        for (int col = 0; col <= last_col; col++) {
            const bool on_row_edge = row == 0 || row == last_row;
            const bool on_col_edge = col == 0 || col == last_col;
            Cell *cell = cell_at(scr, area, row, col);
            if (cell == nullptr || (!on_row_edge && !on_col_edge)) {
                continue;
            }

            if (on_row_edge && on_col_edge) {
                if (row == 0) {
                    cell->ch = col == 0 ? BOX_TOP_LEFT : BOX_TOP_RIGHT;
                } else {
                    cell->ch = col == 0 ? BOX_BOTTOM_LEFT : BOX_BOTTOM_RIGHT;
                }
            } else {
                cell->ch = on_row_edge ? BOX_HORIZONTAL : BOX_VERTICAL;
            }
            cell->fg = fg;
        }
    }
}
