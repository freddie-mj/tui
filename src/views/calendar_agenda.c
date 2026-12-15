#include "calendar_agenda.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hours.h"

#define NO_TITLE "(no title)"

// ---- Asking about events ----

const CalendarEvent *agenda_event(const CalendarState *state, const int occurrence)
{
    return &state->calendar.events[state->calendar.occurrences[occurrence].event];
}

const char *agenda_title(const CalendarEvent *event)
{
    return event->fields.title[0] != '\0' ? event->fields.title : NO_TITLE;
}

static int minute_now(const CalendarState *state)
{
    return state->now.tm_hour * 60 + state->now.tm_min;
}

bool agenda_is_past(const CalendarState *state, const int occurrence)
{
    const CalendarEvent *event = agenda_event(state, occurrence);
    const Occurrence *place = &state->calendar.occurrences[occurrence];
    return place->day < state->today || (!event->fields.all_day && event->fields.end <= state->time);
}

bool agenda_is_later_today(const CalendarState *state, const int occurrence)
{
    const Occurrence *place = &state->calendar.occurrences[occurrence];
    return place->day == state->today && place->timed && agenda_event(state, occurrence)->minute > minute_now(state);
}

int agenda_first_from(const Calendar *calendar, const Day day)
{
    int low = 0, high = calendar->count;
    while (low < high) {
        const int middle = (low + high) / 2;
        if (calendar->occurrences[middle].day < day) {
            low = middle + 1;
        } else {
            high = middle;
        }
    }
    return low;
}

bool agenda_has_events(const Calendar *calendar, const Day day)
{
    const int first = agenda_first_from(calendar, day);
    return first < calendar->count && calendar->occurrences[first].day == day;
}

bool agenda_is_loading(const CalendarState *state)
{
    return state->sync->state == CALENDAR_SYNCING && !state->calendar.fetched && state->calendar.count == 0;
}

bool agenda_can_edit(const CalendarState *state)
{
    return state->selected != -1 && agenda_event(state, state->selected)->editable;
}

int agenda_next(const CalendarState *state, char *words)
{
    for (int i = agenda_first_from(&state->calendar, state->today); i < state->calendar.count; i++) {
        const Occurrence *place = &state->calendar.occurrences[i];
        const CalendarEvent *event = agenda_event(state, i);
        const int days = place->day - state->today;
        if (days > 7) {
            break;
        }
        if (!place->timed || event->fields.start <= state->time) {
            continue;
        }
        const int64_t minutes = event->fields.start / 60 - state->time / 60; // as the clock shows it
        if (minutes < 24 * 60) {
            char length[HOURS_TEXT_BYTES];
            hours_format_length(minutes * 60, length);
            snprintf(words, WORDS_BYTES, "Next in %s", length);
        } else {
            snprintf(words, WORDS_BYTES, "Next in %d day%s", days, days == 1 ? "" : "s");
        }
        return i;
    }
    return -1;
}

// ---- The lines on screen ----

static void add_line(CalendarState *state, const int kind, const Day day, const int index)
{
    if (state->line_count < state->line_space) {
        state->lines[state->line_count++] = (CalendarLine){ .kind = kind, .day = day, .index = index };
    }
}

static void add_form(CalendarState *state)
{
    for (CalendarField field = 0; field < FIELD_COUNT; field++) {
        add_line(state, CALENDAR_FORM, state->day, field);
    }
}

static void add_heading(CalendarState *state, const Day day)
{
    if (state->line_count > 0) {
        add_line(state, CALENDAR_GAP, day, -1);
    }
    add_line(state, CALENDAR_HEADING, day, -1);
}

static void add_empty_day(CalendarState *state)
{
    add_heading(state, state->day);
    if (rows_has_form(state->mode)) {
        add_form(state);
    } else {
        add_line(state, CALENDAR_NOTHING, state->day, -1);
    }
}

static void build_lines(CalendarState *state)
{
    const Calendar *calendar = &state->calendar;
    state->line_count = 0;
    // each event can bring a gap and a heading with it, and then there are the form, an empty day and the time
    const int space = 3 * calendar->count + FIELD_COUNT + 4;
    if (space > state->line_space) {
        CalendarLine *lines = realloc(state->lines, space * sizeof(*lines));
        if (lines == nullptr) {
            return; // an empty list until there is memory again
        }
        state->lines = lines;
        state->line_space = space;
    }

    bool empty_day_due = state->selected == -1, now_due = true;
    Day day = NO_DAY;
    for (int i = 0; i < calendar->count; i++) {
        const Day next = calendar->occurrences[i].day;
        if (empty_day_due && next > state->day) {
            add_empty_day(state);
            empty_day_due = false;
        }
        if (next != day) {
            day = next;
            add_heading(state, day);
        }
        if (now_due && agenda_is_later_today(state, i)) {
            add_line(state, CALENDAR_NOW, day, -1);
            now_due = false;
        }
        if (i == state->selected && state->mode == LIST_EDITING) {
            add_form(state);
            continue;
        }
        add_line(state, CALENDAR_EVENT, day, i);
        if (i == state->selected && state->mode == LIST_ADDING) {
            add_form(state);
        }
    }
    if (empty_day_due) {
        add_empty_day(state);
    }
}

