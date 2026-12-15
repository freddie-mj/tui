#include "todo_view.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rows.h"
#include "tui/paint.h"

#define DONE_DAYS 7 // how long ticked items stay in sight
#define TITLE_COL 3
#define DATE_COLS 10
#define DUE_COLS 12
#define WORDS_BYTES 24

enum { OVERDUE, TODAY, UPCOMING, NO_DATE, DONE, HIDDEN, GROUP_COUNT = HIDDEN };

static const char *const GROUP_NAMES[GROUP_COUNT] = { "Overdue", "Today", "Upcoming", "No date", "Done" };

// ---- Working out what to show ----

static int group_of(const TodoItem *item, const Day today)
{
    const bool done = item->done != NO_DAY;
    if (done != item->held) {
        return today - item->last_done < DONE_DAYS ? DONE : HIDDEN;
    }
    if (item->due == NO_DAY) {
        return NO_DATE;
    }
    return item->due < today ? OVERDUE : item->due == today ? TODAY : UPCOMING;
}

typedef struct {
    int group;
    Day order;
    int item;
} Place;

static int compare_places(const void *a, const void *b)
{
    const Place *one = a, *two = b;
    if (one->group != two->group) {
        return one->group < two->group ? -1 : 1;
    }
    if (one->order != two->order) {
        return one->order < two->order ? -1 : 1;
    }
    return one->item < two->item ? -1 : 1; // the order they were added
}

static void add_line(TodoState *state, const int kind, const int group, const int item)
{
    state->lines[state->line_count++] = (TodoLine){ .kind = kind, .group = group, .item = item };
}

static int line_of(const TodoState *state, const int item)
{
    for (int i = 0; i < state->line_count; i++) {
        if (state->lines[i].kind == TODO_LINE_ITEM && state->lines[i].item == item) {
            return i;
        }
    }
    return -1;
}

static void build_lines(TodoState *state)
{
    const int count = state->list.count;
    state->line_count = 0;
    Place *places = malloc((count + 1) * sizeof(*places));
    // each item can bring a gap and a heading with it, and the form takes one more
    TodoLine *lines = realloc(state->lines, (3 * count + 1) * sizeof(*lines));
    if (lines != nullptr) {
        state->lines = lines;
    }
    if (places == nullptr || lines == nullptr) {
        free(places);
        return; // an empty list until there is memory again
    }

    for (int i = 0; i < count; i++) {
        const TodoItem *item = &state->list.items[i];
        const int group = group_of(item, state->today);
        const Day order = group == DONE ? -item->last_done : group == NO_DATE ? 0 : item->due;
        places[i] = (Place){ .group = group, .order = order, .item = i };
    }
    qsort(places, count, sizeof(*places), compare_places);

    int group = -1;
    for (int i = 0; i < count && places[i].group != HIDDEN; i++) {
        if (places[i].group != group) {
            if (group != -1) {
                add_line(state, TODO_LINE_GAP, group, -1);
            }
            group = places[i].group;
            add_line(state, TODO_LINE_HEADING, group, -1);
        }
        const bool here = places[i].item == state->selected;
        if (here && state->mode == LIST_EDITING) {
            add_line(state, TODO_LINE_FORM, group, -1);
            continue;
        }
        add_line(state, TODO_LINE_ITEM, group, places[i].item);
        if (here && state->mode == LIST_ADDING) {
            add_line(state, TODO_LINE_FORM, group, -1);
        }
    }
    if (state->line_count == 0 && state->mode == LIST_ADDING) {
        add_line(state, TODO_LINE_FORM, NO_DATE, -1);
    }
    free(places);
}

static int current_line(const TodoState *state)
{
    for (int i = 0; i < state->line_count; i++) {
        if (state->lines[i].kind == TODO_LINE_FORM) {
            return i;
        }
    }
    return line_of(state, state->selected);
}

