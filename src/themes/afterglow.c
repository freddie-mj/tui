#include "themes.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "tui/glyphs.h"
#include "tui/paint.h"

typedef struct {
    uint32_t sky_left, sky_right, sun, cat;
    uint32_t cloud; // mixed into the sky, so clouds take its colour
    int near_cloud, far_cloud; // how much, in hundredths
    uint32_t bird;
    uint32_t spark; // shooting star, firefly, and the glint on the sun
    uint32_t visitor; // kite and butterfly
} Scene;

static const Scene SCENES[MODE_COUNT] = {
    [MODE_DARK] = {
        .sky_left = 0x1B1B3D, .sky_right = 0xA34D7C, .sun = 0xF0B070, .cat = 0x17162B,
        .cloud = 0xF2B6C6, .near_cloud = 34, .far_cloud = 16,
        .bird = 0x17162B, .spark = 0xFFE9B8, .visitor = 0xF28BAE,
    },
    [MODE_LIGHT] = {
        .sky_left = 0xCFC6EA, .sky_right = 0xF7C4B4, .sun = 0xF08A4B, .cat = 0x4A3F66,
        .cloud = 0xFFFFFF, .near_cloud = 56, .far_cloud = 28,
        .bird = 0x6B6183, .spark = 0xFFD9A0, .visitor = 0xB02A62,
    },
};

// The scene was drawn at 100 columns. Things in it keep their relative place at other widths.
#define DRAWN_COLS 100
#define CAT_COL 58
#define CAT_PIXEL_ROW 1
#define CAT_ROWS 6
#define CAT_COLS 9
#define SUN_COL 76
#define SUN_RADIUS 4
#define PIXEL_ROWS (HEADER_ROWS * 2)

enum {
    NEAR_CLOUDS, FAR_CLOUDS,
    BLINK, TAIL, TWINKLE, GLINT,
    EAR, STRETCH, BIRDS, SHOOTING_STAR, KITE, FIREFLY, BUTTERFLY,
    ANIMATION_COUNT
};

typedef struct {
    int col, pixel_row;
} Spot;

// ---- The cat ----

// The same cat with its tail in three places. Its eye is put in afterwards.
static const char *const TAILS[][CAT_ROWS] = {
    { "#.#......", "###......", "####...#.", "#####..#.", ".#####.#.", ".######.." },
    { "#.#......", "###......", "####....#", "#####...#", ".#####.#.", ".######.." },
    { "#.#......", "###......", "####.....", "#####...#", ".#####.##", ".######.." },
};
static constexpr int TAIL_FRAMES[] = { 1, 2, 1 };
#define EYE_ROW 2

static const char *const CROUCH[CAT_ROWS] = { ".........", "#.#....#.", "###...##.", "########.", "########.", ".##..##.." };
static const char *const BOW[CAT_ROWS]    = { ".......#.", ".......##", "#.#..###.", "########.", "########.", "####..##." };
static const char *const *const STRETCH_FRAMES[] = { CROUCH, BOW, BOW, BOW, CROUCH };

static const char *const SLEEPING_CAT[] = {
    "#..#..........",
    "####...#####..",
    "#.##.########.",
    "##############",
    "##############",
    ".#############",
};

// ---- The sky ----

typedef struct {
    int row, col;
    const char *shape;
} Star;

static const Star STARS[] = {
    { 1, 22, "·" }, { 0, 27, "✦" }, { 1, 35, "·" }, { 0, 44, "·" }, { 1, 49, "⋆" }, { 0, 71, "·" }, { 1, 7, "⋆" }, { 0, 84, "·" },
};
static constexpr int STAR_COUNT = sizeof(STARS) / sizeof(STARS[0]);
static const char *const TWINKLE_FRAMES[] = { "⋆", "✦", "⋆" };

#define CLOUD_ROWS 3
static const char *const BIG_CLOUD[CLOUD_ROWS]   = { ".....####.......", "..#########.##..", "################" };
static const char *const LONG_CLOUD[CLOUD_ROWS]  = { "..............", "...####..###..", "##############" };
static const char *const SMALL_CLOUD[CLOUD_ROWS] = { ".........", "...###...", "#########" };

typedef struct {
    const char *const *art;
    int start; // in hundredths of the way across
    int pixel_row; // below the top text row, so nothing drifts behind the date or the clock
} Cloud;

