#include "calendar_form.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "calendar_agenda.h"
#include "hours.h"

#define TEXT_CELLS 43
#define SHORT_CELLS 12

static void format_time(const CalendarEvent *event, char *out)
{
    if (event->fields.all_day) {
        out[0] = '\0';
        return;
    }
    snprintf(out, WORDS_BYTES, "%02d:%02d-%02d:%02d", event->minute / 60, event->minute % 60, event->end_minute / 60, event->end_minute % 60);
}

void calendar_form_open(CalendarState *state, const ListMode mode)
{
    char date[DAY_TEXT_BYTES] = "today", time[WORDS_BYTES] = "";
    const char *title = "", *place = "";
    Day day = state->day;
    if (mode == LIST_EDITING) {
        const CalendarEvent *event = agenda_event(state, state->selected);
        title = event->fields.title;
        place = event->fields.place;
        day = event->first;
        format_time(event, time);
    }
    if (day != state->today) {
        day_format_typed(day, state->today, date);
    }
    text_field_set(&state->fields[FIELD_TITLE], title);
    text_field_set(&state->fields[FIELD_DATE], date);
    text_field_set(&state->fields[FIELD_TIME], time);
    text_field_set(&state->fields[FIELD_PLACE], place);
    memcpy(state->original, state->fields, sizeof(state->original));
    state->field = FIELD_TITLE;
    state->mode = mode;
}

static bool is_unchanged(const CalendarState *state, const CalendarField field)
{
    return state->mode == LIST_EDITING && strcmp(state->fields[field].text, state->original[field].text) == 0;
}

static bool read_date(const CalendarState *state, Day *day)
{
    if (is_unchanged(state, FIELD_DATE)) {
        *day = agenda_event(state, state->selected)->first;
        return true;
    }
    return day_parse(state->fields[FIELD_DATE].text, state->today, day) && *day != NO_DAY;
}

static int64_t local_seconds(const Day day, const int minute)
{
    struct tm date = day_to_tm(day);
    date.tm_min = minute; // mktime sorts out anything past the end of an hour or a day
    date.tm_isdst = -1;
    return mktime(&date);
}

// Works out when the event is from the date and time fields. Returns false if the time can't be read.
static bool read_times(const CalendarState *state, const Day day, EventFields *out)
{
    if (is_unchanged(state, FIELD_TIME)) {
        // only the date can have changed, so move both ends by as many days and keep the length
        const CalendarEvent *event = agenda_event(state, state->selected);
        const int moved = day - event->first;
        out->all_day = event->fields.all_day;
        out->start = event->fields.start;
        out->end = event->fields.end;
        if (moved != 0 && out->all_day) {
            out->start += moved;
            out->end += moved;
        } else if (moved != 0) {
            out->start = local_seconds(day, event->minute);
            out->end = local_seconds(event->last + moved, event->end_minute);
        }
        return true;
    }

    int start, end;
    if (text_field_is_blank(&state->fields[FIELD_TIME])) {
        *out = (EventFields){ .all_day = true, .start = day, .end = (int64_t)day + 1 };
        return true;
    }
    if (!hours_parse(state->fields[FIELD_TIME].text, &start, &end)) {
        return false;
    }
    *out = (EventFields){ .start = local_seconds(day, start), .end = local_seconds(day, end) };
    return true;
}

void calendar_format_length(const EventFields *fields, char *out)
{
    if (!fields->all_day) {
        hours_format_length(fields->end - fields->start, out);
        return;
    }
    const int days = (int)(fields->end - fields->start);
    out[0] = '\0';
    if (days > 1) {
        snprintf(out, HOURS_TEXT_BYTES, "%d days", days);
    }
}

// What to save for a piece of text: the original if it wasn't touched, in case it was too long for the field.
static const char *text_to_save(const CalendarState *state, const CalendarField field, const char *original, char *trimmed)
{
    if (is_unchanged(state, field)) {
        return original;
    }
    text_field_trim(&state->fields[field], trimmed);
    return trimmed;
}

