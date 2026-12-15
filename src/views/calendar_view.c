#include "calendar_view.h"

#include <stdio.h>
#include <stdlib.h>

#include "calendar_agenda.h"
#include "calendar_form.h"
#include "calendar_panel.h"
#include "hours.h"
#include "tui/paint.h"

#define MARK_COL 8 // the colour of the calendar it is in
#define TITLE_CELLS 30
#define PLACE_FROM_END 26
#define PLACE_CELLS 17

#define WIDE_COLS 98   // inside the edges, from which there is room for the month as well
#define WIDE_MONTH 3
#define WIDE_AGENDA 27
#define WIDE_AGENDA_COLS 68

void calendar_view_init(CalendarState *state, CalendarSync *sync)
{
    *state = (CalendarState){ .sync = sync, .selected = -1, .visible = 1, .day = NO_DAY };
    calendar_load(&state->calendar);
}

void calendar_view_free(CalendarState *state)
{
    calendar_free(&state->calendar);
    free(state->lines);
    *state = (CalendarState){ .selected = -1 };
}

void calendar_view_update(CalendarState *state, const time_t time, const int screen_rows)
{
    const struct tm before = state->now;
    const bool first = state->time == 0;
    const int visible = rows_visible(screen_rows);
    state->time = time;
    localtime_r(&time, &state->now);
    state->today = day_from_tm(&state->now);
    if (first) {
        agenda_select_now(state);
    }

    // an open form or question keeps the calendar as it was until it is closed
    if (state->syncs_seen != state->sync->finished && state->mode == LIST_BROWSING) {
        const bool first_events = !state->calendar.fetched;
        agenda_reload_keeping_selection(state);
        if (first_events && state->calendar.fetched) {
            agenda_select_now(state);
        }
    }
    if (first || visible != state->visible || before.tm_min != state->now.tm_min || before.tm_yday != state->now.tm_yday) {
        state->visible = visible;
        agenda_refresh(state);
    }
}

// ---- Keys ----

static void delete_selected(CalendarState *state)
{
    const int removed = state->selected;
    const CalendarEvent *event = agenda_event(state, removed);
    state->unsaved = !calendar_delete(event);
    if (state->unsaved) {
        state->mode = LIST_BROWSING;
        return;
    }

    // the next event, or the one before, but not another day of the same one
    int next = -1;
    for (int step = 1; step >= -1 && next == -1; step -= 2) {
        for (int i = removed + step; i >= 0 && i < state->calendar.count; i += step) {
            if (agenda_event(state, i) != event) {
                next = i;
                state->day = state->calendar.occurrences[i].day;
                break;
            }
        }
    }
    agenda_reload_selecting(state, next);
    calendar_sync_again(state->sync);
}

static void edit_selected(CalendarState *state)
{
    if (!agenda_can_edit(state)) {
        return;
    }
    if (agenda_event(state, state->selected)->series[0] != '\0') {
        state->mode = LIST_CHOOSING;
    } else {
        calendar_form_open(state, LIST_EDITING, false);
    }
}

static void choose(CalendarState *state, const Event *event)
{
    if (event->type == EVENT_ESCAPE) {
        state->mode = LIST_BROWSING;
    } else if (event->type == EVENT_CHAR && (event->ch == 'o' || event->ch == 'a')) {
        calendar_form_open(state, LIST_EDITING, event->ch == 'a');
    }
}

static bool browse(CalendarState *state, const Event *event)
{
    switch (event->type) {
        case EVENT_UP:
            agenda_move(state, -1);
            return true;
        case EVENT_DOWN:
            agenda_move(state, 1);
            return true;
        case EVENT_LEFT:
            agenda_select_day(state, day_clamp(state->day - 1));
            return true;
        case EVENT_RIGHT:
            agenda_select_day(state, day_clamp(state->day + 1));
            return true;
        case EVENT_PAGE_UP:
            agenda_move_months(state, -1);
            return true;
        case EVENT_PAGE_DOWN:
            agenda_move_months(state, 1);
            return true;
        case EVENT_ENTER:
            edit_selected(state);
            return true;
        case EVENT_CHAR:
            break;
        default:
            return false;
    }
    switch (event->ch) {
        case 'g':
            agenda_select_now(state);
            return true;
        case 'a':
            calendar_form_open(state, LIST_ADDING, false);
            return true;
        case 'e':
            edit_selected(state);
            return true;
        case 'd':
            if (agenda_can_edit(state)) {
                state->mode = LIST_CONFIRMING;
            }
            return true;
        default:
            return false;
    }
}