static const Cloud NEAR[] = { { BIG_CLOUD, 34, 2 }, { LONG_CLOUD, 67, 3 }, { BIG_CLOUD, 96, 2 } };
static const Cloud FAR[]  = { { SMALL_CLOUD, 12, 1 }, { LONG_CLOUD, 50, 1 }, { SMALL_CLOUD, 82, 2 } };
#define CLOUD_MARGIN 18 // how far past each edge clouds go before coming round again

#define BIRD_ROWS 2
static const char *const WINGS[2][BIRD_ROWS] = { { "#.#", ".#." }, { ".#.", "#.#" } };
static constexpr Spot FLOCK[] = { { 0, 2 }, { 5, 3 }, { 9, 2 } };

#define KITE_ROWS 3
static const char *const KITE_ART[KITE_ROWS] = { ".#.", "###", ".#." };
static constexpr int KITE_RISE[] = { 7, 6, 5, 4, 3, 3, 2, 2, 1, 2, 2, 1, 1, 2, 2, 1, 2, 2, 3, 3, 2, 3, 4, 5, 6, 7 };

static constexpr int SHOOTING_STARS[] = { 30, 86, 42 }; // where each one starts, in turn
#define SHOOTING_LENGTH 6

// Past the cat's head and away, from its left edge. It watches the whole way.
static constexpr Spot VISIT[] = {
    { 17, 5 }, { 16, 4 }, { 15, 4 }, { 14, 3 }, { 13, 3 }, { 12, 4 }, { 11, 3 }, { 11, 2 }, { 9, 1 }, { 8, 0 }, { 6, 0 },
    { 4, 0 }, { 2, 0 }, { 0, 0 }, { -2, 0 }, { -4, 1 }, { -5, 2 }, { -5, 3 }, { -4, 4 }, { -5, 4 }, { -7, 3 }, { -8, 4 },
    { -9, 3 }, { -10, 2 }, { -12, 2 }, { -13, 1 }, { -15, 0 }, { -16, -2 },
};

#define COUNT(array) (int)(sizeof(array) / sizeof((array)[0]))

static const Animation ANIMATIONS[ANIMATION_COUNT] = {
    [NEAR_CLOUDS]   = { "near clouds", ALWAYS, .ticks = 7 },
    [FAR_CLOUDS]    = { "far clouds", ALWAYS, .ticks = 13 },
    [BLINK]         = { "cat blinks", REGULAR, .gap = 53, .frames = 1, .ticks = 2 },
    [TAIL]          = { "tail flicks", REGULAR, .gap = 139, .frames = COUNT(TAIL_FRAMES), .ticks = 2 },
    [TWINKLE]       = { "star twinkles", REGULAR, .gap = 29, .frames = COUNT(TWINKLE_FRAMES), .ticks = 2, .only = ONLY_DARK },
    [GLINT]         = { "sun glints", REGULAR, .gap = 31, .frames = 2 * SUN_RADIUS + 1, .ticks = 1, .only = ONLY_LIGHT },
    [EAR]           = { "ear twitches", RANDOM, .gap = 30, .frames = 5, .ticks = 1 },
    [STRETCH]       = { "cat stretches", RANDOM, .gap = 75, .frames = COUNT(STRETCH_FRAMES), .ticks = 3 },
    [BIRDS]         = { "birds", RANDOM, .gap = 60, .frames = 56, .ticks = 2 },
    [SHOOTING_STAR] = { "shooting star", RANDOM, .gap = 45, .frames = 12, .ticks = 1, .only = ONLY_DARK },
    [KITE]          = { "kite", RANDOM, .gap = 70, .frames = COUNT(KITE_RISE), .ticks = 3, .only = ONLY_LIGHT },
    [FIREFLY]       = { "firefly", RANDOM, .gap = 80, .frames = COUNT(VISIT), .ticks = 2, .only = ONLY_DARK },
    [BUTTERFLY]     = { "butterfly", RANDOM, .gap = 50, .frames = COUNT(VISIT), .ticks = 2, .only = ONLY_LIGHT },
};
static_assert(ANIMATION_COUNT <= MAX_ANIMATIONS);

// The middle of the sun, in pixel rows from the top. This is the same all year round.
static double sun_height(const int hour)
{
    if (hour < 6 || hour >= 18) return 12; // below the hills
    if (hour == 6 || hour == 17) return 8.5;
    if (hour == 7 || hour == 15 || hour == 16) return 6.5;
    if (hour <= 9 || hour == 14) return 5;
    return 3.5;
}

