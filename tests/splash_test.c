// Draws every moment of the splash screen in every look, on screens of many sizes, and checks that the logo
// and the line under it can be read. The sanitizers catch anything drawn out of bounds.

#include <stdio.h>
#include <string.h>

#include "splash.h"
#include "tui/glyphs.h"
#include "tui/paint.h"

#define STEP_MS 10
#define SHOWN_FROM_MS 1300 // the logo has faded in
#define SHOWN_TO_MS 3950   // and nothing has started to fade out
#define STILL_MS 300       // the longest that nothing may move
#define UNTOUCHED 0x123456

static int failures = 0;

static void expect(const bool ok, const Screen *scr, const int theme, const int mode, const int ms, const char *what)
{
    if (!ok) {
        printf("FAIL %s, theme %d, mode %d, %d by %d, at %d ms\n", what, theme, mode, scr->cols, scr->rows, ms);
        failures++;
    }
}

static bool is_letter(const int pixel_row, const int col)
{
    return col >= 0 && col < (int)strlen(SPLASH_LOGO[pixel_row]) && SPLASH_LOGO[pixel_row][col] == '#';
}

static uint32_t pixel_at(const Screen *scr, const int pixel_row, const int col)
{
    const Cell *cell = &CELL(scr->back, scr, col, pixel_row / 2);
    return cell->ch == BLK_FULL || (cell->ch == BLK_UPPER_HALF && pixel_row % 2 == 0) ? cell->fg : cell->bg;
}

// Whether each letter stands out from the sky on either side of it.
static bool logo_is_clear(const Screen *scr)
{
    const Rect logo = splash_logo_area(scr);
    for (int y = 0; y < SPLASH_LOGO_PIXEL_ROWS; y++) {
        for (int x = -1; x < logo.cols; x++) {
            const int row = logo.row * 2 + y, col = logo.col + x;
            if (is_letter(y, x) != is_letter(y, x + 1) && colour_contrast(pixel_at(scr, row, col), pixel_at(scr, row, col + 1)) < 4.5) {
                return false;
            }
        }
    }
    return true;
}

static uint32_t checksum(const Screen *scr)
{
    uint32_t sum = 0;
    for (int i = 0; i < scr->rows * scr->cols; i++) {
        const Cell *cell = &scr->back[i];
        sum = sum * 31 + (cell->ch ^ cell->fg * 7 ^ cell->bg * 13);
    }
    return sum;
}

static int find_text(const Screen *scr, const int row, const char *text)
{
    for (int col = 0; col + (int)strlen(text) <= scr->cols; col++) {
        size_t same = 0;
        while (text[same] != '\0' && CELL(scr->back, scr, col + same, row).ch == (uint32_t)text[same]) {
            same++;
        }
        if (text[same] == '\0') {
            return col;
        }
    }
    return -1;
}

static void check(const Screen *scr, const ThemeId theme, const Mode mode)
{
    const uint32_t untouched = UNTOUCHED;
    const uint8_t plain = 0;
    uint32_t before = 0;
    int moved = 0;
    for (int ms = 0; ms < SPLASH_MS + 100; ms += STEP_MS) {
        fill(scr, screen_area(scr), BLK_EMPTY, &untouched, &untouched, &plain);
        splash_paint(scr, theme, mode, ms);
        int left = 0;
        for (int i = 0; i < scr->rows * scr->cols; i++) {
            left += scr->back[i].bg == UNTOUCHED;
        }
        if (ms < SPLASH_APP_MS) {
            expect(left == 0, scr, theme, mode, ms, "it covers the whole screen");
        }
        if (ms >= SPLASH_MS) {
            expect(left == scr->rows * scr->cols, scr, theme, mode, ms, "it is gone at the end");
        }
        const bool shown = ms >= SHOWN_FROM_MS && ms < SHOWN_TO_MS;
        if (shown && scr->cols >= 26 && scr->rows >= 7) {
            expect(logo_is_clear(scr), scr, theme, mode, ms, "the logo is clear");
        }
        if (shown && scr->cols >= 26 && scr->rows >= 7) {
            const Rect logo = splash_logo_area(scr);
            const int tagline_row = logo.row + logo.rows + 1;
            const int col = find_text(scr, tagline_row, "a terminal-based dashboard");
            expect(col != -1, scr, theme, mode, ms, "the tagline shows");
            const Cell *cell = col != -1 ? &CELL(scr->back, scr, col, tagline_row) : nullptr;
            expect(cell != nullptr && colour_contrast(cell->fg, cell->bg) >= 4.5, scr, theme, mode, ms, "it can be read");
        }
        const uint32_t now = checksum(scr);
        moved = now != before ? ms : moved;
        before = now;
        expect(ms >= SPLASH_APP_MS || scr->rows < 7 || ms - moved <= STILL_MS, scr, theme, mode, ms, "it is never quite still");
        const int wait = splash_timeout(ms);
        expect(wait > 0 && wait <= 100, scr, theme, mode, ms, "the next frame is soon");
    }
}

int main()
{
    static constexpr int SIZES[][2] = { { 1, 1 }, { 1, 80 }, { 3, 10 }, { 7, 32 }, { 12, 40 }, { 24, 30 }, { 18, 40 }, { 24, 80 }, { 34, 100 }, { 60, 220 } };
    for (size_t i = 0; i < sizeof(SIZES) / sizeof(SIZES[0]); i++) {
        Screen scr = {0};
        if (screen_resize(&scr, SIZES[i][0], SIZES[i][1]) == -1) {
            perror("Could not make a screen");
            return 1;
        }
        for (int look = 0; look < THEME_COUNT * MODE_COUNT; look++) {
            check(&scr, look / MODE_COUNT, look % MODE_COUNT);
        }
        screen_free(&scr);
    }
    printf(failures == 0 ? "All good\n" : "%d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
