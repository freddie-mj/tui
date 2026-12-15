#include "splash.h"

#include <math.h>

#include "themes/themes.h"
#include "tui/glyphs.h"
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

typedef struct {
    uint32_t sky[3]; // top, middle and bottom
    uint32_t star, logo;
    uint32_t cat, cat_eye;
} Look;

static const Look LOOKS[THEME_COUNT][MODE_COUNT] = {
    [THEME_AFTERGLOW] = {
        [MODE_DARK]  = { .sky = { 0x17162B, 0x43295A, 0x9A4A78 }, .star = 0xFFF3DC, .logo = 0xFFE9C8, .cat = 0x17162B, .cat_eye = 0xF0C274 },
        [MODE_LIGHT] = { .sky = { 0xCBC2EA, 0xE6CBE0, 0xF9CDB8 }, .star = 0xFFFFFF, .logo = 0x4A3F86, .cat = 0x4A3F66, .cat_eye = 0xFFD9A0 },
    },
    [THEME_EPHEMERIS] = {
        [MODE_DARK]  = { .sky = { 0x1B181F, 0x3A3049, 0x75546F }, .star = 0xF7EBD0, .logo = 0xF3DFBC, .cat = 0x1B181F, .cat_eye = 0xEDBF78 },
        [MODE_LIGHT] = { .sky = { 0xD6CCE0, 0xE9DAD8, 0xF5DDBE }, .star = 0xFFFFFF, .logo = 0x4F3F94, .cat = 0x4B3F52, .cat_eye = 0xF3D08A },
    },
};

#define SHADES 22 // few enough that the edges between them show, and can be seen to ripple

typedef struct {
    int down, across; // in hundredths of the screen
    double speed;     // of its twinkling, in turns a second
    bool bright;
} Star;

static const Star STARS[] = {
    { 7, 34, .31, false }, { 12, 52, .23, true }, { 5, 71, .37, false }, { 18, 88, .29, true }, { 26, 63, .41, false }, { 24, 27, .27, false },
    { 33, 80, .34, false }, { 41, 12, .25, true }, { 46, 93, .39, false }, { 55, 22, .33, false }, { 60, 77, .22, true }, { 68, 6, .36, false },
    { 73, 41, .28, false }, { 80, 18, .24, true }, { 84, 60, .35, false }, { 93, 33, .30, false },
};
#define COUNT(array) (int)(sizeof(array) / sizeof((array)[0]))

#define OWL_SHOWS 5 // columns, which is one eye and its beak
#define CAT_SHOWS 4 // rows, which is its ears and eyes

typedef struct {
    const Screen *scr;
    Rect area;
    const Look *look;
    Mode mode;
    int elapsed;
} Canvas;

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

static uint32_t blend(const uint32_t from, const uint32_t to, const double part)
{
    return mix_colour(from, to, (int)lround(fmin(1, fmax(0, part)) * 1000), 1000);
}

Rect splash_logo_area(const Screen *scr)
{
    const int rows = LOGO_ROWS + 2; // with the tagline under it
    return (Rect){ .row = (scr->rows - rows) / 2, .col = (scr->cols - LOGO_COLS) / 2, .rows = LOGO_ROWS, .cols = LOGO_COLS };
}

// Two slow swells going opposite ways push the gradient up and down, so they never line up the same way twice.
static uint32_t sky_at(const Canvas *canvas, const int pixel_row, const int col)
{
    const double seconds = canvas->elapsed / 1000.0;
    const double swell = 0.060 * sin(col * 0.075 + pixel_row * 0.06 + seconds * 1.5) + 0.045 * sin(col * 0.041 - pixel_row * 0.03 - seconds * 1.1 + 2);
    const double down = (pixel_row + 0.5) / (canvas->area.rows * 2) + swell;
    const double shade = round(fmin(1, fmax(0, down)) * SHADES) / SHADES;
    const uint32_t *sky = canvas->look->sky;
    return shade < 0.5 ? blend(sky[0], sky[1], shade * 2) : blend(sky[1], sky[2], shade * 2 - 1);
}

static void paint_sky(const Canvas *canvas)
{
    for (int row = 0; row < canvas->area.rows; row++) {
        for (int col = 0; col < canvas->area.cols; col++) {
            const uint32_t top = sky_at(canvas, row * 2, col), bottom = sky_at(canvas, row * 2 + 1, col);
            *cell_at(canvas->scr, canvas->area, row, col) = (Cell){ .ch = top == bottom ? BLK_EMPTY : BLK_UPPER_HALF, .fg = top, .bg = bottom };
        }
    }
}