typedef struct {
    const Screen *scr;
    Rect area;
    const Palette *colours;
    const HeaderState *state;
    const Scene *scene;
} Canvas;

static int scaled(const Canvas *canvas, const int col)
{
    return canvas->area.cols * col / DRAWN_COLS;
}

static uint32_t sky_at(const Canvas *canvas, const int row, const int col)
{
    const double last_col = canvas->area.cols > 1 ? canvas->area.cols - 1 : 1;
    const double across = col / last_col * 0.82 + 2.0 * row / (PIXEL_ROWS - 1) * 0.18;
    return mix_colour(canvas->scene->sky_left, canvas->scene->sky_right, (int)lround(across * 1000), 1000);
}

// Draws with a colour that is share hundredths of the way from the sky behind it.
static void stamp_haze(const Canvas *canvas, const int pixel_row, const int col, const uint32_t colour, const int share)
{
    if (pixel_row >= 0) {
        stamp_pixel(canvas->scr, canvas->area, pixel_row, col, mix_colour(sky_at(canvas, pixel_row / 2, col), colour, share, 100));
    }
}

static void paint_sky(const Canvas *canvas)
{
    const int sun_col = scaled(canvas, SUN_COL);
    const double sun_row = sun_height(canvas->state->now.tm_hour);
    const int glint = canvas->state->plays[GLINT].frame;
    const uint8_t plain = 0;

    for (int row = 0; row < HEADER_ROWS; row++) {
        for (int col = 0; col < canvas->area.cols; col++) {
            const uint32_t sky = sky_at(canvas, row, col);
            const Rect cell = { .row = canvas->area.row + row, .col = canvas->area.col + col, .rows = 1, .cols = 1 };
            fill(canvas->scr, cell, BLK_EMPTY, &canvas->colours->text, &sky, &plain);
        }
    }
    for (int pixel_row = 0; pixel_row < PIXEL_ROWS; pixel_row++) {
        for (int x = -SUN_RADIUS; x <= SUN_RADIUS; x++) {
            const double y = pixel_row - sun_row;
            if (x * x + y * y <= SUN_RADIUS * SUN_RADIUS + 1) {
                // the glint leans, like light across something round
                const bool bright = glint != AT_REST && x + (int)lround(y / 2) == glint - SUN_RADIUS;
                stamp_pixel(canvas->scr, canvas->area, pixel_row, sun_col + x, bright ? canvas->scene->spark : canvas->scene->sun);
            }
        }
    }
}

static void paint_stars(const Canvas *canvas)
{
    const Play twinkle = canvas->state->plays[TWINKLE];
    const uint8_t plain = 0;
    for (int i = 0; i < STAR_COUNT; i++) {
        const bool twinkling = twinkle.frame != AT_REST && twinkle.turn * 3 % STAR_COUNT == i; // hop about rather than go in order
        const char *shape = twinkling ? TWINKLE_FRAMES[twinkle.frame] : STARS[i].shape;
        const int col = scaled(canvas, STARS[i].col);
        const Cell *cell = cell_at(canvas->scr, canvas->area, STARS[i].row, col);
        if (cell != nullptr && cell->ch == BLK_EMPTY) { // otherwise the sun is in front
            stamp(canvas->scr, canvas->area, shape, STARS[i].row, col, &canvas->colours->text, nullptr, &plain);
        }
    }
}

static void paint_clouds(const Canvas *canvas, const Cloud *clouds, const int count, const int step, const int share)
{
    const int loop = canvas->area.cols + CLOUD_MARGIN;
    for (int i = 0; i < count; i++) {
        const int left = (clouds[i].start * loop / 100 + step) % loop - CLOUD_MARGIN;
        for (int y = 0; y < CLOUD_ROWS; y++) {
            for (int x = 0; clouds[i].art[y][x] != '\0'; x++) {
                if (clouds[i].art[y][x] == '#') {
                    stamp_haze(canvas, clouds[i].pixel_row + y, left + x, canvas->scene->cloud, share);
                }
            }
        }
    }
}

static void paint_birds(const Canvas *canvas)
{
    const Play birds = canvas->state->plays[BIRDS];
    if (birds.frame == AT_REST) {
        return;
    }
    const int journey = canvas->area.cols + 16;
    const int lead = canvas->area.cols + 1 - birds.frame * journey / ANIMATIONS[BIRDS].frames;
    for (int i = 0; i < COUNT(FLOCK); i++) {
        const char *const *wings = WINGS[(birds.frame + i) % 2]; // out of step with each other
        stamp_sprite(canvas->scr, canvas->area, wings, BIRD_ROWS, FLOCK[i].pixel_row, lead + FLOCK[i].col, canvas->scene->bird, canvas->scene->bird);
    }
}

