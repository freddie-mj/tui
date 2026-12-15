#ifndef SAVER_H
#define SAVER_H

#include "theme.h"

// The screen saver: the splash screen's sky, slowed down, with a clock in it and visitors now and then.

#define SAVER_OUT_MS 500  // the app fades out for this long first, so paint it and then this on top
#define SAVER_IN_MS 1500  // by when the sky and the clock have faded in
#define SAVER_WORDS_BYTES 40

#define SAVER_STAYING (-1)
#define SAVER_GONE_MS 1000  // the time it takes to fade out again
#define SAVER_LEAVE_MS 1500 // by when the app has faded back in

typedef struct {
    int64_t elapsed_ms; // since it started
    int64_t leaving_ms; // since it began to fade back to the app, or SAVER_STAYING
    int seed;           // decides who visits and when
} SaverState;

// Whether to paint the app first, for saver_paint() to fade.
bool saver_shows_app(const SaverState *state);
// now is the local time. words go under the clock, or may be empty.
void saver_paint(const Screen *scr, ThemeId theme, Mode mode, const SaverState *state, const struct tm *now, const char *words);
// How long until the next frame.
int saver_timeout(const SaverState *state);

// Where the clock is, in cells. It moves a little now and then, so it doesn't mark the screen.
Rect saver_clock_area(const Screen *scr, int64_t elapsed_ms);

#endif //SAVER_H
