#include "rows.h"

#include "tui/glyphs.h"
#include "tui/paint.h"

#define WIDEST 72 // keeps the right-hand column close to the titles
#define MARGIN 3
#define ROWS_AROUND 6 // screen rows that aren't part of the list: edges, markers, keys and a blank one
#define OVERHANG 2 // how far the highlight reaches past each end of a row

bool rows_has_form(const ListMode mode)
{
    return mode == LIST_ADDING || mode == LIST_EDITING;
}

const char *rows_escape_does(const ListMode mode)
{
    return mode == LIST_BROWSING ? "back" : mode == LIST_CONFIRMING ? "keep" : "cancel";
}

Answer rows_answer(const Event *event)
{
    if (event->type == EVENT_CHAR && event->ch == 'y') {
        return ANSWER_YES;
    }
    return event->type == EVENT_ESCAPE || (event->type == EVENT_CHAR && event->ch == 'n') ? ANSWER_NO : NO_ANSWER;
}

int rows_visible(const int screen_rows)
{
    return screen_rows > ROWS_AROUND ? screen_rows - ROWS_AROUND : 1;
}

int rows_scroll(int top, const int visible, const int first, const int last)
{
    if (last > top + visible - 1) {
        top = last - visible + 1;
    }
    if (first <= top) {
        top = first - 1;
    }
    return top > 0 ? top : 0;
}

static uint8_t attributes(const bool bold)
{
    return bold ? ATTR_BOLD : 0;
}

Rows rows_layout(const Screen *scr, const Rect area, const Palette *colours)
{
    const int width = area.cols - 2 * MARGIN < WIDEST ? area.cols - 2 * MARGIN : WIDEST;
    return (Rows){
        .scr = scr, .area = area, .colours = colours,
        .left = (area.cols - width) / 2, .width = width,
        .first = 1, .count = area.rows + 2 - ROWS_AROUND,
    };
}

static void fill_band(const Rows *rows, const int row, const uint32_t colour)
{
    const Rect band = {
        .row = rows->area.row + row, .col = rows->area.col + rows->left - OVERHANG,
        .rows = 1, .cols = rows->width + 2 * OVERHANG,
    };
    const uint8_t plain = 0;
    fill(rows->scr, band, BLK_EMPTY, &rows->colours->text, &colour, &plain);
}

void rows_bar(const Rows *rows, const int row)
{
    const uint8_t plain = 0;
    stamp(rows->scr, rows->area, "▌", row, rows->left - OVERHANG, &rows->colours->gold, nullptr, &plain);
}

void rows_select(const Rows *rows, const int row)
{
    fill_band(rows, row, rows->colours->select);
    rows_bar(rows, row);
}

static uint32_t selected_colour(const Palette *colours, const uint32_t colour)
{
    // the softer colours are too weak on the highlight, and pink needs a little help
    return colour == colours->rose ? mix_colour(colours->rose, colours->text, 35, 100) : colours->text;
}

void rows_put(const Rows *rows, const int row, const int col, const int room, const char *text, const uint32_t colour, const bool bold, const bool selected)
{
    const uint32_t fg = selected ? selected_colour(rows->colours, colour) : colour;
    const uint8_t attr = attributes(bold || selected);
    stamp_cut(rows->scr, rows->area, text, row, rows->left + col, room, &fg, &attr);
}

void rows_put_right(const Rows *rows, const int row, const int col, const char *text, const uint32_t colour, const bool bold, const bool selected)
{
    const int cells = text_cells(text);
    rows_put(rows, row, col - cells + 1, cells, text, colour, bold, selected);
}

void rows_field(const Rows *rows, const int row, const int col, const int width, const TextField *field, const char *prompt, const bool active)
{
    const Palette *colours = rows->colours;
    const bool empty = field->length == 0;
    const uint32_t fg = empty ? colours->muted : colours->text;
    const uint8_t attr = active ? 0 : ATTR_UNDERLINE;
    const Rect box = { .row = rows->area.row + row, .col = rows->area.col + rows->left + col, .rows = 1, .cols = width };
    for (int i = 0; i < width; i++) {
        stamp(rows->scr, box, " ", 0, i, &fg, active ? &colours->field : nullptr, &attr);
    }
    if (!active) {
        stamp(rows->scr, box, empty ? prompt : field->text, 0, 0, &fg, nullptr, &attr);
        return;
    }

    // slide long text sideways to keep the cursor in sight
    const int cursor = text_cells(field->text) - text_cells(field->text + field->cursor);
    const int slide = cursor >= width ? cursor - width + 1 : 0;
    stamp(rows->scr, box, empty ? prompt : field->text, 0, -slide, &fg, nullptr, &attr);
    Cell *cell = cell_at(rows->scr, box, 0, cursor - slide);
    if (cell != nullptr) {
        cell->fg = colours->bg;
        cell->bg = colours->gold;
    }
}

void rows_confirm(const Rows *rows, const int row, const char *lead, const int col, const char *title)
{
    const char *question = "Delete this?  y yes  n no";
    const uint32_t fg = rows->colours->bg;
    const int room = rows->width - col - text_cells(question) - 2;
    fill_band(rows, row, rows->colours->rose);
    rows_put(rows, row, 0, col, lead, fg, true, false);
    rows_put(rows, row, col, room, title, fg, true, false);
    rows_put_right(rows, row, rows->width - 1, question, fg, true, false);
}

void rows_above(const Rows *rows, const char *text)
{
    rows_put_right(rows, rows->first - 1, rows->width - 1, text, rows->colours->muted, false, false);
}

void rows_below(const Rows *rows, const char *text)
{
    rows_put_right(rows, rows->first + rows->count, rows->width - 1, text, rows->colours->muted, false, false);
}

int rows_keys(const Rows *rows, const KeyHint *hints, const int count)
{
    const int row = rows->area.rows - 2;
    int col = 0;
    for (int i = 0; i < count; i++) {
        const int key = text_cells(hints[i].key), what = text_cells(hints[i].what);
        if (key > 0) {
            rows_put(rows, row, col, key, hints[i].key, rows->colours->text, true, false);
            col += key + 1;
        }
        rows_put(rows, row, col, what, hints[i].what, rows->colours->muted, false, false);
        col += what + 3;
    }
    return col;
}
