#ifndef APP_H
#define APP_H

#include "calendar_sync.h"
#include "header.h"
#include "quotes.h"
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
} App;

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