// The selected line, or the first or last line of the form if it is open.
static int current_line(const CalendarState *state, const bool last)
{
    int found = -1;
    for (int i = 0; i < state->line_count; i++) {
        const CalendarLine *line = &state->lines[i];
        const bool here = rows_has_form(state->mode) ? line->kind == CALENDAR_FORM
            : state->selected == -1 ? line->kind == CALENDAR_NOTHING
            : line->kind == CALENDAR_EVENT && line->index == state->selected;
        if (here) {
            found = i;
            if (!last) {
                break;
            }
        }
    }
    return found;
}

void agenda_refresh(CalendarState *state)
{
    build_lines(state);
    const int from = current_line(state, false);
    state->top = rows_scroll(state->top, state->visible, from, current_line(state, true));
    if (rows_has_form(state->mode)) {
        // in case the whole form doesn't fit
        const int typing = from + state->field;
        state->top = rows_scroll(state->top, state->visible, typing, typing);
    }
}

void agenda_show_from(CalendarState *state, const Day day)
{
    build_lines(state);
    state->top = 0;
    for (int i = 0; i < state->line_count; i++) {
        if (state->lines[i].kind == CALENDAR_HEADING && state->lines[i].day >= day) {
            state->top = i;
            break;
        }
    }
}

// ---- Selecting ----

void agenda_select_day(CalendarState *state, const Day day)
{
    const int first = agenda_first_from(&state->calendar, day);
    state->day = day;
    state->selected = agenda_has_events(&state->calendar, day) ? first : -1;
}

static void select_occurrence(CalendarState *state, const int occurrence)
{
    state->selected = occurrence;
    state->day = state->calendar.occurrences[occurrence].day;
}

void agenda_select_now(CalendarState *state)
{
    agenda_select_day(state, state->today);
    if (state->selected != -1) {
        int chosen = -1;
        for (int i = state->selected; i < state->calendar.count; i++) {
            const Occurrence *place = &state->calendar.occurrences[i];
            if (agenda_is_past(state, i)) {
                continue;
            }
            if (chosen == -1 || (place->day == state->today && place->timed)) {
                chosen = i; // something at a set time, if there is one, rather than what lasts all day
            }
            if (place->day != state->today || place->timed) {
                break;
            }
        }
        // once everything has been, the last thing today
        select_occurrence(state, chosen != -1 ? chosen : agenda_first_from(&state->calendar, state->today + 1) - 1);
    }
    agenda_show_from(state, state->today);
}

bool agenda_move(CalendarState *state, const int step)
{
    for (int i = current_line(state, false) + step; i >= 0 && i < state->line_count; i += step) {
        if (state->lines[i].kind == CALENDAR_EVENT) {
            select_occurrence(state, state->lines[i].index);
            return true;
        }
    }
    return false;
}

void agenda_move_months(CalendarState *state, const int step)
{
    agenda_select_day(state, day_add_months(state->day, step));
    agenda_show_from(state, state->day);
}

// ---- Loading ----

// Whether an id could be that of an occurrence in the same series. Their ids end in _ and a time, so they all change
// when the time of the series does.
static bool same_series(const CalendarEvent *event, const char *id)
{
    const char *one = strrchr(event->id, '_'), *two = strrchr(id, '_');
    return event->series[0] != '\0' && one != nullptr && two != nullptr
        && one - event->id == two - id && strncmp(event->id, id, two - id) == 0;
}

// Finds an event again after loading. If it is on several days, the one nearest to day.
static int find_event(const Calendar *calendar, const char *in, const char *id, const Day day)
{
    int found = -1, renamed = -1;
    for (int i = 0; i < calendar->count; i++) {
        const Occurrence *place = &calendar->occurrences[i];
        const CalendarEvent *event = &calendar->events[place->event];
        if (strcmp(event->id, id) == 0 && strcmp(event->calendar, in) == 0
            && (found == -1 || abs(place->day - day) < abs(calendar->occurrences[found].day - day))) {
            found = i;
        }
        if (place->day == day && strcmp(event->calendar, in) == 0 && same_series(event, id)) {
            renamed = i;
        }
    }
    return found != -1 ? found : renamed;
}

void agenda_reload(CalendarState *state, const char *in, const char *id)
{
    const int row = current_line(state, false) - state->top;
    const Day day = state->day;
    state->mode = LIST_BROWSING;
    calendar_load(&state->calendar);
    state->syncs_seen = state->sync->finished;
    const int found = id != nullptr ? find_event(&state->calendar, in, id, day) : -1;
    if (found != -1) {
        select_occurrence(state, found);
    } else {
        agenda_select_day(state, day);
    }
    build_lines(state);
    state->top = current_line(state, false) - row; // events may have come or gone above it
    agenda_refresh(state);
}

void agenda_reload_selecting(CalendarState *state, const int occurrence)
{
    // loading frees the event, so take copies
    char *in = occurrence != -1 ? strdup(agenda_event(state, occurrence)->calendar) : nullptr;
    char *id = in != nullptr ? strdup(agenda_event(state, occurrence)->id) : nullptr;
    agenda_reload(state, in, id);
    free(in);
    free(id);
}

void agenda_reload_keeping_selection(CalendarState *state)
{
    agenda_reload_selecting(state, state->selected);
}
