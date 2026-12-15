#ifndef APP_H
#define APP_H

#include "calendar_sync.h"
#include "header.h"
#include "quotes.h"
#include "saver.h"
#include "settings.h"
#include "views/calendar_view.h"
#include "views/todo_view.h"
#include "views/view.h"

typedef enum {
    VIEW_TODO,
    VIEW_QUOTE,
    VIEW_CALENDAR,
    VIEW_COUNT,
} ViewId;

typedef struct {
    View views[VIEW_COUNT];
    ViewId focused;
    bool fullscreen;
    TodoState todo;
    Quotes quotes;
    CalendarSync calendar_sync;
    CalendarState calendar;
    Settings settings;
    Header header;
    bool pasting;

    int64_t used_ms; // when a key was last pressed, on the clock that app_update() is given
    bool used;       // one has been since the last update
    bool saver_due;  // start the screen saver at the next update
    bool saving;     // it is showing
    int64_t saver_start_ms, saver_leave_ms; // when it started, and when it began to fade back, or -1
    int64_t saver_event; // the start of an event that was already close when it started, or 0
    SaverState saver;
} App;

#define APP_IDLE_MS (5 * 60 * 1000) // without a key before the screen saver starts
#define APP_EVENT_SOON (5 * 60)     // the seconds before an event when it fades back to the app

// The views point into app, so don't copy it afterwards.
void app_init(App *app);
void app_free(App *app);
// Call before each app_paint. now_ms is a clock that never jumps, time is the time of day.
void app_update(App *app, const Screen *scr, int64_t now_ms, time_t time);
void app_paint(const App *app, const Screen *scr);

// How long to wait for input before painting again, but never more than limit.
int app_timeout(const App *app, int64_t now_ms, int limit);

// Returns false if the app should quit.
bool app_handle(App *app, const Event *event);
bool app_is_quit(const Event *event);

#endif //APP_H
