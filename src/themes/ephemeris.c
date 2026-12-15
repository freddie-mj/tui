#include "themes.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "tui/paint.h"

#define DIGIT_ROWS 6
#define DIGIT_COLS 4
#define DATE_COLS (2 * DIGIT_COLS + 1)
#define DATE_COL 4
#define DATE_PIXEL_ROW 1
#define MOON_PIXELS 6
#define MOON_PIXEL_ROW 1
#define MOON_FROM_RIGHT 20
#define LUNAR_DAYS 29.530588
#define KNOWN_NEW_MOON 947182440 // 6 January 2000, 18:14 UTC

static constexpr uint32_t MOON_COLOURS[MODE_COUNT] = { [MODE_DARK] = 0xEFE3C8, [MODE_LIGHT] = 0xE0A94A };

static const char *const DIGITS[10][DIGIT_ROWS] = {
    { "####", "#.##", "#.##", "#.##", "#.##", "####" },
    { ".##.", "###.", ".##.", ".##.", ".##.", "####" },
    { "###.", "..##", "..##", ".##.", "##..", "####" },
    { "###.", "..##", ".##.", "..##", "..##", "###." },
    { "#.##", "#.##", "####", "..##", "..##", "..##" },
    { "####", "##..", "###.", "..##", "..##", "###." },
    { ".###", "##..", "####", "#.##", "#.##", "####" },
    { "####", "..##", "..##", ".##.", ".##.", ".##." },
    { "####", "#.##", "####", "#.##", "#.##", "####" },
    { "####", "#.##", "####", "..##", "..##", "###." },
};

static const char *const RESTING_MOTH[] = {
    "....#.#....",
    "##...#...##",
    "####.#.####",
    ".#########.",
    "..###.###..",
    "..##...##..",
};

#define PIXEL_ROWS (HEADER_ROWS * 2)
#define COUNT(array) (int)(sizeof(array) / sizeof((array)[0]))

enum {
    WHEEL, PLANET,
    BLINK, TWINKLE, GLINT,
    LOOK_ROUND, RUFFLE, MOTH, COMET, CONSTELLATION,
    FLIP,
    ANIMATION_COUNT
};

// ---- The owl ----

#define OWL_ROWS 7
#define OWL_COLS 9
#define OWL_COL 44     // at 100 columns
#define OWL_MIN_COL 33 // clear of the longest month

typedef struct {
    uint32_t feathers, belly, eye, pupil, beak, branch, leaf;
} OwlColours;

static const OwlColours OWL_COLOURS[MODE_COUNT] = {
    [MODE_DARK]  = { .feathers = 0x80668A, .belly = 0xB79DB4, .eye = 0xF7E3A8, .pupil = 0x1B181F, .beak = 0xEDBF78, .branch = 0x5A4743, .leaf = 0x6F8F72 },
    [MODE_LIGHT] = { .feathers = 0x7B6285, .belly = 0xCDB8CC, .eye = 0xFFF3CF, .pupil = 0x332A36, .beak = 0xC77E1E, .branch = 0x8F7568, .leaf = 0x6E9A72 },
};

// # feathers, w belly, o eye, p pupil, b beak, | branch, * leaf
static const char *const OWL[OWL_ROWS] = { "##.....##", "#########", "#ooo#ooo#", "#ooobooo#", "#########", ".#wwwww#.", "..#www#.." };
static const char *const PUFFED[OWL_ROWS] = { "##.....##", "#########", "#ooo#ooo#", "#ooobooo#", "#########", "##wwwww##", "##wwwww##" };
static const char *const EYES_SHUT[] = { "#########", "#pppbppp#" };
static const char *const BACK_OF_HEAD[] = { "#########", "#########" };
static const char *const BRANCH = "..*|||b|||b|||||*";
#define BRANCH_LEFT 4 // how far the branch starts left of the owl
#define EYE_ROW 2