static void refresh(TodoState *state)
{
    build_lines(state);
    if (state->mode == LIST_BROWSING && line_of(state, state->selected) == -1) {
        state->selected = state->line_count > 1 ? state->lines[1].item : -1; // line 0 is a heading
    }
    const int line = current_line(state);
    const int furthest = state->line_count > state->visible ? state->line_count - state->visible : 0;
    const int top = rows_scroll(state->top, state->visible, line, line);
    state->top = top < furthest ? top : furthest;
}

void todo_view_init(TodoState *state)
{
    *state = (TodoState){ .selected = -1, .visible = 1 };
    todo_load(&state->list);
}

void todo_view_free(TodoState *state)
{
    todo_free(&state->list);
    free(state->lines);
    *state = (TodoState){ .selected = -1 };
}

void todo_view_update(TodoState *state, const Day today, const int screen_rows)
{
    state->today = today;
    state->visible = rows_visible(screen_rows);
    refresh(state);
}

// ---- Keys ----

static void move(TodoState *state, const int step)
{
    for (int i = line_of(state, state->selected) + step; i >= 0 && i < state->line_count; i += step) {
        if (state->lines[i].kind == TODO_LINE_ITEM) {
            state->selected = state->lines[i].item;
            return;
        }
    }
}

static void tick(TodoState *state)
{
    TodoItem *item = &state->list.items[state->selected];
    if (item->done == NO_DAY) {
        item->done = item->last_done = state->today;
    } else {
        item->done = NO_DAY;
    }
    item->held = !item->held;
    todo_save(&state->list);
}

static void open_form(TodoState *state, const ListMode mode)
{
    char due[DAY_TEXT_BYTES] = "";
    const TodoItem *item = mode == LIST_EDITING ? &state->list.items[state->selected] : nullptr;
    if (item != nullptr && item->due != NO_DAY) {
        day_format_typed(item->due, state->today, due);
    }
    text_field_set(&state->title, item != nullptr ? item->title : "");
    text_field_set(&state->due, due);
    state->on_due = false;
    state->mode = mode;
}

static void save_form(TodoState *state)
{
    Day due;
    if (text_field_is_blank(&state->title) || !day_parse(state->due.text, state->today, &due)) {
        return;
    }

    char title[TEXT_FIELD_BYTES];
    text_field_trim(&state->title, title);

    if (state->mode == LIST_ADDING) {
        const int added = todo_add(&state->list, title, due);
        if (added == -1) {
            return;
        }
        state->selected = added;
    } else {
        TodoItem *item = &state->list.items[state->selected];
        if (!todo_rename(item, title)) {
            return;
        }
        item->due = due;
    }
    state->mode = LIST_BROWSING;
    todo_save(&state->list);
}

static void delete_selected(TodoState *state)
{
    const int removed = state->selected;
    move(state, 1);
    if (state->selected == removed) {
        move(state, -1);
    }
    const int next = state->selected == removed ? -1 : state->selected;
    todo_remove(&state->list, removed);
    state->selected = next > removed ? next - 1 : next;
    state->mode = LIST_BROWSING;
    todo_save(&state->list);
}

static bool browse(TodoState *state, const Event *event)
{
    if (event->type == EVENT_CHAR && event->ch == 'a') {
        open_form(state, LIST_ADDING);
        return true;
    }
    if (state->selected == -1) {
        return false;
    }

    switch (event->type) {
        case EVENT_UP:
            move(state, -1);
            return true;
        case EVENT_DOWN:
            move(state, 1);
            return true;
        case EVENT_ENTER:
            open_form(state, LIST_EDITING);
            return true;
        case EVENT_CHAR:
            break;
        default:
            return false;
    }
    switch (event->ch) {
        case ' ':
            tick(state);
            return true;
        case 'e':
            open_form(state, LIST_EDITING);
            return true;
        case 'd':
            state->mode = LIST_CONFIRMING;
            return true;
        default:
            return false;
    }
}

