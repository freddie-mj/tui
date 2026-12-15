#include "calendar_panel.h"

#include <stdio.h>
#include <string.h>

#include "calendar_agenda.h"
#include "calendar_form.h"
#include "hours.h"
#include "tui/glyphs.h"
#include "tui/paint.h"

#define PANEL_MONTH_COLS 26 // with the space around it
#define PANEL_TITLE 7
#define PANEL_THREE_COLS 90 // enough for the month, today and what is next
#define PANEL_TWO_COLS 56

void calendar_format_start(const CalendarState *state, const int occurrence, char *out)
{
    const CalendarEvent *event = agenda_event(state, occurrence);
    if (state->calendar.occurrences[occurrence].timed) {
        snprintf(out, WORDS_BYTES, "%02d:%02d", event->minute / 60, event->minute % 60);
    } else {
        snprintf(out, WORDS_BYTES, event->fields.all_day ? "all day" : "still on");
    }
}

void calendar_paint_month(const CalendarState *state, const Screen *scr, const Rect place, const Palette *colours, const Day shown, const Day chosen, const bool mark_busy)
{
    const Rect area = { .row = place.row, .col = place.col - 1, .rows = place.rows, .cols = place.cols + 2 }; // the highlight is wider
    const uint8_t plain = 0, bold = ATTR_BOLD;
    const struct tm month = day_to_tm(shown);
    char text[WORDS_BYTES];
    day_format_month(shown, text);
    stamp(scr, area, text, 0, 1, &colours->text, nullptr, &bold);
    stamp(scr, area, "Mo Tu We Th Fr Sa Su", 2, 1, &colours->muted, nullptr, &plain);

    const Day first = shown - month.tm_mday + 1;
    const Day start = first - (day_to_tm(first).tm_wday + 6) % 7; // weeks begin on a Monday
    for (Day day = start;; day++) {
        const int row = 3 + (day - start) / 7, col = (day - start) % 7 * 3 + 1;
        const struct tm date = day_to_tm(day);
        const bool outside = date.tm_mon != month.tm_mon;
        if (outside && day > shown && col == 1) {
            break;
        }
        if (day == chosen) {
            stamp(scr, area, "    ", row, col - 1, &colours->text, &colours->select, &plain);
        }
        snprintf(text, sizeof(text), "%2d", date.tm_mday);
        if (day == state->today) {
            stamp(scr, area, text, row, col, &colours->bg, &colours->gold, &bold);
            continue;
        }
        const uint32_t colour = day == chosen || (!outside && day >= state->today) ? colours->text : colours->muted;
        uint8_t attributes = day == chosen ? ATTR_BOLD : 0;
        if (mark_busy && agenda_has_events(&state->calendar, day)) {
            attributes |= ATTR_UNDERLINE;
        }
        const int space = text[0] == ' ';
        stamp(scr, area, text + space, row, col + space, &colour, nullptr, &attributes);
    }
}

void calendar_paint_mark(const CalendarState *state, const Screen *scr, const Rect area, const Palette *colours, const int row, const int col, const CalendarEvent *event)
{
    const Cell *cell = cell_at(scr, area, row, col);
    if (state->calendar.shown < 2 || event->colour == NO_COLOUR || cell == nullptr) {
        return;
    }
    const uint8_t plain = 0;
    const uint32_t colour = visible_colour(event->colour, colours->text, cell->bg);
    stamp(scr, area, "▌", row, col, &colour, nullptr, &plain);
}

static void paint_panel_event(const CalendarState *state, const Screen *scr, const Rect column, const Palette *colours, const int row, const int index)
{
    const uint8_t plain = 0;
    const CalendarEvent *event = agenda_event(state, index);
    const bool past = agenda_is_past(state, index);
    char start[WORDS_BYTES] = "", length[HOURS_TEXT_BYTES] = "";
    if (state->calendar.occurrences[index].timed) {
        calendar_format_start(state, index, start);
        calendar_format_length(&event->fields, length);
    } else {
        snprintf(length, sizeof(length), event->fields.all_day ? "all day" : "still on"); // too wide for the left
    }
    const int length_col = column.cols - text_cells(length);
    stamp(scr, column, start, row, 0, past ? &colours->muted : &colours->lilac, nullptr, &plain);
    calendar_paint_mark(state, scr, column, colours, row, PANEL_TITLE - 1, event);
    stamp_cut(scr, column, agenda_title(event), row, PANEL_TITLE, length_col - PANEL_TITLE - 1, past ? &colours->muted : &colours->text, &plain);
    stamp(scr, column, length, row, length_col, &colours->muted, nullptr, &plain);
}

// A name such as Today, then the date, without its month if that is this one.
static void paint_panel_heading(const CalendarState *state, const Screen *scr, const Rect column, const Palette *colours, const int row, const Day day)
{
    const uint8_t plain = 0, bold = ATTR_BOLD;
    char date[DAY_TEXT_BYTES];
    day_format(day, state->today, date);
    if (day_to_tm(day).tm_mon == state->now.tm_mon && strrchr(date, ' ') != nullptr) {
        *strrchr(date, ' ') = '\0';
    }
    if (day == state->today) {
        stamp(scr, column, "Today", row, 0, &colours->gold, nullptr, &bold);
        stamp(scr, column, date, row, 6, &colours->muted, nullptr, &plain);
    } else if (day == state->today + 1) {
        stamp(scr, column, "Tomorrow", row, 0, &colours->text, nullptr, &bold);
        stamp(scr, column, date, row, 9, &colours->muted, nullptr, &plain);
    } else {
        stamp(scr, column, date, row, 0, &colours->text, nullptr, &bold);
    }
}

