#ifndef CALENDAR_FORM_H
#define CALENDAR_FORM_H

#include "calendar_view.h"
#include "rows.h"

// The form for adding and editing events.

#define DETAIL_COL 9 // titles and form fields both start here

// Adds under the selected event, or edits it. With whole_series, edits every occurrence of it.
void calendar_form_open(CalendarState *state, ListMode mode, bool whole_series);
void calendar_form_handle(CalendarState *state, const Event *event);
void calendar_form_paint(const Rows *rows, const CalendarState *state, int row, CalendarField field);

// Such as 1h 30m, or 2 days. Empty for a single day. out needs HOURS_TEXT_BYTES.
void calendar_format_length(const EventFields *fields, char *out);

#endif //CALENDAR_FORM_H