static void type(TodoState *state, const Event *event)
{
    switch (event->type) {
        case EVENT_ESCAPE:
            state->mode = LIST_BROWSING;
            break;
        case EVENT_ENTER:
            save_form(state);
            break;
        case EVENT_TAB:
        case EVENT_SHIFT_TAB:
            state->on_due = !state->on_due;
            break;
        default:
            text_field_handle(state->on_due ? &state->due : &state->title, event);
            break;
    }
}

static bool handle(void *data, const Event *event)
{
    TodoState *state = data;
    bool used = true;
    switch (state->mode) {
        case LIST_BROWSING:
            used = browse(state, event);
            break;
        case LIST_ADDING:
        case LIST_EDITING:
            type(state, event);
            break;
        case LIST_CONFIRMING:
            if (rows_answer(event) == ANSWER_YES) {
                delete_selected(state);
            } else if (rows_answer(event) == ANSWER_NO) {
                state->mode = LIST_BROWSING;
            }
            break;
        case LIST_CHOOSING: // nothing here repeats
            break;
    }
    if (used) {
        refresh(state); // the next event may come before the next paint
    }
    return used;
}

static void leave(void *data)
{
    TodoState *state = data;
    for (int i = 0; i < state->list.count; i++) {
        state->list.items[i].held = false;
    }
    refresh(state);
}

// ---- Painting ----

static int count_open(const TodoList *list)
{
    int open = 0;
    for (int i = 0; i < list->count; i++) {
        open += list->items[i].done == NO_DAY;
    }
    return open;
}

static void note(const void *data, char *out, const int space)
{
    const TodoState *state = data;
    if (state->list.file == TODO_FILE_UNREADABLE) {
        snprintf(out, space, "can't read your list, so not saving");
    } else if (state->list.file == TODO_FILE_UNSAVED) {
        snprintf(out, space, "%d open, not saved", count_open(&state->list));
    } else if (state->line_count > 0) {
        snprintf(out, space, "%d open", count_open(&state->list));
    }
}

static const char *escape_does(const void *data)
{
    const TodoState *state = data;
    return rows_escape_does(state->mode);
}

static void days_late(const int days, char *out)
{
    snprintf(out, WORDS_BYTES, "%d day%s late", days, days == 1 ? "" : "s");
}

static const char *icon_of(const TodoItem *item, const Day today)
{
    if (item->done != NO_DAY) {
        return "✓";
    }
    return item->due != NO_DAY && item->due < today ? "!" : "○";
}

static uint32_t icon_colour(const TodoItem *item, const Day today, const Palette *colours)
{
    if (item->done != NO_DAY) {
        return colours->sage;
    }
    return item->due != NO_DAY && item->due < today ? colours->rose : colours->muted;
}

static bool is_late(const TodoItem *item, const Day today)
{
    return item->done == NO_DAY && item->due != NO_DAY && item->due < today;
}

// One short word for the date, where there is one.
static void format_when(const TodoItem *item, const Day today, char *out)
{
    out[0] = '\0';
    if (item->done != NO_DAY) {
        snprintf(out, WORDS_BYTES, "done");
    } else if (item->due == NO_DAY) {
        return;
    } else if (item->due < today) {
        days_late(today - item->due, out);
    } else if (item->due == today) {
        snprintf(out, WORDS_BYTES, "today");
    } else if (item->due - today < 7) {
        day_format_weekday(item->due, out);
    } else {
        day_format_short(item->due, today, out);
    }
}

static void paint_panel_item(const Screen *scr, const Rect area, const Palette *colours, const int row, const TodoItem *item, const Day today)
{
    const bool done = item->done != NO_DAY, late = is_late(item, today);
    char when[WORDS_BYTES];
    format_when(item, today, when);
    const uint32_t icon = icon_colour(item, today, colours);
    const uint32_t when_colour = late ? colours->rose : item->due == today && !done ? colours->text : colours->muted;
    const uint8_t plain = 0, icon_attributes = late ? ATTR_BOLD : 0;
    const int when_col = area.cols - 2 - text_cells(when);
    stamp(scr, area, icon_of(item, today), row, 2, &icon, nullptr, &icon_attributes);
    stamp_cut(scr, area, item->title, row, 5, when_col - 7, done ? &colours->muted : &colours->text, &plain);
    stamp(scr, area, when, row, when_col, &when_colour, nullptr, &plain);
}

