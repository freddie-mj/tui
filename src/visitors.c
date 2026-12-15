#include "visitors.h"

#include <math.h>

#include "animals.h"
#include "themes/themes.h"
#include "tui/paint.h"

#define SLOT_MS 90000 // each has one visit in it
#define FIRST_MS 8000
#define SPREAD_MS 30000 // how much later than that a visit can be

static constexpr int LENGTHS[VISITOR_COUNT] = {
    [VISITOR_OWL] = 7000, [VISITOR_CAT] = 7000, [VISITOR_STROLL] = 18000, [VISITOR_MOTH] = 14000, [VISITOR_SHOOTING_STAR] = 1500,
};

#define PEEK_MS 1000 // to come into sight, and the same to leave
#define OWL_SHOWS 5 // columns
#define CAT_SHOWS 4 // rows
#define SIT_FROM 0.42 // the part of its stroll for which the cat sits down
#define SIT_TO 0.62
#define TAIL_COLS 14
#define MOTH_COLS 5
#define MOTH_PIXEL_ROWS 3

static const char *const WINGS[2][MOTH_PIXEL_ROWS] = { { "##.##", ".###.", "..#.." }, { ".#.#.", ".###.", "..#.." } };

static uint32_t scramble(uint32_t number)
{
    number = (number ^ 61) ^ (number >> 16);
    number *= 9;
    number ^= number >> 4;
    number *= 0x27D4EB2D;
    return number ^ (number >> 15);
}

bool visit_at(const int seed, const int64_t elapsed_ms, Visit *visit)
{
    const int turn = (int)(elapsed_ms / SLOT_MS), round = turn / VISITOR_COUNT;
    const int wait = FIRST_MS + (int)(scramble((uint32_t)seed * 7919 + (uint32_t)turn) % SPREAD_MS);
    // steps of two reach all five before any comes again, and the next round never starts with the last one
    const Visitor visitor = (Visitor)(((uint32_t)seed + (uint32_t)turn * 2 + (uint32_t)round) % VISITOR_COUNT);
    const int ms = (int)(elapsed_ms % SLOT_MS) - wait;
    *visit = (Visit){ .visitor = visitor, .ms = ms, .flipped = round % 2 == 1 };
    return ms >= 0 && ms < LENGTHS[visitor];
}

static double ease(const double part)
{
    const double inside = fmin(1, fmax(0, part));
    return inside * inside * (3 - 2 * inside);
}

// How much of an animal has come into sight, from 0 to 1 and back.
static double peek(const Visit *visit)
{
    return ease(fmin(visit->ms, LENGTHS[visit->visitor] - visit->ms) / (double)PEEK_MS);
}

static bool blinks(const int ms, const int at)
{
    return ms >= at && ms < at + 160;
}

static void paint_owl(const Sky *sky, const Mode mode, const Visit *visit, const int size)
{
    const int left = (int)lround((peek(visit) * OWL_SHOWS - ANIMAL_COLS) * size);
    stamp_owl(sky->scr, mode, (AnimalPose){
        .pixel_row = sky->scr->rows * 2 / 10, .col = visit->flipped ? sky->scr->cols - ANIMAL_COLS * size - left : left,
        .size = size, .flipped = visit->flipped, .blinking = blinks(visit->ms, 2600) || blinks(visit->ms, 4700),
    });
}

static void paint_cat(const Sky *sky, const ThemeId theme, const Mode mode, const Visit *visit, const int size)
{
    stamp_cat(sky->scr, theme, mode, (AnimalPose){
        .pixel_row = sky->scr->rows * 2 - (int)lround(peek(visit) * CAT_SHOWS * size),
        .col = visit->flipped ? 2 * size : sky->scr->cols - (ANIMAL_COLS + 2) * size,
        .size = size, .flipped = visit->flipped, .blinking = blinks(visit->ms, 2300) || blinks(visit->ms, 4400),
    });
}