typedef enum { LOOK_LEFT, LOOK_AHEAD, LOOK_RIGHT, LOOK_AWAY } Look;
static constexpr Look LOOKS[] = { LOOK_LEFT, LOOK_LEFT, LOOK_AWAY, LOOK_RIGHT, LOOK_RIGHT, LOOK_RIGHT, LOOK_AWAY, LOOK_LEFT };

// ---- The sky ----

typedef struct {
    int row, start; // start is in hundredths of the way across
    const char *shape;
} Star;

static const Star STARS[] = {
    { 0, 4, "·" }, { 2, 13, "⋆" }, { 1, 27, "·" }, { 3, 39, "·" }, { 0, 52, "⋆" }, { 2, 64, "·" }, { 1, 76, "✦" }, { 3, 88, "·" },
};
static const char *const TWINKLE_FRAMES[] = { "⋆", "✦", "⋆" };
#define SKY_LEFT 32  // clear of the longest month
#define SKY_RIGHT 9  // clear of the clock

#define ORBIT_STEPS 20
#define ORBIT_WIDTH 6.5
#define ORBIT_HEIGHT 2.2

#define MOTH_ROWS 2
static const char *const WINGS[2][MOTH_ROWS] = { { "#.#", ".#." }, { ".#.", ".#." } };

// Once round the moon, then over to the owl and away.
typedef struct {
    int towards_owl; // in tenths of the way there from the moon
    int col, pixel_row;
} Step;

static constexpr Step MOTH_PATH[] = {
    { 0, 10, -1 }, { 0, 9, 1 }, { 0, 8, 3 }, { 0, 6, 5 }, { 0, 3, 6 }, { 0, -1, 6 }, { 0, -4, 4 }, { 0, -3, 2 }, { 0, -1, 0 },
    { 0, 2, 0 }, { 0, 5, 1 }, { 0, 7, 3 }, { 0, 5, 5 }, { 0, 2, 5 }, { 0, -2, 5 }, { 0, -5, 4 }, { 1, -5, 3 }, { 2, -4, 2 },
    { 3, -3, 3 }, { 4, -2, 4 }, { 5, -1, 3 }, { 6, 0, 2 }, { 7, 2, 3 }, { 8, 3, 4 }, { 9, 4, 3 }, { 10, 6, 1 }, { 10, 4, 0 },
    { 10, 3, 0 }, { 10, 3, 0 }, { 10, 1, 0 }, { 10, -2, 1 }, { 10, -4, 2 }, { 10, -5, 1 }, { 10, -7, 0 }, { 10, -8, -1 },
};

#define COMET_LENGTH 9

// Joined up in this order, left to right.
static constexpr struct { int col, pixel_row; } CORNERS[] = { { 0, 1 }, { 4, 5 }, { 8, 2 }, { 12, 6 }, { 15, 3 } };
#define CONSTELLATION_COLS 16
#define CONSTELLATION_HOLD 7
#define CONSTELLATION_FADE 3

#define FLIP_WAIT 3 // frames that still show yesterday
#define FLIP_FRAMES (FLIP_WAIT + 3)

static const Animation ANIMATIONS[ANIMATION_COUNT] = {
    [WHEEL]         = { "stars wheel", ALWAYS, .ticks = 23 },
    [PLANET]        = { "planet orbits", ALWAYS, .ticks = 5 },
    [BLINK]         = { "owl blinks", REGULAR, .gap = 59, .frames = 1, .ticks = 2 },
    [TWINKLE]       = { "star twinkles", REGULAR, .gap = 31, .frames = COUNT(TWINKLE_FRAMES), .ticks = 2 },
    [GLINT]         = { "date glints", REGULAR, .gap = 149, .frames = 8, .ticks = 1 },
    [LOOK_ROUND]    = { "owl looks round", RANDOM, .gap = 35, .frames = COUNT(LOOKS), .ticks = 4 },
    [RUFFLE]        = { "owl ruffles", RANDOM, .gap = 55, .frames = 14, .ticks = 2 },
    [MOTH]          = { "moth", RANDOM, .gap = 70, .frames = COUNT(MOTH_PATH), .ticks = 2 },
    [COMET]         = { "comet", RANDOM, .gap = 50, .frames = 24, .ticks = 1 },
    [CONSTELLATION] = { "constellation", RANDOM, .gap = 90, .frames = COUNT(CORNERS) + CONSTELLATION_HOLD + CONSTELLATION_FADE, .ticks = 3 },
    [FLIP]          = { "date flips", ONCE, .frames = FLIP_FRAMES, .ticks = 1 },
};
static_assert(ANIMATION_COUNT <= MAX_ANIMATIONS);

