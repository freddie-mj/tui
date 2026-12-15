#include "calendar_view.h"

#include <stdio.h>
#include <time.h>

#include "tui/paint.h"

static void paint(const void *state, const Screen *scr, const Rect area, const Palette *colours)
{
    (void)state;
    const uint8_t attributes = 0;
    stamp_centred(scr, area, "Events will appear here", area.rows / 2, &colours->text, nullptr, &attributes);
}

static void note(const void *state, char *out, const int space)
{
    const CalendarSync *sync = state;
    switch (sync->state) {
        case CALENDAR_SYNCING:
            snprintf(out, space, "syncing");
            break;
        case CALENDAR_SYNCED:
        case CALENDAR_PARTLY:
            strftime(out, space, "synced %H:%M", localtime(&sync->synced));
            break;
        case CALENDAR_OFFLINE:
            snprintf(out, space, "offline");
            break;
        case CALENDAR_SIGN_IN:
            snprintf(out, space, "sign in needed");
            break;
        case CALENDAR_FAILED:
            snprintf(out, space, "couldn't sync");
            break;
    }
}

View calendar_view(CalendarSync *sync)
{
    return (View){ .title = "Calendar", .paint = paint, .note = note, .state = sync };
}
