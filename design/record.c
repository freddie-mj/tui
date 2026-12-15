// Plays the app's real headers and writes down every cell that changes, for themes.py to turn into
// the preview page. themes.py compiles and runs this itself.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "header.h"
#include "tui/glyphs.h"
#include "tui/paint.h"

#define COLS 100
#define TICKS 960 // two minutes, which is long enough for everything to play

static void paint(const Screen *scr, const Theme *theme, const HeaderState *state)
{
    const Palette *colours = &theme->colours[state->mode];
    const uint8_t plain = 0;
    const Rect area = screen_area(scr);
    fill(scr, area, BLK_EMPTY, &colours->text, &colours->bg, &plain);
    theme->paint_header(scr, area, colours, state);
}

static void print_changes(const Screen *scr, const Cell *before)
{
    for (int i = 0; i < scr->rows * scr->cols; i++) {
        const Cell *cell = &scr->back[i];
        if (before == nullptr || cell->ch != before[i].ch || cell->fg != before[i].fg || cell->bg != before[i].bg || cell->attr != before[i].attr) {
            printf("cell %d %u %06X %06X %d\n", i, (unsigned)cell->ch, (unsigned)cell->fg, (unsigned)cell->bg, cell->attr);
        }
    }
}

static void record(const Screen *scr, const Theme *theme, const Mode mode, const time_t time)
{
    printf("theme %s %d\n", theme->name, mode);
    Header header;
    header_init(&header);
    header_update(&header, theme, mode, false, 1, time);
    HeaderState still = header.state;
    for (int i = 0; i < theme->animation_count; i++) {
        still.plays[i].frame = theme->animations[i].rhythm == ALWAYS ? 0 : AT_REST;
    }
    paint(scr, theme, &still);
    print_changes(scr, nullptr);

    static Cell before[HEADER_ROWS * COLS];
    int frames[MAX_ANIMATIONS];
    memset(frames, -1, sizeof(frames));
    for (int tick = 0; tick < TICKS; tick++) {
        memcpy(before, scr->back, sizeof(before));
        header_update(&header, theme, mode, true, 1 + tick * TICK_LENGTH_MS, time + tick * TICK_LENGTH_MS / 1000);
        paint(scr, theme, &header.state);
        printf("tick\n");
        for (int i = 0; i < theme->animation_count; i++) {
            const int frame = header.state.plays[i].frame;
            if (theme->animations[i].rhythm != ALWAYS && frame != AT_REST && frames[i] == AT_REST) {
                printf("start %d\n", i);
            }
            frames[i] = frame;
        }
        print_changes(scr, before);
    }
}

int main()
{
    srand(5);
    Screen screen = {0};
    if (screen_resize(&screen, HEADER_ROWS, COLS) == -1) {
        return 1;
    }
    struct tm date = { .tm_year = 126, .tm_mon = 11, .tm_mday = 15, .tm_hour = 15, .tm_min = 42, .tm_isdst = -1 };
    const time_t time = mktime(&date);
    for (ThemeId id = 0; id < THEME_COUNT; id++) {
        const Theme *theme = theme_get(id);
        for (int i = 0; i < theme->animation_count; i++) {
            const Animation *animation = &theme->animations[i];
            printf("animation %d %d %d %d %d %s\n", animation->rhythm, animation->gap, animation->frames, animation->ticks, animation->only, animation->name);
        }
        for (Mode mode = 0; mode < MODE_COUNT; mode++) {
            record(&screen, theme, mode, time);
        }
    }
    screen_free(&screen);
    return 0;
}