// The dashboard's few rows, without headings.
static void paint(const void *data, const Screen *scr, const Rect area, const Palette *colours)
{
    const TodoState *state = data;
    const uint8_t plain = 0;
    if (state->line_count == 0) {
        stamp_centred(scr, area, "Nothing to do.", area.rows / 2, &colours->muted, nullptr, &plain);
        return;
    }

    const int last = area.rows - 2;
    int row = 1, open_shown = 0;
    for (int i = 0; i < state->line_count && row <= last; i++) {
        if (state->lines[i].kind == TODO_LINE_ITEM) {
            const TodoItem *item = &state->list.items[state->lines[i].item];
            paint_panel_item(scr, area, colours, row++, item, state->today);
            open_shown += item->done == NO_DAY;
        }
    }

    const int more = count_open(&state->list) - open_shown;
    if (more > 0) {
        char text[WORDS_BYTES];
        snprintf(text, sizeof(text), "%d more", more);
        stamp(scr, area, text, area.rows - 1, 5, &colours->muted, nullptr, &plain);
    }
}

static void paint_item(const Rows *rows, const TodoState *state, const int row, const int index)
{
    const Palette *colours = rows->colours;
    const TodoItem *item = &state->list.items[index];
    const bool selected = index == state->selected && state->mode == LIST_BROWSING;
    const char *icon = icon_of(item, state->today);
    if (index == state->selected && state->mode == LIST_CONFIRMING) {
        rows_confirm(rows, row, icon, TITLE_COL, item->title);
        return;
    }
    if (selected) {
        rows_select(rows, row);
    }

    const bool done = item->done != NO_DAY;
    const bool late = is_late(item, state->today);
    const Day shown = done ? item->done : item->due;
    char date[DAY_TEXT_BYTES] = "", away[WORDS_BYTES] = "";
    if (shown != NO_DAY) {
        day_format(shown, state->today, date);
    }
    if (late) {
        days_late(state->today - item->due, away);
    } else if (!done && item->due != NO_DAY && item->due > state->today) {
        const int days = item->due - state->today;
        snprintf(away, sizeof(away), days == 1 ? "tomorrow" : "in %d days", days);
    }

    const uint32_t date_colour = late ? colours->rose : colours->muted;
    const int away_end = rows->width - DATE_COLS - 3;
    const int longest = text_cells(away) > 11 ? text_cells(away) : 11;
    rows_put(rows, row, 0, 1, icon, icon_colour(item, state->today, colours), late, selected);
    rows_put(rows, row, TITLE_COL, away_end - longest - TITLE_COL, item->title, done ? colours->muted : colours->text, false, selected);
    rows_put_right(rows, row, away_end, away, date_colour, false, selected);
    rows_put_right(rows, row, rows->width - 1, date, date_colour, false, selected);
}

static void paint_form(const Rows *rows, const TodoState *state, const int row)
{
    const Palette *colours = rows->colours;
    const int date_col = rows->width - DATE_COLS;
    const int due_col = date_col - 2 - DUE_COLS;
    rows_bar(rows, row);
    rows_put(rows, row, 0, 1, "○", colours->muted, false, false);
    rows_field(rows, row, TITLE_COL, due_col - 2 - TITLE_COL, &state->title, "What needs doing?", !state->on_due);
    rows_field(rows, row, due_col, DUE_COLS, &state->due, "due date", state->on_due);

    Day due;
    char date[DAY_TEXT_BYTES] = "";
    const bool readable = day_parse(state->due.text, state->today, &due);
    if (readable && due != NO_DAY) {
        day_format(due, state->today, date);
    }
    rows_put_right(rows, row, rows->width - 1, readable ? date : "not a date", readable ? colours->text : colours->rose, !readable, false);
}

