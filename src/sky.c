#include "sky.h"

#include <math.h>

#include "tui/glyphs.h"
#include "tui/paint.h"

typedef enum { NIGHT, DAWN, DAY, DUSK, DAY_PART_COUNT } DayPart;

typedef struct {
    uint32_t shades[DAY_PART_COUNT][3];
    uint32_t star, ink;
} Look;

static const Look LOOKS[THEME_COUNT][MODE_COUNT] = {
    [THEME_AFTERGLOW] = {
        [MODE_DARK] = {
            .shades = {
                [NIGHT] = { 0x100F26, 0x291F52, 0x4F3A7C }, [DAWN] = { 0x1E2045, 0x5A3A68, 0xA65C68 },
                [DAY]   = { 0x1B2348, 0x36406F, 0x70608F }, [DUSK] = { 0x17162B, 0x43295A, 0x9A4A78 },
            },
            .star = 0xFFF3DC, .ink = 0xFFE9C8,
        },
        [MODE_LIGHT] = {
            .shades = {
                [NIGHT] = { 0xB9B8E4, 0xCBC3EA, 0xDDCDEA }, [DAWN] = { 0xC9D0F0, 0xF0D2DC, 0xFCD9B4 },
                [DAY]   = { 0xBFD6F2, 0xD9DDF2, 0xF3E2E4 }, [DUSK] = { 0xCBC2EA, 0xE6CBE0, 0xF9CDB8 },
            },
            .star = 0xFFFFFF, .ink = 0x4A3F86,
        },
    },
    [THEME_EPHEMERIS] = {
        [MODE_DARK] = {
            .shades = {
                [NIGHT] = { 0x131219, 0x28243A, 0x4B4163 }, [DAWN] = { 0x201E2B, 0x4A3A4E, 0x86625F },
                [DAY]   = { 0x1C2029, 0x363C50, 0x626078 }, [DUSK] = { 0x1B181F, 0x3A3049, 0x75546F },
            },
            .star = 0xF7EBD0, .ink = 0xF3DFBC,
        },
        [MODE_LIGHT] = {
            .shades = {
                [NIGHT] = { 0xC6C1DC, 0xD5CDE0, 0xE3D8E0 }, [DAWN] = { 0xD6D5E6, 0xF0DCD4, 0xF8DDB0 },
                [DAY]   = { 0xD0DBE6, 0xE4E4E4, 0xF3EAD8 }, [DUSK] = { 0xD6CCE0, 0xE9DAD8, 0xF5DDBE },
            },
            .star = 0xFFFFFF, .ink = 0x4F3F94,
        },
    },
};

// It is exactly these colours at these hours, and changes slowly in between.
static constexpr struct { double hour; DayPart part; } HOURS[] = {
    { 4, NIGHT }, { 7, DAWN }, { 10, DAY }, { 16, DAY }, { SKY_DUSK, DUSK }, { 22, NIGHT }, { 24 + 4, NIGHT },
};

#define STEPS 22 // few enough that the edges between shades show, and can be seen to ripple

typedef struct {
    int down, across; // in hundredths of the screen
    double speed;     // of its twinkling, in turns a second
    bool bright;
} Star;

static const Star STARS[] = {
    { 7, 34, .62, false }, { 12, 52, .46, true }, { 5, 71, .74, false }, { 18, 88, .58, true }, { 26, 63, .82, false }, { 24, 27, .54, false },
    { 33, 80, .68, false }, { 41, 12, .50, true }, { 46, 93, .78, false }, { 55, 22, .66, false }, { 60, 77, .44, true }, { 68, 6, .72, false },
    { 73, 41, .56, false }, { 80, 18, .48, true }, { 84, 60, .70, false }, { 93, 33, .60, false },
};
#define COUNT(array) (int)(sizeof(array) / sizeof((array)[0]))

