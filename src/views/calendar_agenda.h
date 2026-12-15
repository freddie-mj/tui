#ifndef CALENDAR_AGENDA_H
#define CALENDAR_AGENDA_H

#include "calendar_view.h"

// The calendar's list of days and events: what is in it, where it has scrolled to, and what is selected.
// An index here is always of an occurrence.

#define WORDS_BYTES 40

const CalendarEvent *agenda_event(const CalendarState *state, int occurrence);
const char *agenda_title(const CalendarEvent *event);
bool agenda_is_past(const CalendarState *state, int occurrence);
bool agenda_is_later_today(const CalendarState *state, int occurrence);

// The first occurrence on or after a day, or the count if there is none.
int agenda_first_from(const Calendar *calendar, Day day);
bool agenda_has_events(const Calendar *calendar, Day day);
// Returns the next event that hasn't started, with words for how far away it is, or -1 if it is over a week away.
int agenda_next(const CalendarState *state, char *words);

// Whether there is nothing to show until the first sync finishes.
bool agenda_is_loading(const CalendarState *state);
// Whether the selected event is in a calendar that can be changed.
bool agenda_can_edit(const CalendarState *state);

// Rebuilds the list and keeps the selection, or the open form, on screen.
void agenda_refresh(CalendarState *state);
// Puts a day's heading at the top, or the next one's if it isn't listed.
void agenda_show_from(CalendarState *state, Day day);

void agenda_select_day(CalendarState *state, Day day);
// Today, and whatever is on now or next.
void agenda_select_now(CalendarState *state);
// Returns false if there is nothing that way.
bool agenda_move(CalendarState *state, int step);
void agenda_move_months(CalendarState *state, int step);

// Closes the form, loads everything, then selects the event with this id in this calendar, or the same day
// if it has gone.
void agenda_reload(CalendarState *state, const char *in, const char *id);
// As above, with an occurrence from before loading, or -1 for none.
void agenda_reload_selecting(CalendarState *state, int occurrence);
void agenda_reload_keeping_selection(CalendarState *state);

#endif //CALENDAR_AGENDA_H
