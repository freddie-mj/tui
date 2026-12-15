#include "quote_view.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rows.h"
#include "tui/paint.h"

#define PANEL_MARGIN 2
#define WIDEST 60 // longer lines are harder to read
#define MOST_LINES 16
#define LINE_BYTES (WIDEST * 4 + 1)
#define SPACES " \t\r\n"

typedef struct {
    char text[MOST_LINES][LINE_BYTES];
    int count;  // how many it needs, which may be more than were kept
    int widest; // in cells
} Lines;

// Breaks text into lines of up to width cells. If it needs more than most, the last one kept
// runs on past width, so that stamp_cut() shows there is more.
static void wrap(const char *text, const int width, const int most, Lines *lines)
{
    *lines = (Lines){0};
    int cells = 0;
    for (text += strspn(text, SPACES); *text != '\0'; text += strspn(text, SPACES)) {
        char word[LINE_BYTES];
        const int length = (int)strcspn(text, SPACES);
        snprintf(word, sizeof(word), "%.*s", length, text);
        text += length;

        const int word_cells = text_cells(word);
        const bool fits = lines->count > 0 && cells + 1 + word_cells <= width;
        if (!fits) {
            lines->count++;
            cells = word_cells;
        } else {
            cells += 1 + word_cells;
        }
        if (cells > lines->widest) {
            lines->widest = cells;
        }

        char *line = lines->text[(lines->count < most ? lines->count : most) - 1];
        const size_t used = strlen(line);
        snprintf(line + used, LINE_BYTES - used, "%s%s", used > 0 ? " " : "", word);
    }
}

// The author goes under the quote, and both start at the same column, with the whole block in the middle.
static void paint_quote(const Screen *scr, const Rect area, const int width, const Quote *quote, const Palette *colours)
{
    const uint8_t plain = 0, italic = ATTR_ITALIC;
    const int author_rows = quote->author[0] != '\0';
    int most = area.rows - author_rows;
    most = most < 1 ? 1 : most > MOST_LINES ? MOST_LINES : most;

    Lines lines;
    wrap(quote->text, width, most, &lines);
    const int shown = lines.count < most ? lines.count : most;
    const int gap = author_rows > 0 && shown < most; // the first thing to go when space is short

    // narrow it as far as it goes without another line, so the last one isn't left with a single word
    int block = width;
    if (lines.count <= most) {
        Lines tighter;
        while (block > 1 && (wrap(quote->text, block - 1, most, &tighter), tighter.count == lines.count && tighter.widest < block)) {
            lines = tighter;
            block--;
        }
    }

    const int author_cells = text_cells(quote->author);
    const int widest = author_cells > block ? author_cells : block;
    const int left = widest < area.cols ? (area.cols - widest) / 2 : 0;
    const int top = (area.rows - shown - gap - author_rows) / 2;
    for (int i = 0; i < shown; i++) {
        stamp_cut(scr, area, lines.text[i], top + i, left, block, &colours->text, &italic);
    }
    stamp_cut(scr, area, quote->author, top + shown + gap, left, area.cols - left, &colours->muted, &plain);
}

static void paint_missing(const Screen *scr, const Rect area, const Palette *colours)
{
    char path[PATH_MAX] = "", where[PATH_MAX + 1];
    quotes_path(path, sizeof(path));
    const char *home = getenv("HOME");
    const size_t home_length = home != nullptr ? strlen(home) : 0;
    const bool in_home = home_length > 0 && strncmp(path, home, home_length) == 0 && path[home_length] == '/';
    snprintf(where, sizeof(where), "%s%s", in_home ? "~" : "", in_home ? path + home_length : path);

    const uint8_t plain = 0;
    const int row = area.rows / 2 - 1;
    stamp_centred(scr, area, "No quotes found in", row, &colours->muted, nullptr, &plain);
    const int cells = text_cells(where);
    stamp_cut(scr, area, where, row + 1, cells < area.cols ? (area.cols - cells) / 2 : 0, area.cols, &colours->muted, &plain);
}

static void paint(const void *state, const Screen *scr, const Rect area, const Palette *colours)
{
    const Quotes *quotes = state;
    if (quotes->current == -1) {
        paint_missing(scr, area, colours);
        return;
    }
    const int room = area.cols - 2 * PANEL_MARGIN;
    paint_quote(scr, area, room < WIDEST ? room : WIDEST, &quotes->items[quotes->current], colours);
}

static void paint_full(const void *state, const Screen *scr, const Rect area, const Theme *theme, const Palette *colours)
{
    (void)theme;
    const Quotes *quotes = state;
    const Rows rows = rows_layout(scr, area, colours);
    const Rect middle = { .row = area.row + rows.first, .col = area.col, .rows = rows.count, .cols = area.cols };
    paint(state, scr, middle, colours);

    const KeyHint hints[] = { { "n", "new quote" }, { "u", "undo" } };
    rows_keys(&rows, hints, quotes->count < 2 ? 0 : quotes->past_count > 0 ? 2 : 1);
}

static bool handle(void *state, const Event *event)
{
    if (event->type != EVENT_CHAR || (event->ch != 'n' && event->ch != 'u')) {
        return false;
    }
    if (event->ch == 'n') {
        quotes_next(state);
    } else {
        quotes_undo(state);
    }
    return true;
}

View quote_view(Quotes *quotes)
{
    return (View){ .title = "Quote", .paint = paint, .paint_full = paint_full, .handle = handle, .state = quotes };
}