static void paint_stars(const Canvas *canvas)
{
    const uint8_t plain = 0;
    for (int i = 0; i < COUNT(STARS); i++) {
        const int row = canvas->area.rows * STARS[i].down / 100, col = canvas->area.cols * STARS[i].across / 100;
        const double glow = 0.5 + 0.5 * sin(2 * M_PI * STARS[i].speed * 2 * canvas->elapsed / 1000 + i * 2.4);
        const char *shape = glow < 0.45 ? "·" : STARS[i].bright && glow > 0.8 ? "✦" : "⋆";
        const uint32_t colour = blend(sky_at(canvas, row * 2, col), canvas->look->star, 0.2 + 0.8 * glow);
        stamp(canvas->scr, canvas->area, shape, row, col, &colour, nullptr, &plain);
    }
}

static void paint_title(const Canvas *canvas, const Palette *colours)
{
    const double shown = ease(progress(canvas->elapsed, LOGO_IN));
    if (shown == 0) {
        return;
    }
    const Rect logo = splash_logo_area(canvas->scr);
    for (int y = 0; y < SPLASH_LOGO_PIXEL_ROWS; y++) {
        for (int x = 0; x < LOGO_COLS; x++) {
            if (SPLASH_LOGO[y][x] == '#') {
                const uint32_t colour = blend(sky_at(canvas, logo.row * 2 + y, logo.col + x), canvas->look->logo, shown);
                stamp_pixel(canvas->scr, canvas->area, logo.row * 2 + y, logo.col + x, colour);
            }
        }
    }
    const int row = logo.row + LOGO_ROWS + 1, left = (canvas->area.cols - text_cells(TAGLINE)) / 2;
    if (left >= 0 && logo.row >= 0) {
        const uint32_t colour = blend(sky_at(canvas, row * 2, canvas->area.cols / 2), colours->text, shown);
        const uint8_t plain = 0;
        stamp(canvas->scr, canvas->area, TAGLINE, row, left, &colour, nullptr, &plain);
    }
}

// The owl leans in at the top left and the cat pops up at the bottom right. Both stay partly out of sight.
static void paint_animals(const Canvas *canvas)
{
    const int rows = canvas->area.rows, cols = canvas->area.cols;
    if (rows < 14 || cols < 44) {
        return;
    }
    const int size = rows >= 20 && cols >= 70 ? 2 : 1; // twice as big matches the strokes of the logo
    const int owl_left = (int)lround((ease(progress(canvas->elapsed, OWL_IN)) * OWL_SHOWS - ANIMAL_COLS) * size);
    const int owl_top = rows * 2 / 10;
    const int cat_left = cols - (ANIMAL_COLS + 2) * size;
    const int cat_top = rows * 2 - (int)lround(ease(progress(canvas->elapsed, CAT_IN)) * CAT_SHOWS * size);
    const bool owl_shut = canvas->elapsed >= OWL_BLINK.start && canvas->elapsed < OWL_BLINK.end;
    const bool cat_shut = canvas->elapsed >= CAT_BLINK.start && canvas->elapsed < CAT_BLINK.end;

    for (int y = 0; y < OWL_PIXEL_ROWS * size; y++) {
        for (int x = 0; x < ANIMAL_COLS * size; x++) {
            uint32_t colour;
            if (owl_pixel(canvas->mode, owl_shut, y / size, x / size, &colour)) {
                stamp_pixel(canvas->scr, canvas->area, owl_top + y, owl_left + x, colour);
            }
        }
    }
    for (int y = 0; y < CAT_PIXEL_ROWS * size; y++) {
        for (int x = 0; x < ANIMAL_COLS * size; x++) {
            const char part = cat_pixel(cat_shut, y / size, x / size);
            if (part != '.') {
                stamp_pixel(canvas->scr, canvas->area, cat_top + y, cat_left + x, part == 'o' ? canvas->look->cat_eye : canvas->look->cat);
            }
        }
    }
}

// Fades everything on screen towards the app's background, where shown is how much is left.
static void fade(const Screen *scr, const uint32_t bg, const double shown)
{
    for (int i = 0; shown < 1 && i < scr->rows * scr->cols; i++) {
        scr->back[i].fg = blend(bg, scr->back[i].fg, shown);
        scr->back[i].bg = blend(bg, scr->back[i].bg, shown);
    }
}

void splash_paint(const Screen *scr, const ThemeId theme, const Mode mode, const int elapsed_ms)
{
    const Palette *colours = &theme_get(theme)->colours[mode];
    if (elapsed_ms >= SPLASH_APP_MS) {
        fade(scr, colours->bg, progress(elapsed_ms, APP_IN));
        return;
    }
    const Canvas canvas = { .scr = scr, .area = screen_area(scr), .look = &LOOKS[theme][mode], .mode = mode, .elapsed = elapsed_ms };
    paint_sky(&canvas);
    paint_stars(&canvas);
    paint_title(&canvas, colours);
    paint_animals(&canvas);
    fade(scr, colours->bg, progress(elapsed_ms, SKY_IN) - progress(elapsed_ms, SCENE_OUT));
}

int splash_timeout(const int elapsed_ms)
{
    return FRAME_MS - elapsed_ms % FRAME_MS;
}
