#ifndef CALENDAR_VIEW_H
#define CALENDAR_VIEW_H

#include "calendar.h"
#include "calendar_sync.h"
#include "rows.h"
#include "text_field.h"
#include "view.h"

typedef enum { FIELD_TITLE, FIELD_DATE, FIELD_TIME, FIELD_PLACE, FIELD_COUNT } CalendarField;

typedef struct {
    enum { CALENDAR_HEADING, CALENDAR_GAP, CALENDAR_EVENT, CALENDAR_NOTHING, CALENDAR_NOW, CALENDAR_FORM } kind;
    Day day;
    int index; // of the occurrence for CALENDAR_EVENT, or a CalendarField for CALENDAR_FORM
} CalendarLine;

typedef struct {
    Calendar calendar;
    CalendarSync *sync;
    int syncs_seen; // how many had finished when the calendar was last loaded
    time_t time;
    struct tm now; // the same moment in local time
    Day today;

    ListMode mode;
    Day day;      // the selected one
    int selected; // index of an occurrence on that day, or -1 if it has none

    CalendarLine *lines; // the agenda as it is shown, rebuilt whenever something changes
    int line_count, line_space;
    int top;     // the first line on screen
    int visible; // how many lines fit

    TextField fields[FIELD_COUNT], original[FIELD_COUNT]; // as they are, and as the form opened
    CalendarField field; // the one being typed in
    bool whole_series; // the form is for every occurrence of the selected event
    bool warning; // asking before the time of them all changes
    bool unsaved; // the last change couldn't be written
} CalendarState;

void calendar_view_init(CalendarState *state, CalendarSync *sync);
void calendar_view_free(CalendarState *state);

// Call before painting, with the time and the height of the screen.
void calendar_view_update(CalendarState *state, time_t time, int screen_rows);

View calendar_view(CalendarState *state);

#endif //CALENDAR_VIEW_H
