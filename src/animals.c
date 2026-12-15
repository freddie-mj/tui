#include "animals.h"

#include "themes/themes.h"
#include "tui/paint.h"

typedef struct {
    uint32_t body, eye;
} CatColours;

static const CatColours CAT_COLOURS[THEME_COUNT][MODE_COUNT] = {
    [THEME_AFTERGLOW] = { [MODE_DARK] = { 0x17162B, 0xF0C274 }, [MODE_LIGHT] = { 0x4A3F66, 0xFFD9A0 } },
    [THEME_EPHEMERIS] = { [MODE_DARK] = { 0x1B181F, 0xEDBF78 }, [MODE_LIGHT] = { 0x4B3F52, 0xF3D08A } },
};

static const char *const WALK[][WALK_PIXEL_ROWS] = {
    { "#.#.......#", "###.......#", "o##########", "##########.", ".###...###.", ".#.#...#.#." },
    { "#.#......#.", "###......#.", "o#########.", "##########.", "..##...##..", "..##...##.." },
};

// Which column of the art is at x, counting in drawn cells.
static int art_col(const AnimalPose pose, const int x, const int cols)
{
    return pose.flipped ? cols - 1 - x / pose.size : x / pose.size;
}

void stamp_owl(const Screen *scr, const Mode mode, const AnimalPose pose)
{
    for (int y = 0; y < OWL_PIXEL_ROWS * pose.size; y++) {
        for (int x = 0; x < ANIMAL_COLS * pose.size; x++) {
            uint32_t colour;
            if (owl_pixel(mode, pose.blinking, y / pose.size, art_col(pose, x, ANIMAL_COLS), &colour)) {
                stamp_pixel(scr, screen_area(scr), pose.pixel_row + y, pose.col + x, colour);
            }
        }
    }
}

static void stamp_cat_part(const Screen *scr, const CatColours *colours, const char part, const int pixel_row, const int col)
{
    if (part != '.') {
        stamp_pixel(scr, screen_area(scr), pixel_row, col, part == 'o' ? colours->eye : colours->body);
    }
}

void stamp_cat(const Screen *scr, const ThemeId theme, const Mode mode, const AnimalPose pose)
{
    for (int y = 0; y < CAT_PIXEL_ROWS * pose.size; y++) {
        for (int x = 0; x < ANIMAL_COLS * pose.size; x++) {
            const char part = cat_pixel(pose.blinking, y / pose.size, art_col(pose, x, ANIMAL_COLS));
            stamp_cat_part(scr, &CAT_COLOURS[theme][mode], part, pose.pixel_row + y, pose.col + x);
        }
    }
}

void stamp_walking_cat(const Screen *scr, const ThemeId theme, const Mode mode, const AnimalPose pose, const int step)
{
    for (int y = 0; y < WALK_PIXEL_ROWS * pose.size; y++) {
        for (int x = 0; x < WALK_COLS * pose.size; x++) {
            const char part = WALK[step % 2][y / pose.size][art_col(pose, x, WALK_COLS)];
            stamp_cat_part(scr, &CAT_COLOURS[theme][mode], part, pose.pixel_row + y, pose.col + x);
        }
    }
}