static int yesterday(const struct tm *now)
{
    struct tm day = *now;
    day.tm_mday--;
    day.tm_hour = 12; // well clear of any clock change
    day.tm_isdst = -1;
    mktime(&day); // turns the 0th into the last day of the month before
    return day.tm_mday;
}

// One digit part way through falling from before to after, like a split-flap sign.
static void digit_rows(const int before, const int after, const int frame, const char *rows[DIGIT_ROWS])
{
    const char *const *from = DIGITS[before];
    const char *const *to = DIGITS[after];
    const char *const steps[][DIGIT_ROWS] = {
        { "....", from[0], from[2], from[3], from[4], from[5] },
        { to[0], to[1], to[2], from[3], from[4], from[5] },
        { to[0], to[1], to[2], to[3], to[5], from[5] },
    };

    if (before == after || frame >= FLIP_FRAMES) {
        memcpy(rows, to, DIGIT_ROWS * sizeof(*rows));
    } else if (frame < FLIP_WAIT) {
        memcpy(rows, from, DIGIT_ROWS * sizeof(*rows));
    } else {
        memcpy(rows, steps[frame - FLIP_WAIT], DIGIT_ROWS * sizeof(*rows));
    }
}

static void paint_date(const Screen *scr, const Rect area, const Palette *colours, const HeaderState *state)
{
    const int flip = state->plays[FLIP].frame, glint = state->plays[GLINT].frame;
    const int after = state->now.tm_mday;
    const int before = flip != AT_REST ? yesterday(&state->now) : after;
    const int frame = flip != AT_REST ? flip : FLIP_FRAMES;
    const char *tens[DIGIT_ROWS], *ones[DIGIT_ROWS];
    digit_rows(before / 10, after / 10, frame, tens);
    digit_rows(before % 10, after % 10, frame, ones);

    for (int y = 0; y < DIGIT_ROWS; y++) {
        for (int x = 0; x < DATE_COLS; x++) {
            char pixel = '.';
            if (x < DIGIT_COLS) {
                pixel = tens[y][x];
            } else if (x > DIGIT_COLS) {
                pixel = ones[y][x - DIGIT_COLS - 1];
            }
            if (pixel == '#') {
                const uint32_t colour = mix_colour(colours->rose, colours->gold, x, DATE_COLS - 1);
                const int from_glint = glint == AT_REST ? 2 : abs(x + (DIGIT_ROWS - y) / 2 - 2 * glint); // it leans
                stamp_pixel(scr, area, DATE_PIXEL_ROW + y, DATE_COL + x, from_glint < 2 ? mix_colour(colour, 0xFFFFFF, state->mode == MODE_DARK ? 65 : 30, 100) : colour);
            }
        }
    }
}