static void save_form(CalendarState *state)
{
    Day day;
    EventFields fields;
    const bool editing = state->mode == LIST_EDITING;
    if (text_field_is_blank(&state->fields[FIELD_TITLE]) || !read_date(state, &day) || !read_times(state, day, &fields)) {
        return;
    }
    bool changed = !editing;
    for (CalendarField field = 0; field < FIELD_COUNT; field++) {
        changed = changed || !is_unchanged(state, field);
    }
    if (!changed) {
        state->mode = LIST_BROWSING;
        return;
    }

    const CalendarEvent *event = editing ? agenda_event(state, state->selected) : nullptr;
    char title[TEXT_FIELD_BYTES], place[TEXT_FIELD_BYTES];
    fields.title = text_to_save(state, FIELD_TITLE, editing ? event->fields.title : "", title);
    fields.place = text_to_save(state, FIELD_PLACE, editing ? event->fields.place : "", place);

    char id[1100]; // Google's ids have at most 1024 characters
    state->unsaved = !(editing ? calendar_change(event, &fields, id, sizeof(id)) : calendar_add(&fields, id));
    if (state->unsaved) {
        return; // the form stays open, so nothing typed is lost
    }
    state->day = day;
    char *in = strdup(editing ? event->calendar : CALENDAR_MAIN);
    agenda_reload(state, in, in != nullptr ? id : nullptr);
    free(in);
    calendar_sync_again(state->sync);
}

void calendar_form_handle(CalendarState *state, const Event *event)
{
    switch (event->type) {
        case EVENT_ESCAPE:
            state->mode = LIST_BROWSING;
            state->unsaved = false;
            break;
        case EVENT_ENTER:
            save_form(state);
            break;
        case EVENT_TAB:
        case EVENT_DOWN:
            state->field = (state->field + 1) % FIELD_COUNT;
            break;
        case EVENT_SHIFT_TAB:
        case EVENT_UP:
            state->field = (state->field + FIELD_COUNT - 1) % FIELD_COUNT;
            break;
        default:
            text_field_handle(&state->fields[state->field], event);
            break;
    }
}

void calendar_form_paint(const Rows *rows, const CalendarState *state, const int row, const CalendarField field)
{
    static const struct { const char *label, *prompt; int cells; } FORM[FIELD_COUNT] = {
        [FIELD_TITLE] = { "Title", "What's happening?", TEXT_CELLS },
        [FIELD_DATE]  = { "Date", "date", SHORT_CELLS },
        [FIELD_TIME]  = { "Time", "all day", SHORT_CELLS },
        [FIELD_PLACE] = { "Place", "optional", TEXT_CELLS },
    };
    const Palette *colours = rows->colours;
    const bool active = field == state->field;
    rows_bar(rows, row);
    rows_put(rows, row, 0, DETAIL_COL - 1, FORM[field].label, active ? colours->text : colours->muted, active, false);
    rows_field(rows, row, DETAIL_COL, FORM[field].cells, &state->fields[field], FORM[field].prompt, active);
    if (field != FIELD_DATE && field != FIELD_TIME) {
        return;
    }

    // beside the field, what it was read as
    Day day;
    EventFields times;
    char read[HOURS_TEXT_BYTES] = "";
    const bool date_ok = read_date(state, &day);
    const bool ok = field == FIELD_DATE ? date_ok : read_times(state, date_ok ? day : state->today, &times);
    if (ok && field == FIELD_DATE) {
        day_format(day, state->today, read);
    } else if (ok) {
        calendar_format_length(&times, read);
    }
    const char *problem = field == FIELD_DATE ? "not a date" : "not a time";
    rows_put(rows, row, DETAIL_COL + SHORT_CELLS + 2, rows->width, ok ? read : problem, ok ? colours->text : colours->rose, !ok, false);
}