static void paint_keys(const Rows *rows, const TodoState *state)
{
    static const KeyHint BROWSE[] = { { "↑↓", "move" }, { "Space", "tick" }, { "a", "add" }, { "e", "edit" }, { "d", "delete" } };
    static const KeyHint TYPE[] = { { "Tab", "next field" }, { "Enter", "save" }, { "", "Due can be fri, 18 dec or +3" } };
    static const KeyHint CONFIRM[] = { { "y", "delete" }, { "n", "keep" } };
    switch (state->mode) {
        case LIST_BROWSING:
            if (state->line_count == 0) {
                rows_keys(rows, &BROWSE[2], 1);
            } else {
                rows_keys(rows, BROWSE, 5);
            }
            break;
        case LIST_ADDING:
        case LIST_EDITING:
            rows_keys(rows, TYPE, state->on_due ? 3 : 2);
            break;
        case LIST_CONFIRMING:
            rows_keys(rows, CONFIRM, 2);
            break;
        case LIST_CHOOSING:
            break;
    }
}

static void paint_empty(const Screen *scr, const Rect area, const Theme *theme, const Palette *colours)
{
    const uint8_t plain = 0, bold = ATTR_BOLD;
    const int row = (area.rows + 2) / 2 - 5, middle = (area.cols + 2) / 2 - 1;
    const Picture *picture = &theme->resting;
    stamp_sprite(scr, area, picture->art, picture->rows, 2 * row, middle - (int)strlen(picture->art[0]) / 2, colours->resting, colours->resting);
    stamp(scr, area, "Nothing to do.", row + 4, middle - 7, &colours->text, nullptr, &bold);
    stamp(scr, area, "Press   to add something.", row + 5, middle - 13, &colours->muted, nullptr, &plain);
    stamp(scr, area, "a", row + 5, middle - 7, &colours->text, nullptr, &bold);
}

// When the list has scrolled, the top row names the group instead of showing the item it covers.
static void paint_line(const Rows *rows, const TodoState *state, const int row, const TodoLine line, const bool covered)
{
    const Palette *colours = rows->colours;
    if (line.kind == TODO_LINE_HEADING || covered) {
        const uint32_t colour = line.group == OVERDUE ? colours->rose : line.group == TODAY ? colours->gold : colours->text;
        rows_put(rows, row, 0, rows->width, GROUP_NAMES[line.group], colour, true, false);
    } else if (line.kind == TODO_LINE_ITEM) {
        paint_item(rows, state, row, line.item);
    } else if (line.kind == TODO_LINE_FORM) {
        paint_form(rows, state, row);
    }
}

static void paint_full(const void *data, const Screen *scr, const Rect area, const Theme *theme, const Palette *colours)
{
    const TodoState *state = data;
    const Rows rows = rows_layout(scr, area, colours);
    paint_keys(&rows, state);
    if (state->line_count == 0) {
        paint_empty(scr, area, theme, colours);
        return;
    }

    int above = 0, below = 0;
    for (int i = 0; i < state->line_count; i++) {
        const TodoLine line = state->lines[i];
        const int row = i - state->top;
        const bool is_item = line.kind == TODO_LINE_ITEM;
        if (row < 0) {
            above += is_item;
        } else if (row >= rows.count) {
            below += is_item;
        } else {
            const bool covered = state->top > 0 && row == 0 && is_item;
            above += covered;
            paint_line(&rows, state, rows.first + row, line, covered);
        }
    }

    char text[WORDS_BYTES];
    if (above > 0) {
        snprintf(text, sizeof(text), "↑ %d more", above);
        rows_above(&rows, text);
    }
    if (below > 0) {
        snprintf(text, sizeof(text), "↓ %d more", below);
        rows_below(&rows, text);
    }
}

View todo_view(TodoState *state)
{
    return (View){
        .title = "To-do", .paint = paint, .paint_full = paint_full, .handle = handle, .leave = leave,
        .note = note, .escape_does = escape_does, .state = state,
    };
}