static void paint_moon(const Screen *scr, const Rect area, const Palette *colours, const HeaderState *state, const int left)
{
    double age = fmod(difftime(state->time, KNOWN_NEW_MOON) / 86400, LUNAR_DAYS);
    if (age < 0) {
        age += LUNAR_DAYS;
    }
    const bool waxing = age < LUNAR_DAYS / 2;
    const double curve = cos(2 * M_PI * age / LUNAR_DAYS);
    const uint32_t shade = mix_colour(colours->bg, colours->muted, 28, 100);
    const double middle = (MOON_PIXELS - 1) / 2.0, radius_squared = 9;

    for (int y = 0; y < MOON_PIXELS; y++) {
        for (int x = 0; x < MOON_PIXELS; x++) {
            const double across = x - middle, down = y - middle;
            if (across * across + down * down > radius_squared) {
                continue;
            }
            const double edge = curve * sqrt(radius_squared - down * down); // where light meets dark on this row
            const bool lit = waxing ? across > edge : across < -edge;
            stamp_pixel(scr, area, MOON_PIXEL_ROW + y, left + x, lit ? MOON_COLOURS[state->mode] : shade);
        }
    }
}

static void paint_stars(const Screen *scr, const Rect area, const Palette *colours, const HeaderState *state)
{
    const Play twinkle = state->plays[TWINKLE];
    const int width = area.cols - SKY_LEFT - SKY_RIGHT;
    const uint8_t plain = 0;
    for (int i = 0; i < COUNT(STARS); i++) {
        const bool twinkling = twinkle.frame != AT_REST && twinkle.turn * 3 % COUNT(STARS) == i; // hop about rather than go in order
        const char *shape = twinkling ? TWINKLE_FRAMES[twinkle.frame] : STARS[i].shape;
        const int col = SKY_LEFT + (STARS[i].start * width / 100 + state->plays[WHEEL].frame) % width;
        const bool bright = twinkling || i == 6;
        stamp(scr, area, shape, STARS[i].row, col, bright ? &colours->gold : &colours->muted, nullptr, &plain);
    }
}

static void paint_comet(const Screen *scr, const Rect area, const Palette *colours, const HeaderState *state, const int owl, const int moon)
{
    const int frame = state->plays[COMET].frame;
    if (frame == AT_REST) {
        return;
    }
    // down from beside the moon and behind the owl
    const int frames = ANIMATIONS[COMET].frames;
    const int from = moon - 3, to = owl - 8 > SKY_LEFT ? owl - 8 : SKY_LEFT;
    const int head = from - (from - to) * frame / (frames - 1);
    const int fade = frame > frames - 5 ? 20 * (frames - frame) : 100;
    for (int i = COMET_LENGTH; i >= 0; i--) {
        const int col = head + i;
        const int pixel_row = (from - col) * (PIXEL_ROWS - 2) / (from - to);
        if (col <= from) {
            stamp_pixel(scr, area, pixel_row, col, mix_colour(colours->bg, colours->gold, fade * (COMET_LENGTH + 1 - i) / (COMET_LENGTH + 1), 100));
        }
    }
}

static void paint_constellation(const Screen *scr, const Rect area, const Palette *colours, const HeaderState *state, const int owl, const int moon)
{
    const int frame = state->plays[CONSTELLATION].frame;
    const int room = moon - owl - OWL_COLS;
    if (frame == AT_REST || room < CONSTELLATION_COLS) {
        return;
    }
    const int left = owl + OWL_COLS + (room - CONSTELLATION_COLS) / 2;
    const int gone = frame - COUNT(CORNERS) - CONSTELLATION_HOLD + 1;
    const int strength = gone > 0 ? 100 - 30 * gone : 100;
    const uint32_t line = mix_colour(colours->bg, colours->lilac, 45 * strength / 100, 100);
    const uint32_t corner = mix_colour(colours->bg, colours->gold, strength, 100);

    for (int i = 0; i < COUNT(CORNERS) - 1 && i < frame; i++) {
        const int width = CORNERS[i + 1].col - CORNERS[i].col;
        for (int x = 1; x < width; x++) {
            const double down = (double)(CORNERS[i + 1].pixel_row - CORNERS[i].pixel_row) * x / width;
            stamp_pixel(scr, area, CORNERS[i].pixel_row + (int)lround(down), left + CORNERS[i].col + x, line);
        }
    }
    for (int i = 0; i < COUNT(CORNERS) && i <= frame; i++) {
        stamp_pixel(scr, area, CORNERS[i].pixel_row, left + CORNERS[i].col, corner);
    }
}