static bool handle(void *data, const Event *event)
{
    CalendarState *state = data;
    bool used = true;
    switch (state->mode) {
        case LIST_BROWSING:
            if (agenda_is_loading(state)) {
                return false; // nothing to move around in yet
            }
            used = browse(state, event);
            break;
        case LIST_ADDING:
        case LIST_EDITING:
            calendar_form_handle(state, event);
            break;
        case LIST_CONFIRMING:
            if (rows_answer(event) == ANSWER_YES) {
                delete_selected(state);
            } else if (rows_answer(event) == ANSWER_NO) {
                state->mode = LIST_BROWSING;
            }
            break;
        case LIST_CHOOSING:
            choose(state, event);
            break;
    }
    if (used) {
        agenda_refresh(state); // the next event may come before the next paint
    }
    return used;
}

static void enter(void *data)
{
    CalendarState *state = data;
    agenda_select_now(state);
    agenda_refresh(state);
}

// ---- Painting ----

static void note(const void *data, char *out, const int space)
{
    const CalendarState *state = data;
    char words[WORDS_BYTES] = "";
    if (state->unsaved) {
        snprintf(out, space, "couldn't save that");
        return;
    }
    if (state->calendar.store == CALENDAR_STORE_UNREADABLE) {
        snprintf(out, space, "can't read your calendar");
        return;
    }
    switch (state->sync->state) {
        case CALENDAR_SYNCING:
            snprintf(out, space, "syncing");
            return;
        case CALENDAR_SYNCED:
            strftime(words, sizeof(words), "synced %H:%M", localtime(&state->sync->synced));
            break;
        case CALENDAR_PARTLY:
            strftime(words, sizeof(words), "partly synced %H:%M", localtime(&state->sync->synced));
            break;
        case CALENDAR_OFFLINE:
            snprintf(words, sizeof(words), "offline");
            break;
        case CALENDAR_SIGN_IN:
            snprintf(words, sizeof(words), "sign in needed");
            break;
        case CALENDAR_FAILED:
            snprintf(words, sizeof(words), "couldn't sync");
            break;
    }
    if (state->calendar.waiting > 0) {
        snprintf(out, space, "%s, * %d waiting to sync", words, state->calendar.waiting);
    } else {
        snprintf(out, space, "%s", words);
    }
}

static const char *escape_does(const void *data)
{
    const CalendarState *state = data;
    return state->warning ? "go back" : rows_escape_does(state->mode);
}

static void paint_heading(const Rows *rows, const CalendarState *state, const int row, const Day day)
{
    char date[DAY_TEXT_BYTES];
    day_format(day, state->today, date);
    const char *name = day == state->today ? "Today" : day == state->today + 1 ? "Tomorrow" : nullptr;
    if (name == nullptr) {
        rows_put(rows, row, 0, rows->width, date, rows->colours->text, true, false);
        return;
    }
    rows_put(rows, row, 0, rows->width, name, day == state->today ? rows->colours->gold : rows->colours->text, true, false);
    rows_put(rows, row, text_cells(name) + 1, rows->width, date, rows->colours->muted, false, false);
}

static void paint_now(const Rows *rows, const CalendarState *state, const int row)
{
    char time[WORDS_BYTES];
    strftime(time, sizeof(time), "%H:%M", &state->now);
    rows_put(rows, row, 0, DETAIL_COL, time, rows->colours->rose, true, false);
    for (int col = DETAIL_COL; col < rows->width; col++) {
        rows_put(rows, row, col, 1, "─", rows->colours->rose, false, false);
    }
}

