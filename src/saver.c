#include "saver.h"

#include <math.h>
#include <stdio.h>

#include "sky.h"
#include "tui/paint.h"
#include "visitors.h"

#define FAST_FRAME_MS 62 // while it fades or has a visitor
#define FRAME_MS 250 // it may run for hours, so it draws no more often than it needs to
#define CALM 0.35    // how fast the sky moves, next to the splash screen's
#define MOVE_MS (3 * 60 * 1000)
#define HIGHEST_NUDGE 2 // rows up from the middle

#define DIGIT_PIXEL_ROWS 8
#define DIGIT_COLS 6
#define COLON_COLS 2
#define GAP 2
#define CLOCK_COLS (4 * DIGIT_COLS + COLON_COLS + 4 * GAP)
#define CLOCK_ROWS (DIGIT_PIXEL_ROWS / 2)

// With strokes as wide as the logo's
static const char *const DIGITS[10][DIGIT_PIXEL_ROWS] = {
    { ".####.", "##..##", "##..##", "##..##", "##..##", "##..##", "##..##", ".####." },
    { "..##..", "####..", "..##..", "..##..", "..##..", "..##..", "..##..", "######" },
    { ".####.", "##..##", "....##", "...##.", "..##..", ".##...", "##....", "######" },
    { ".####.", "##..##", "....##", "..###.", "....##", "....##", "##..##", ".####." },
    { "...##.", "..###.", ".####.", "##.##.", "######", "...##.", "...##.", "...##." },
    { "######", "##....", "##....", "#####.", "....##", "....##", "##..##", ".####." },
    { ".####.", "##....", "##....", "#####.", "##..##", "##..##", "##..##", ".####." },
    { "######", "....##", "...##.", "...##.", "..##..", "..##..", "..##..", "..##.." },
    { ".####.", "##..##", "##..##", ".####.", "##..##", "##..##", "##..##", ".####." },
    { ".####.", "##..##", "##..##", "##..##", ".#####", "....##", "....##", ".####." },
};
static const char *const COLON[DIGIT_PIXEL_ROWS] = { "..", "..", "##", "..", "..", "##", "..", ".." };

typedef struct {
    int rows, cols;
} Nudge;

// Round the middle in no obvious order
static constexpr Nudge NUDGES[] = { { 0, 0 }, { -1, 5 }, { 1, -3 }, { -2, -6 }, { 0, 8 }, { 2, 3 }, { -1, -9 }, { 1, 6 }, { 2, -7 } };

static Nudge nudge_at(const Screen *scr, const int64_t elapsed_ms)
{
    const Nudge nudge = NUDGES[elapsed_ms / MOVE_MS % (int)(sizeof(NUDGES) / sizeof(NUDGES[0]))];
    const bool room = scr->rows >= CLOCK_ROWS + 8 && scr->cols >= CLOCK_COLS + 20;
    return room ? nudge : (Nudge){0};
}

static bool clock_fits(const Screen *scr)
{
    return scr->rows >= CLOCK_ROWS + 2 && scr->cols >= CLOCK_COLS;
}

Rect saver_clock_area(const Screen *scr, const int64_t elapsed_ms)
{
    const Nudge nudge = nudge_at(scr, elapsed_ms);
    const bool large = clock_fits(scr);
    const int rows = large ? CLOCK_ROWS : 1, cols = large ? CLOCK_COLS : 5;
    return (Rect){
        .row = (scr->rows - (large ? rows + 2 : rows)) / 2 + nudge.rows, // with the words under it
        .col = (scr->cols - cols) / 2 + nudge.cols, .rows = rows, .cols = cols,
    };
}

bool saver_shows_app(const SaverState *state)
{
    return state->elapsed_ms < SAVER_OUT_MS || state->leaving_ms >= SAVER_GONE_MS;
}

void saver_paint(const Screen *scr, const ThemeId theme, const Mode mode, const SaverState *state, const struct tm *now, const char *words)
{
    const Palette *colours = &theme_get(theme)->colours[mode];
    const int64_t elapsed_ms = state->elapsed_ms;
    if (state->leaving_ms >= SAVER_GONE_MS) {
        fade_screen(scr, colours->bg, (double)(state->leaving_ms - SAVER_GONE_MS) / (SAVER_LEAVE_MS - SAVER_GONE_MS));
        return;
    }
    if (elapsed_ms < SAVER_OUT_MS) {
        fade_screen(scr, colours->bg, 1 - (double)elapsed_ms / SAVER_OUT_MS);
        return;
    }

    const Sky sky = sky_at(scr, theme, mode, now->tm_hour + now->tm_min / 60.0, elapsed_ms / 1000.0 * CALM);
    sky_paint(&sky);
    Visit visit;
    if (visit_at(state->seed, elapsed_ms, &visit)) {
        visit_paint(&sky, theme, mode, &visit, (scr->rows - CLOCK_ROWS - 2) / 2 - HIGHEST_NUDGE);
    }
    const Rect clock = saver_clock_area(scr, elapsed_ms);
    const Nudge nudge = nudge_at(scr, elapsed_ms);
    if (clock_fits(scr)) {
        const char *const *const shapes[] = { DIGITS[now->tm_hour / 10], DIGITS[now->tm_hour % 10], COLON, DIGITS[now->tm_min / 10], DIGITS[now->tm_min % 10] };
        int col = clock.col;
        for (int i = 0; i < 5; i++) {
            sky_stamp(&sky, shapes[i], DIGIT_PIXEL_ROWS, clock.row * 2, col, 1);
            col += (shapes[i] == COLON ? COLON_COLS : DIGIT_COLS) + GAP;
        }
        sky_write(&sky, words, clock.row + CLOCK_ROWS + 1, nudge.cols, colours->text, 1);
    } else {
        char time[8];
        strftime(time, sizeof(time), "%H:%M", now);
        sky_write(&sky, time, clock.row, 0, colours->text, 1);
    }
    fade_screen(scr, colours->bg, (double)(elapsed_ms - SAVER_OUT_MS) / (SAVER_IN_MS - SAVER_OUT_MS));
    if (state->leaving_ms != SAVER_STAYING) {
        fade_screen(scr, colours->bg, 1 - (double)state->leaving_ms / SAVER_GONE_MS);
    }
}

int saver_timeout(const SaverState *state)
{
    Visit visit;
    const bool fading = state->elapsed_ms < SAVER_IN_MS || state->leaving_ms != SAVER_STAYING;
    const int frame = fading || visit_at(state->seed, state->elapsed_ms, &visit) ? FAST_FRAME_MS : FRAME_MS;
    return frame - (int)(state->elapsed_ms % frame);
}