// It goes behind the moon along the top of its path and in front along the bottom.
static void paint_planet(const Screen *scr, const Rect area, const Palette *colours, const HeaderState *state, const int moon, const bool in_front)
{
    const double angle = 2 * M_PI * (state->plays[PLANET].frame % ORBIT_STEPS) / ORBIT_STEPS;
    if ((sin(angle) >= 0) != in_front) {
        return;
    }
    const double middle = (MOON_PIXELS - 1) / 2.0;
    const int col = moon + (int)lround(middle + ORBIT_WIDTH * cos(angle));
    const int pixel_row = MOON_PIXEL_ROW + (int)lround(middle + ORBIT_HEIGHT * sin(angle));
    stamp_pixel(scr, area, pixel_row, col, colours->rose);
}

static int moth_col(const Step step, const int owl, const int moon)
{
    return moon + (owl - moon) * step.towards_owl / 10 + step.col;
}

static Look owl_look(const HeaderState *state, const int owl, const int moon)
{
    if (state->plays[MOTH].frame != AT_REST) {
        const int col = moth_col(MOTH_PATH[state->plays[MOTH].frame], owl, moon) + 1;
        return col < owl + 2 ? LOOK_LEFT : col > owl + OWL_COLS - 3 ? LOOK_RIGHT : LOOK_AHEAD;
    }
    return state->plays[LOOK_ROUND].frame != AT_REST ? LOOKS[state->plays[LOOK_ROUND].frame] : LOOK_AHEAD;
}

// Returns false for a part of the art that is see-through.
static bool owl_colour(const char part, const OwlColours *paint, uint32_t *colour)
{
    switch (part) {
        case '#': *colour = paint->feathers; return true;
        case 'w': *colour = paint->belly; return true;
        case 'o': *colour = paint->eye; return true;
        case 'p': *colour = paint->pupil; return true;
        case 'b': *colour = paint->beak; return true;
        case '|': *colour = paint->branch; return true;
        case '*': *colour = paint->leaf; return true;
        default: return false;
    }
}

static void paint_owl_row(const Screen *scr, const Rect area, const char *art, const int pixel_row, const int left, const OwlColours *paint)
{
    for (int x = 0; art[x] != '\0'; x++) {
        uint32_t colour;
        if (owl_colour(art[x], paint, &colour)) {
            stamp_pixel(scr, area, pixel_row, left + x, colour);
        }
    }
}

bool owl_pixel(const Mode mode, const bool blinking, const int row, const int col, uint32_t *colour)
{
    static_assert(OWL_PIXEL_ROWS == OWL_ROWS && ANIMAL_COLS == OWL_COLS);
    const bool eyes = row == EYE_ROW || row == EYE_ROW + 1;
    const bool pupil = row == EYE_ROW && (col == 3 || col == 7);
    const char part = eyes && blinking ? EYES_SHUT[row - EYE_ROW][col] : pupil ? 'p' : OWL[row][col];
    return owl_colour(part, &OWL_COLOURS[mode], colour);
}

static void paint_owl(const Screen *scr, const Rect area, const HeaderState *state, const int owl, const int moon)
{
    const OwlColours *paint = &OWL_COLOURS[state->mode];
    const int ruffle = state->plays[RUFFLE].frame;
    const bool puffed = ruffle != AT_REST && ruffle < 8 && ruffle % 2 == 0;
    const bool blinking = state->plays[BLINK].frame != AT_REST || (ruffle != AT_REST && ruffle < 8);
    const Look look = owl_look(state, owl, moon);
    paint_owl_row(scr, area, BRANCH, OWL_ROWS, owl - BRANCH_LEFT, paint);

    for (int y = 0; y < OWL_ROWS; y++) {
        const char *row = puffed ? PUFFED[y] : OWL[y];
        if (y == EYE_ROW || y == EYE_ROW + 1) {
            row = look == LOOK_AWAY ? BACK_OF_HEAD[y - EYE_ROW] : blinking ? EYES_SHUT[y - EYE_ROW] : row;
        }
        paint_owl_row(scr, area, row, y, owl, paint);
    }
    if (look != LOOK_AWAY && !blinking) {
        const int pupil = look == LOOK_LEFT ? 1 : look == LOOK_RIGHT ? 3 : 2;
        stamp_pixel(scr, area, EYE_ROW, owl + pupil, paint->pupil);
        stamp_pixel(scr, area, EYE_ROW, owl + pupil + 4, paint->pupil);
    }
    if (ruffle >= 4) { // one feather comes loose and rocks its way down
        stamp_pixel(scr, area, (ruffle - 4) * 2 / 3 + 1, owl + OWL_COLS + 1 + (ruffle / 2) % 2, paint->belly);
    }
}