static void paint_event(const Rows *rows, const CalendarState *state, const int row, const int index)
{
    const Palette *colours = rows->colours;
    const CalendarEvent *event = agenda_event(state, index);
    const bool here = index == state->selected;
    char start[WORDS_BYTES], length[HOURS_TEXT_BYTES];
    calendar_format_start(state, index, start);
    if (here && state->mode == LIST_CONFIRMING) {
        rows_confirm(rows, row, start, DETAIL_COL, agenda_title(event));
        return;
    }
    const bool selected = here && (state->mode == LIST_BROWSING || state->mode == LIST_CHOOSING);
    if (selected) {
        rows_select(rows, row);
    }

    const bool past = agenda_is_past(state, index);
    const int title_cells = text_cells(agenda_title(event));
    rows_put(rows, row, 0, DETAIL_COL - 1, start, past ? colours->muted : colours->lilac, false, selected);
    calendar_paint_mark(state, rows->scr, rows->area, colours, row, rows->left + MARK_COL, event);
    rows_put(rows, row, DETAIL_COL, TITLE_CELLS, agenda_title(event), past ? colours->muted : colours->text, false, selected);
    if (event->waiting) {
        rows_put(rows, row, DETAIL_COL + (title_cells < TITLE_CELLS ? title_cells : TITLE_CELLS) + 1, 1, "*", colours->gold, true, selected);
    }
    calendar_format_length(&event->fields, length);
    rows_put(rows, row, rows->width - PLACE_FROM_END, PLACE_CELLS, event->fields.place, colours->muted, false, selected);
    rows_put_right(rows, row, rows->width - 1, length, colours->muted, false, selected);
}

static void paint_keys(const Rows *rows, const CalendarState *state)
{
    static const KeyHint BROWSE[] = { { "↑↓", "move" }, { "←→", "day" }, { "g", "today" }, { "a", "add" }, { "e", "edit" }, { "d", "delete" } };
    static const KeyHint TYPE[] = { { "Tab", "next field" }, { "Enter", "save" }, { "", "14:00, 14-15:30, or blank" } };
    static const KeyHint TYPE_ALL[] = { { "Tab", "next field" }, { "Enter", "save" }, { "", "14:00 or 14-15:30" } };
    static const KeyHint CHOOSE[] = { { "o", "just this one" }, { "a", "all of them" }, { "", "this event repeats" } };
    static const KeyHint WARN[] = { { "y", "change all" }, { "n", "go back" } };
    static const KeyHint CONFIRM[] = { { "y", "delete, here and in Google" }, { "n", "keep" } };
    static const KeyHint CONFIRM_ONE[] = { { "y", "delete just this one, here and in Google" }, { "n", "keep" } };
    switch (state->mode) {
        case LIST_BROWSING:
            if (state->selected == -1 || agenda_can_edit(state)) {
                rows_keys(rows, BROWSE, 6);
            } else {
                char words[WORDS_BYTES + 256];
                snprintf(words, sizeof(words), "view only, from %s", agenda_event(state, state->selected)->calendar_name);
                const int col = rows_keys(rows, BROWSE, 4);
                rows_put(rows, rows->area.rows - 2, col, rows->width - col, words, rows->colours->muted, false, false);
            }
            break;
        case LIST_ADDING:
        case LIST_EDITING:
            if (state->warning) {
                const int col = rows_keys(rows, WARN, 2);
                rows_put(rows, rows->area.rows - 2, col, rows->width - col, "Moved or deleted ones will be put back", rows->colours->rose, false, false);
            } else {
                rows_keys(rows, state->whole_series ? TYPE_ALL : TYPE, state->field == FIELD_TIME ? 3 : 2);
            }
            break;
        case LIST_CONFIRMING:
            rows_keys(rows, agenda_event(state, state->selected)->series[0] != '\0' ? CONFIRM_ONE : CONFIRM, 2);
            break;
        case LIST_CHOOSING:
            rows_keys(rows, CHOOSE, 3);
            break;
    }
}