// Along the bottom edge, stopping in the middle to sit for a moment.
static void paint_stroll(const Sky *sky, const ThemeId theme, const Mode mode, const Visit *visit, const int size)
{
    const double part = (double)visit->ms / LENGTHS[VISITOR_STROLL];
    const bool sitting = part >= SIT_FROM && part < SIT_TO;
    const double walked = sitting ? 0.5 : part < SIT_FROM ? part / SIT_FROM / 2 : 0.5 + (part - SIT_TO) / (1 - SIT_TO) / 2;
    const int width = WALK_COLS * size;
    const int travelled = (int)lround(walked * (sky->scr->cols + width));
    const AnimalPose pose = {
        .pixel_row = sky->scr->rows * 2 - WALK_PIXEL_ROWS * size, .col = visit->flipped ? travelled - width : sky->scr->cols - travelled,
        .size = size, .flipped = visit->flipped, .blinking = blinks(visit->ms, 9300),
    };
    if (sitting) {
        stamp_cat(sky->scr, theme, mode, pose);
    } else {
        stamp_walking_cat(sky->scr, theme, mode, pose, travelled / (3 * size));
    }
}

// Always small, as it is far smaller than the others
static void paint_moth(const Sky *sky, const Visit *visit, const int sky_rows)
{
    const double part = (double)visit->ms / LENGTHS[VISITOR_MOTH];
    const int travelled = (int)lround(part * (sky->scr->cols + MOTH_COLS));
    const double height = 0.5 + 0.32 * sin(part * 17) + 0.18 * sin(part * 41 + 1);
    const int top = (int)lround(height * (sky_rows * 2 - MOTH_PIXEL_ROWS)), left = visit->flipped ? sky->scr->cols - travelled : travelled - MOTH_COLS;
    for (int y = 0; y < MOTH_PIXEL_ROWS; y++) {
        for (int x = 0; x < MOTH_COLS; x++) {
            if (WINGS[visit->ms / 190 % 2][y][x] == '#') {
                const uint32_t colour = blend_colour(sky_colour(sky, top + y, left + x), sky->colours.ink, 0.75);
                stamp_pixel(sky->scr, screen_area(sky->scr), top + y, left + x, colour);
            }
        }
    }
}

static void paint_shooting_star(const Sky *sky, const Visit *visit, const int sky_rows)
{
    const double part = (double)visit->ms / LENGTHS[VISITOR_SHOOTING_STAR];
    const double across = sky->scr->cols * 0.45, down = sky_rows * 2 - 2;
    const double glow = sin(M_PI * part); // it brightens, then burns out
    const int head = (int)lround(part * across);
    for (int i = TAIL_COLS; i >= 0; i--) {
        const int along = head - i;
        if (along < 0) {
            continue;
        }
        const int col = visit->flipped ? (int)(sky->scr->cols * 0.80) - along : (int)(sky->scr->cols * 0.20) + along;
        const int pixel_row = (int)lround(along / across * down);
        const double shine = glow * (TAIL_COLS + 1 - i) / (TAIL_COLS + 1);
        stamp_pixel(sky->scr, screen_area(sky->scr), pixel_row, col, blend_colour(sky_colour(sky, pixel_row, col), sky->colours.star, shine));
    }
}

void visit_paint(const Sky *sky, const ThemeId theme, const Mode mode, const Visit *visit, const int sky_rows)
{
    const int rows = sky->scr->rows, cols = sky->scr->cols;
    if (rows < 18 || cols < 64) {
        return;
    }
    const int size = rows >= 24 && cols >= 80 ? 2 : 1;
    switch (visit->visitor) {
        case VISITOR_OWL: paint_owl(sky, mode, visit, size); break;
        case VISITOR_CAT: paint_cat(sky, theme, mode, visit, size); break;
        case VISITOR_STROLL: paint_stroll(sky, theme, mode, visit, size); break;
        case VISITOR_MOTH: paint_moth(sky, visit, sky_rows); break;
        case VISITOR_SHOOTING_STAR: paint_shooting_star(sky, visit, sky_rows); break;
        default: break;
    }
}