Sky sky_at(const Screen *scr, const ThemeId theme, const Mode mode, const double hour, const double seconds)
{
    const Look *look = &LOOKS[theme][mode];
    Sky sky = { .scr = scr, .colours = { .star = look->star, .ink = look->ink }, .seconds = seconds };
    const double time = hour < HOURS[0].hour ? hour + 24 : hour;
    int next = 1;
    while (next < COUNT(HOURS) - 1 && time >= HOURS[next].hour) {
        next++;
    }
    const double part = (time - HOURS[next - 1].hour) / (HOURS[next].hour - HOURS[next - 1].hour);
    for (int i = 0; i < 3; i++) {
        sky.colours.shades[i] = blend_colour(look->shades[HOURS[next - 1].part][i], look->shades[HOURS[next].part][i], part);
    }
    return sky;
}

// Two slow swells going opposite ways push the gradient up and down, so they never line up the same way twice.
uint32_t sky_colour(const Sky *sky, const int pixel_row, const int col)
{
    const double swell = 0.060 * sin(col * 0.075 + pixel_row * 0.06 + sky->seconds * 1.5)
        + 0.045 * sin(col * 0.041 - pixel_row * 0.03 - sky->seconds * 1.1 + 2);
    const double down = (pixel_row + 0.5) / (sky->scr->rows * 2) + swell;
    const double shade = round(fmin(1, fmax(0, down)) * STEPS) / STEPS;
    const uint32_t *shades = sky->colours.shades;
    return shade < 0.5 ? blend_colour(shades[0], shades[1], shade * 2) : blend_colour(shades[1], shades[2], shade * 2 - 1);
}

static void paint_stars(const Sky *sky)
{
    const uint8_t plain = 0;
    for (int i = 0; i < COUNT(STARS); i++) {
        const int row = sky->scr->rows * STARS[i].down / 100, col = sky->scr->cols * STARS[i].across / 100;
        const double glow = 0.5 + 0.5 * sin(2 * M_PI * STARS[i].speed * sky->seconds + i * 2.4);
        const char *shape = glow < 0.45 ? "·" : STARS[i].bright && glow > 0.8 ? "✦" : "⋆";
        const uint32_t colour = blend_colour(sky_colour(sky, row * 2, col), sky->colours.star, 0.2 + 0.8 * glow);
        stamp(sky->scr, screen_area(sky->scr), shape, row, col, &colour, nullptr, &plain);
    }
}

void sky_paint(const Sky *sky)
{
    for (int row = 0; row < sky->scr->rows; row++) {
        for (int col = 0; col < sky->scr->cols; col++) {
            const uint32_t top = sky_colour(sky, row * 2, col), bottom = sky_colour(sky, row * 2 + 1, col);
            CELL(sky->scr->back, sky->scr, col, row) = (Cell){ .ch = top == bottom ? BLK_EMPTY : BLK_UPPER_HALF, .fg = top, .bg = bottom };
        }
    }
    paint_stars(sky);
}

void sky_stamp(const Sky *sky, const char *const *art, const int art_rows, const int pixel_row, const int col, const double shown)
{
    for (int y = 0; y < art_rows; y++) {
        for (int x = 0; art[y][x] != '\0'; x++) {
            if (art[y][x] == '#') {
                const uint32_t colour = blend_colour(sky_colour(sky, pixel_row + y, col + x), sky->colours.ink, shown);
                stamp_pixel(sky->scr, screen_area(sky->scr), pixel_row + y, col + x, colour);
            }
        }
    }
}

void sky_write(const Sky *sky, const char *text, const int row, const int nudge, const uint32_t colour, const double shown)
{
    const int cells = text_cells(text), left = (sky->scr->cols - cells) / 2 + nudge;
    if (left < 0 || left + cells > sky->scr->cols) {
        return;
    }
    const uint32_t faded = blend_colour(sky_colour(sky, row * 2, sky->scr->cols / 2), colour, shown);
    const uint8_t plain = 0;
    stamp(sky->scr, screen_area(sky->scr), text, row, left, &faded, nullptr, &plain);
}