static void paint_loading(const Rows *rows)
{
    static constexpr struct { int row, cells; } BARS[] = { { 0, 16 }, { 2, 34 }, { 3, 26 }, { 4, 40 }, { 6, 16 }, { 8, 30 }, { 9, 38 } };
    const uint8_t plain = 0;
    for (size_t i = 0; i < sizeof(BARS) / sizeof(BARS[0]); i++) {
        for (int x = 0; x < BARS[i].cells; x++) {
            stamp(rows->scr, rows->area, " ", rows->first + BARS[i].row, rows->left + x, &rows->colours->text, &rows->colours->field, &plain);
        }
    }
    rows_put(rows, rows->first + 12, 0, rows->width, "Getting your events from Google.", rows->colours->text, true, false);
    rows_put(rows, rows->first + 13, 0, rows->width, "After this, saved events show straight away.", rows->colours->muted, false, false);
}

static void paint_agenda(const Rows *rows, const CalendarState *state)
{
    int end = state->top + rows->count < state->line_count ? state->top + rows->count : state->line_count;
    const bool more = end < state->line_count;
    while (more && end > state->top && (state->lines[end - 1].kind == CALENDAR_HEADING || state->lines[end - 1].kind == CALENDAR_GAP)) {
        end--; // a heading with nothing under it says nothing
    }

    for (int i = state->top; i < end; i++) {
        const CalendarLine line = state->lines[i];
        const int row = rows->first + i - state->top;
        // when the list has scrolled, the top row names the day instead of showing what is there
        const bool covered = state->top > 0 && i == state->top && line.kind != CALENDAR_GAP;
        if (line.kind == CALENDAR_HEADING || covered) {
            paint_heading(rows, state, row, line.day);
        } else if (line.kind == CALENDAR_NOW) {
            paint_now(rows, state, row);
        } else if (line.kind == CALENDAR_EVENT) {
            paint_event(rows, state, row, line.index);
        } else if (line.kind == CALENDAR_FORM) {
            calendar_form_paint(rows, state, row, line.index);
        } else if (line.kind == CALENDAR_NOTHING) {
            rows_select(rows, row);
            rows_put(rows, row, DETAIL_COL, rows->width, "Nothing planned", rows->colours->text, false, true);
        }
    }
    if (state->top > 0) {
        rows_above(rows, "↑ earlier");
    }
    if (more) {
        rows_below(rows, "↓ later");
    }
}

static void paint_full(const void *data, const Screen *scr, const Rect area, const Theme *theme, const Palette *colours)
{
    (void)theme;
    const CalendarState *state = data;
    const bool loading = agenda_is_loading(state) && state->mode == LIST_BROWSING;
    Rows rows = rows_layout(scr, area, colours);
    if (area.cols >= WIDE_COLS) {
        const int margin = (area.cols - WIDE_COLS) / 2;
        rows.left = margin + WIDE_AGENDA;
        rows.width = WIDE_AGENDA_COLS;

        const Rect side = { .row = area.row + 1, .col = area.col + margin + WIDE_MONTH, .rows = area.rows - 1, .cols = MONTH_COLS };
        calendar_paint_month(state, scr, side, colours, state->day, loading ? NO_DAY : state->day, true);
        char words[WORDS_BYTES];
        const int next = agenda_next(state, words);
        if (next != -1) {
            const uint8_t plain = 0;
            stamp_cut(scr, side, words, 10, 0, MONTH_COLS, &colours->muted, &plain);
            stamp_cut(scr, side, agenda_title(agenda_event(state, next)), 11, 0, MONTH_COLS, &colours->text, &plain);
        }
    }
    if (loading) {
        paint_loading(&rows);
        return;
    }
    paint_agenda(&rows, state);
    paint_keys(&rows, state);
}

View calendar_view(CalendarState *state)
{
    return (View){
        .title = "Calendar", .paint = calendar_panel_paint, .paint_full = paint_full, .handle = handle, .enter = enter,
        .note = note, .escape_does = escape_does, .state = state,
    };
}
