#ifndef ROWS_H
#define ROWS_H

#include "text_field.h"
#include "theme.h"

// What every fullscreen list shares: where its rows go, and how selecting, editing and confirming look.
// LIST_CHOOSING asks whether to edit one occurrence of something or all of them.

typedef enum { LIST_BROWSING, LIST_ADDING, LIST_EDITING, LIST_CONFIRMING, LIST_CHOOSING } ListMode;
typedef enum { NO_ANSWER, ANSWER_YES, ANSWER_NO } Answer;

bool rows_has_form(ListMode mode);
const char *rows_escape_does(ListMode mode); // for View
// What a key means while confirming a delete.
Answer rows_answer(const Event *event);

// How many lines of a list fit on a screen.
int rows_visible(int screen_rows);
// Returns the line to put at the top so that first to last can be seen, moving as little as possible.
// If they don't all fit, first wins. The line above it is kept in sight, for a heading.
int rows_scroll(int top, int visible, int first, int last);

typedef struct {
    const Screen *scr;
    Rect area; // inside the panel's edges
    const Palette *colours;
    int left, width; // of the rows, within area
    int first, count;
} Rows;

Rows rows_layout(const Screen *scr, Rect area, const Palette *colours);

// Highlights a row. Do this before putting anything in it.
void rows_select(const Rows *rows, int row);
// Just the bar at the left, for rows being edited.
void rows_bar(const Rows *rows, int row);

// Columns count from the left of the rows. Text in a selected row is always bold and bright.
// Text with more cells than room is cut short with an ellipsis.
void rows_put(const Rows *rows, int row, int col, int room, const char *text, uint32_t colour, bool bold, bool selected);
// Ends at col rather than starting there.
void rows_put_right(const Rows *rows, int row, int col, const char *text, uint32_t colour, bool bold, bool selected);

// The active field is filled and has the cursor. Others are underlined.
void rows_field(const Rows *rows, int row, int col, int width, const TextField *field, const char *prompt, bool active);

// Asks whether to delete a row. title starts at col, after the row's icon or time.
void rows_confirm(const Rows *rows, int row, const char *lead, int col, const char *title);

void rows_above(const Rows *rows, const char *text);
void rows_below(const Rows *rows, const char *text);

typedef struct {
    const char *key; // or "" for a plain note
    const char *what;
} KeyHint;

// Returns the column where another would go.
int rows_keys(const Rows *rows, const KeyHint *hints, int count);

#endif //ROWS_H