static void paint_shooting_star(const Canvas *canvas)
{
    const Play star = canvas->state->plays[SHOOTING_STAR];
    if (star.frame == AT_REST) {
        return;
    }
    const int head = scaled(canvas, SHOOTING_STARS[star.turn % COUNT(SHOOTING_STARS)]) - 4 + 2 * star.frame;
    const int frames = ANIMATIONS[SHOOTING_STAR].frames;
    const int fade = star.frame > frames - 4 ? 25 * (frames - star.frame) : 100;
    for (int i = SHOOTING_LENGTH; i >= 0; i--) {
        stamp_haze(canvas, (2 * star.frame - i) / 4, head - i, canvas->scene->spark, fade * (SHOOTING_LENGTH + 1 - i) / (SHOOTING_LENGTH + 1));
    }
}

// It comes up from behind the hills on the left, and goes back down.
static void paint_kite(const Canvas *canvas)
{
    const int frame = canvas->state->plays[KITE].frame;
    if (frame == AT_REST) {
        return;
    }
    const int col = scaled(canvas, 24) + frame * 2 / 3;
    const int top = KITE_RISE[frame];
    stamp_sprite(canvas->scr, canvas->area, KITE_ART, KITE_ROWS, top, col, canvas->scene->visitor, canvas->scene->visitor);
    stamp_haze(canvas, top + 3, col + (frame % 2 == 0 ? 0 : 2), canvas->scene->visitor, 60); // its tail swings
    stamp_haze(canvas, top + 4, col + 1, canvas->scene->visitor, 35);
}

static void paint_hills(const Canvas *canvas)
{
    const double cat_middle = scaled(canvas, CAT_COL) + 4;
    for (int col = 0; col < canvas->area.cols; col++) {
        const double level = fmin(1, fmax(0, fabs(col - cat_middle) - 5) / 9); // flat ground under the cat
        const double near = fmax(level * (1.2 + 1.1 * sin(col / 9.0 + 1) + 0.7 * sin(col / 4.3)), 0.9);
        const double far = level * (2.1 + 1.3 * sin(col / 13.0 + 4) + 0.6 * sin(col / 6.0));
        for (int pixel_row = 0; pixel_row < PIXEL_ROWS; pixel_row++) {
            const int height = PIXEL_ROWS - 1 - pixel_row;
            if (height < near) {
                stamp_pixel(canvas->scr, canvas->area, pixel_row, col, canvas->colours->bg);
            } else if (height < far) {
                stamp_haze(canvas, pixel_row, col, canvas->colours->bg, 50);
            }
        }
    }
}

static int visit_frame(const HeaderState *state)
{
    return state->plays[FIREFLY].frame != AT_REST ? state->plays[FIREFLY].frame : state->plays[BUTTERFLY].frame;
}

static void paint_cat(const Canvas *canvas)
{
    const HeaderState *state = canvas->state;
    const Scene *scene = canvas->scene;
    const int left = scaled(canvas, CAT_COL);
    if (state->plays[STRETCH].frame != AT_REST) {
        stamp_sprite(canvas->scr, canvas->area, STRETCH_FRAMES[state->plays[STRETCH].frame], CAT_ROWS, CAT_PIXEL_ROW, left, scene->cat, scene->sun);
        return;
    }

    const int tail = state->plays[TAIL].frame;
    const char *const *pose = TAILS[tail == AT_REST ? 0 : TAIL_FRAMES[tail]];
    char ears[CAT_COLS + 1], eyes[CAT_COLS + 1];
    strcpy(ears, pose[0]);
    strcpy(eyes, pose[EYE_ROW]);
    if (state->plays[EAR].frame != AT_REST && state->plays[EAR].frame % 2 == 0) {
        ears[2] = '.';
    }
    if (state->plays[BLINK].frame == AT_REST) {
        const int visit = visit_frame(state);
        const int look = visit == AT_REST ? 1 : VISIT[visit].col < 0 ? 0 : VISIT[visit].col > 3 ? 2 : 1;
        eyes[look] = 'o';
    }
    const char *const art[CAT_ROWS] = { ears, pose[1], eyes, pose[3], pose[4], pose[5] };
    stamp_sprite(canvas->scr, canvas->area, art, CAT_ROWS, CAT_PIXEL_ROW, left, scene->cat, scene->sun);
}

