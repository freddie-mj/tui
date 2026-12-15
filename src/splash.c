#include "splash.h"

#include <math.h>

#include "animals.h"
#include "sky.h"
#include "themes/themes.h"
#include "tui/paint.h"

#define FRAME_MS 62 // about 16 a second

typedef struct {
    int start, end;
} Span;

static constexpr Span SKY_IN = { 0, 600 }, LOGO_IN = { 500, 1300 };
static constexpr Span OWL_IN = { 1600, 2200 }, CAT_IN = { 2400, 3000 };
static constexpr Span OWL_BLINK = { 2850, 2990 }, CAT_BLINK = { 3500, 3640 };
static constexpr Span SCENE_OUT = { 3950, SPLASH_APP_MS }, APP_IN = { SPLASH_APP_MS, SPLASH_MS };

const char *const SPLASH_LOGO[SPLASH_LOGO_PIXEL_ROWS] = {
    "########...##....##...##",
    "########...##....##...##",
    "...##......##....##...##",
    "...##......##....##...##",
    "...##......##....##...##",
    "...##......##....##...##",
    "...##......########...##",
    "...##.......######....##",
};
#define LOGO_COLS 24
#define LOGO_ROWS (SPLASH_LOGO_PIXEL_ROWS / 2)
static const char TAGLINE[] = "a terminal-based dashboard";

#define OWL_SHOWS 5 // columns, which is one eye and its beak
#define CAT_SHOWS 4 // rows, which is its ears and eyes

// How far through a span it is, from 0 to 1.
static double progress(const int elapsed, const Span span)
{
    return fmin(1, fmax(0, (double)(elapsed - span.start) / (span.end - span.start)));
}

// Starts and stops gently.
static double ease(const double part)
{
    return part * part * (3 - 2 * part);
}

Rect splash_logo_area(const Screen *scr)
{
    const int rows = LOGO_ROWS + 2; // with the tagline under it
    return (Rect){ .row = (scr->rows - rows) / 2, .col = (scr->cols - LOGO_COLS) / 2, .rows = LOGO_ROWS, .cols = LOGO_COLS };
}

static void paint_title(const Sky *sky, const Palette *colours, const int elapsed)
{
    const double shown = ease(progress(elapsed, LOGO_IN));
    const Rect logo = splash_logo_area(sky->scr);
    if (shown > 0) {
        sky_stamp(sky, SPLASH_LOGO, SPLASH_LOGO_PIXEL_ROWS, logo.row * 2, logo.col, shown);
    }
    if (shown > 0 && logo.row >= 0) {
        sky_write(sky, TAGLINE, logo.row + LOGO_ROWS + 1, 0, colours->text, shown);
    }
}

// The owl leans in at the top left and the cat pops up at the bottom right. Both stay partly out of sight.
static void paint_animals(const Screen *scr, const ThemeId theme, const Mode mode, const int elapsed)
{
    if (scr->rows < 14 || scr->cols < 44) {
        return;
    }
    const int size = scr->rows >= 20 && scr->cols >= 70 ? 2 : 1; // twice as big matches the strokes of the logo
    stamp_owl(scr, mode, (AnimalPose){
        .pixel_row = scr->rows * 2 / 10, .col = (int)lround((ease(progress(elapsed, OWL_IN)) * OWL_SHOWS - ANIMAL_COLS) * size),
        .size = size, .blinking = elapsed >= OWL_BLINK.start && elapsed < OWL_BLINK.end,
    });
    stamp_cat(scr, theme, mode, (AnimalPose){
        .pixel_row = scr->rows * 2 - (int)lround(ease(progress(elapsed, CAT_IN)) * CAT_SHOWS * size), .col = scr->cols - (ANIMAL_COLS + 2) * size,
        .size = size, .blinking = elapsed >= CAT_BLINK.start && elapsed < CAT_BLINK.end,
    });
}

void splash_paint(const Screen *scr, const ThemeId theme, const Mode mode, const int elapsed_ms)
{
    const Palette *colours = &theme_get(theme)->colours[mode];
    if (elapsed_ms >= SPLASH_APP_MS) {
        fade_screen(scr, colours->bg, progress(elapsed_ms, APP_IN));
        return;
    }
    const Sky sky = sky_at(scr, theme, mode, SKY_DUSK, elapsed_ms / 1000.0);
    sky_paint(&sky);
    paint_title(&sky, colours, elapsed_ms);
    paint_animals(scr, theme, mode, elapsed_ms);
    fade_screen(scr, colours->bg, progress(elapsed_ms, SKY_IN) - progress(elapsed_ms, SCENE_OUT));
}

int splash_timeout(const int elapsed_ms)
{
    return FRAME_MS - elapsed_ms % FRAME_MS;
}
