#ifndef CALENDAR_PANEL_H
#define CALENDAR_PANEL_H

#include "calendar_view.h"

// The calendar's panel on the dashboard, and the pieces that the fullscreen view draws the same way.

#define MONTH_COLS 20

void calendar_panel_paint(const void *data, const Screen *scr, Rect area, const Palette *colours);

// A month, with its name in the top left corner. chosen is highlighted, unless it is NO_DAY.
void calendar_paint_month(const CalendarState *state, const Screen *scr, Rect place, const Palette *colours, Day shown, Day chosen, bool mark_busy);
// When it starts, or that it lasts all day. out needs WORDS_BYTES.
void calendar_format_start(const CalendarState *state, int occurrence, char *out);

#endif //CALENDAR_PANEL_H