char cat_pixel(const bool blinking, const int row, const int col)
{
    static_assert(CAT_PIXEL_ROWS == CAT_ROWS && ANIMAL_COLS == CAT_COLS);
    return row == EYE_ROW && col == 0 && !blinking ? 'o' : TAILS[0][row][col];
}

static void paint_visitor(const Canvas *canvas)
{
    const int frame = visit_frame(canvas->state);
    if (frame == AT_REST) {
        return;
    }
    const int col = scaled(canvas, CAT_COL) + VISIT[frame].col, pixel_row = VISIT[frame].pixel_row;
    if (canvas->state->mode == MODE_DARK) {
        stamp_haze(canvas, pixel_row, col, canvas->scene->spark, frame % 4 == 3 ? 45 : 100); // its light pulses
    } else {
        stamp_sprite(canvas->scr, canvas->area, WINGS[frame % 2], BIRD_ROWS, pixel_row, col - 1, canvas->scene->visitor, canvas->scene->visitor);
    }
}

// Clears whatever is behind the text first, so it is always on plain sky.
static void paint_text(const Canvas *canvas, const char *text, const int col)
{
    const uint8_t bold = ATTR_BOLD;
    for (int i = 0; i < text_cells(text); i++) {
        const uint32_t sky = sky_at(canvas, 0, col + i);
        stamp(canvas->scr, canvas->area, " ", 0, col + i, &canvas->colours->text, &sky, &bold);
    }
    stamp(canvas->scr, canvas->area, text, 0, col, &canvas->colours->text, nullptr, &bold);
}

static void paint_header(const Screen *scr, const Rect area, const Palette *colours, const HeaderState *state)
{
    const Scene *scene = &SCENES[state->mode];
    const Canvas canvas = { .scr = scr, .area = area, .colours = colours, .state = state, .scene = scene };
    // from the back of the scene to the front
    paint_sky(&canvas);
    if (state->mode == MODE_DARK) {
        paint_stars(&canvas);
    }
    paint_shooting_star(&canvas);
    paint_clouds(&canvas, FAR, COUNT(FAR), state->plays[FAR_CLOUDS].frame, scene->far_cloud);
    paint_clouds(&canvas, NEAR, COUNT(NEAR), state->plays[NEAR_CLOUDS].frame, scene->near_cloud);
    paint_kite(&canvas);
    paint_birds(&canvas);
    paint_hills(&canvas);
    paint_cat(&canvas);
    paint_visitor(&canvas);

    char weekday[16], month[16], text[64];
    strftime(weekday, sizeof(weekday), "%a", &state->now);
    strftime(month, sizeof(month), "%B", &state->now);
    snprintf(text, sizeof(text), "%s %d %s", weekday, state->now.tm_mday, month);
    paint_text(&canvas, text, 2);
    strftime(text, sizeof(text), "%H:%M", &state->now);
    paint_text(&canvas, text, area.cols - 7);
}

const Theme AFTERGLOW_THEME = {
    .name = "afterglow",
    .colours = {
        [MODE_DARK] = {
            .bg = 0x17162B, .panel = 0x17162B, .raised = 0x17162B, .line = 0x57517A, .text = 0xE9E2F0,
            .muted = 0x9C94B8, .gold = 0xF0C274, .rose = 0xF28BAE, .lilac = 0xB3A8F0, .sage = 0x93C9A8,
            .select = 0x3A3563, .field = 0x2B2848, .resting = 0x9C94B8,
        },
        [MODE_LIGHT] = {
            .bg = 0xF8F4F8, .panel = 0xF8F4F8, .raised = 0xF8F4F8, .line = 0xB4A7C2, .text = 0x2D2644,
            .muted = 0x6B6183, .gold = 0x8A5600, .rose = 0xB02A62, .lilac = 0x5A4BB0, .sage = 0x2E7048,
            .select = 0xCFBEE4, .field = 0xEAE3F0, .resting = 0x6B6183,
        },
    },
    .panels = PANEL_BORDER,
    .paint_header = paint_header,
    .animations = ANIMATIONS,
    .animation_count = ANIMATION_COUNT,
    .entrance = STRETCH,
    .midnight = NO_ANIMATION,
    .resting = { .art = SLEEPING_CAT, .rows = sizeof(SLEEPING_CAT) / sizeof(SLEEPING_CAT[0]) },
};