static void paint_panel_today(const CalendarState *state, const Screen *scr, const Rect column, const Palette *colours)
{
    const uint8_t plain = 0, bold = ATTR_BOLD;
    const Calendar *calendar = &state->calendar;
    const int first = agenda_first_from(calendar, state->today), end = agenda_first_from(calendar, state->today + 1);
    int upcoming = first;
    while (upcoming < end && !agenda_is_later_today(state, upcoming)) {
        upcoming++;
    }
    const bool show_now = upcoming < end;
    paint_panel_heading(state, scr, column, colours, 0, state->today);

    // if it doesn't all fit, what has already been is the first to go
    const int room = column.rows - 2, needed = end - first + show_now;
    int to_skip = needed > room ? needed - room : 0;
    int row = 2;
    for (int i = first; i < end; i++) {
        if (to_skip > 0 && agenda_is_past(state, i)) {
            to_skip--;
            continue;
        }
        if (i == upcoming) {
            char time[WORDS_BYTES];
            strftime(time, sizeof(time), "%H:%M", &state->now);
            stamp(scr, column, time, row, 0, &colours->rose, nullptr, &bold);
            for (int col = PANEL_TITLE; col < column.cols; col++) {
                stamp(scr, column, "─", row, col, &colours->rose, nullptr, &plain);
            }
            row++;
        }
        if (row == column.rows - 1 && i < end - 1) {
            char more[WORDS_BYTES];
            snprintf(more, sizeof(more), "%d more", end - i);
            stamp(scr, column, more, row, PANEL_TITLE, &colours->muted, nullptr, &plain);
            return;
        }
        paint_panel_event(state, scr, column, colours, row++, i);
    }
    if (first == end) {
        stamp(scr, column, "Nothing today", row++, 0, &colours->muted, nullptr, &plain);
    }
    char words[WORDS_BYTES];
    if (agenda_next(state, words) != -1) {
        stamp(scr, column, words, row + 1, 0, &colours->muted, nullptr, &plain);
    }
}

static void paint_panel_next(const CalendarState *state, const Screen *scr, const Rect column, const Palette *colours)
{
    const uint8_t plain = 0;
    const Calendar *calendar = &state->calendar;
    const int first = agenda_first_from(calendar, state->today + 1);
    Day day = NO_DAY;
    int row = 0;
    if (first == calendar->count) {
        stamp(scr, column, "Nothing coming up", 0, 0, &colours->muted, nullptr, &plain);
    }
    for (int i = first; i < calendar->count && row < column.rows; i++) {
        if (calendar->occurrences[i].day != day) {
            day = calendar->occurrences[i].day;
            row += row > 0;
            if (row + 1 >= column.rows) {
                break; // no room for anything under the heading
            }
            paint_panel_heading(state, scr, column, colours, row++, day);
        }
        paint_panel_event(state, scr, column, colours, row++, i);
    }
}

void calendar_panel_paint(const void *data, const Screen *scr, const Rect area, const Palette *colours)
{
    const CalendarState *state = data;
    const uint8_t plain = 0;
    if (agenda_is_loading(state)) {
        stamp_centred(scr, area, "Getting your events from Google.", area.rows / 2, &colours->muted, nullptr, &plain);
        return;
    }

    const bool with_month = area.cols >= PANEL_THREE_COLS, with_next = area.cols >= PANEL_TWO_COLS;
    const int left = with_month ? PANEL_MONTH_COLS : 0;
    const int width = with_next ? (area.cols - left) / 2 : area.cols;
    const Rect today = { .row = area.row, .col = area.col + left, .rows = area.rows, .cols = width };
    if (colours->panel != colours->raised) {
        // the other tone to the panel's own, whichever that is
        const Cell *cell = cell_at(scr, area, 0, 0);
        const bool raised = cell != nullptr && cell->bg == colours->raised;
        fill(scr, today, BLK_EMPTY, &colours->text, raised ? &colours->panel : &colours->raised, &plain);
    } else {
        for (int row = 1; row < area.rows - 1; row++) {
            if (with_month) {
                stamp(scr, area, "│", row, left - 1, &colours->line, nullptr, &plain);
            }
            if (with_next) {
                stamp(scr, area, "│", row, left + width, &colours->line, nullptr, &plain);
            }
        }
    }

    if (with_month) {
        const Rect month = { .row = area.row + 1, .col = area.col + 2, .rows = area.rows - 1, .cols = MONTH_COLS };
        calendar_paint_month(state, scr, month, colours, state->today, NO_DAY, false);
    }
    const Rect column = { .row = area.row + 1, .col = today.col + 2, .rows = area.rows - 2, .cols = width - 4 };
    paint_panel_today(state, scr, column, colours);
    if (with_next) {
        const Rect next = { .row = column.row, .col = column.col + width + 1, .rows = column.rows, .cols = width - 4 };
        paint_panel_next(state, scr, next, colours);
    }
}