static void paint_header(const Screen *scr, const Rect area, const Palette *colours, const HeaderState *state)
{
    const uint8_t plain = 0, bold = ATTR_BOLD;
    const int moon = area.cols - MOON_FROM_RIGHT;
    const int scaled = area.cols * OWL_COL / 100;
    const int owl = scaled > OWL_MIN_COL ? scaled : OWL_MIN_COL;

    // from the back of the sky to the front
    paint_stars(scr, area, colours, state);
    paint_constellation(scr, area, colours, state, owl, moon);
    paint_comet(scr, area, colours, state, owl, moon);
    paint_planet(scr, area, colours, state, moon, false);
    paint_moon(scr, area, colours, state, moon);
    paint_planet(scr, area, colours, state, moon, true);
    paint_owl(scr, area, state, owl, moon);
    if (state->plays[MOTH].frame != AT_REST) {
        const Step step = MOTH_PATH[state->plays[MOTH].frame];
        stamp_sprite(scr, area, WINGS[state->plays[MOTH].frame % 2], MOTH_ROWS, step.pixel_row, moth_col(step, owl, moon), colours->lilac, colours->lilac);
    }

    char text[64];
    paint_date(scr, area, colours, state);
    strftime(text, sizeof(text), "%A", &state->now);
    stamp(scr, area, text, 1, 16, &colours->text, nullptr, &bold);
    strftime(text, sizeof(text), "%B %Y", &state->now);
    stamp(scr, area, text, 2, 16, &colours->muted, nullptr, &plain);
    strftime(text, sizeof(text), "%H:%M", &state->now);
    stamp(scr, area, text, 0, area.cols - 7, &colours->text, nullptr, &bold);
}

const Theme EPHEMERIS_THEME = {
    .name = "ephemeris",
    .colours = {
        [MODE_DARK] = {
            .bg = 0x1B181F, .panel = 0x221E27, .raised = 0x2E2834, .line = 0x504A53, .text = 0xEAE3E6,
            .muted = 0xA59BA6, .gold = 0xEDBF78, .rose = 0xF08FA9, .lilac = 0xBBAEE8, .sage = 0x97C7A4,
            .select = 0x614539, .field = 0x3B3343, .resting = 0xBBAEE8,
        },
        [MODE_LIGHT] = {
            .bg = 0xEDE6E4, .panel = 0xF5F0EE, .raised = 0xFFFFFF, .line = 0xC4BDC0, .text = 0x332A36,
            .muted = 0x6A5F6C, .gold = 0x8A5400, .rose = 0xAE2C58, .lilac = 0x5D4CA6, .sage = 0x2F6E45,
            .select = 0xEACD98, .field = 0xEDE4E1, .resting = 0x5D4CA6,
        },
    },
    .panels = PANEL_TONE,
    .paint_header = paint_header,
    .animations = ANIMATIONS,
    .animation_count = ANIMATION_COUNT,
    .entrance = FLIP,
    .midnight = FLIP,
    .resting = { .art = RESTING_MOTH, .rows = sizeof(RESTING_MOTH) / sizeof(RESTING_MOTH[0]) },
};
