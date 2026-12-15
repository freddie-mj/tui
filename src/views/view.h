#ifndef VIEW_H
#define VIEW_H

#include "theme.h"
#include "tui/input.h"
#include "tui/screen.h"

// One panel of the dashboard. state is whatever the view needs to remember, or nullptr.
typedef struct {
    const char *title;
    void (*paint)(const void *state, const Screen *scr, Rect area, const Palette *colours);
    void *state;

    // The rest can be nullptr.
    void (*paint_full)(const void *state, const Screen *scr, Rect area, const Theme *theme, const Palette *colours); // or paint does both
    bool (*handle)(void *state, const Event *event); // fullscreen only, true if it used the event
    void (*enter)(void *state);                      // just before going fullscreen
    void (*leave)(void *state);                      // after going back to the dashboard
    void (*note)(const void *state, char *out, int space); // a few words for the top edge
    const char *(*escape_does)(const void *state);         // what Escape does now, or it says "back"
} View;

#endif //VIEW_H
