// Checks every theme's animations: that there are enough, that their timing never falls into step,
// and that each one really plays as often as it says.

#include <stdio.h>
#include <stdlib.h>

#include "header.h"

#define FEWEST 10
#define LONGEST_GAP 120 // seconds
#define HOURS 24
#define NOON 1797336000 // any moment will do

static int failures = 0;

static void expect(const bool ok, const Theme *theme, const char *animation, const char *problem)
{
    if (!ok) {
        printf("FAIL %s, %s: %s\n", theme->name, animation, problem);
        failures++;
    }
}

static int common_factor(const int a, const int b)
{
    return b == 0 ? a : common_factor(b, a % b);
}

static bool plays_in(const Animation *animation, const Mode mode)
{
    return animation->only == ANY_MODE || (animation->only == ONLY_DARK) == (mode == MODE_DARK);
}

// How many ticks between one change or showing and the next, or 0 if that isn't fixed.
static int fixed_ticks(const Animation *animation)
{
    return animation->rhythm == ALWAYS ? animation->ticks : animation->rhythm == REGULAR ? animation->gap : 0;
}

static double gap_seconds(const Animation *animation)
{
    const int ticks = fixed_ticks(animation);
    return ticks > 0 ? ticks * TICK_LENGTH_MS / 1000.0 : animation->gap;
}

static void check_timing(const Theme *theme)
{
    for (int i = 0; i < theme->animation_count; i++) {
        const Animation *one = &theme->animations[i];
        if (one->rhythm == ONCE) {
            continue;
        }
        expect(gap_seconds(one) <= LONGEST_GAP, theme, one->name, "plays less than once every 2 minutes");
        if (one->rhythm == REGULAR) {
            expect(one->frames * one->ticks < one->gap, theme, one->name, "isn't finished when it is due again");
        }
        for (int j = 0; j < i; j++) {
            const int a = fixed_ticks(one), b = fixed_ticks(&theme->animations[j]);
            expect(a == 0 || b == 0 || common_factor(a, b) == 1, theme, one->name, "has a gap that isn't coprime with another's");
        }
    }
    for (Mode mode = 0; mode < MODE_COUNT; mode++) {
        int count = 0;
        for (int i = 0; i < theme->animation_count; i++) {
            count += theme->animations[i].rhythm != ONCE && plays_in(&theme->animations[i], mode);
        }
        expect(count >= FEWEST, theme, mode == MODE_DARK ? "dark" : "light", "has too few animations");
    }
}

// Runs the real header for a day and counts how often each animation starts.
static void check_a_day(const Theme *theme, const Mode mode)
{
    int starts[MAX_ANIMATIONS] = {0}, before[MAX_ANIMATIONS];
    Header header;
    header_init(&header);
    const int64_t ticks = HOURS * 3600 * 1000LL / TICK_LENGTH_MS;
    int64_t quiet = 0, longest_quiet = 0;
    for (int64_t tick = 0; tick < ticks; tick++) {
        const int64_t now_ms = 1 + tick * TICK_LENGTH_MS;
        header_update(&header, theme, mode, true, now_ms, NOON); // the time stays put, so midnight never comes
        quiet++;
        for (int i = 0; i < theme->animation_count; i++) {
            const int frame = header.state.plays[i].frame;
            if (tick > 0 && frame != before[i]) {
                quiet = 0;
                starts[i] += before[i] == AT_REST;
            }
            before[i] = frame;
        }
        longest_quiet = quiet > longest_quiet ? quiet : longest_quiet;
    }

    for (int i = 0; i < theme->animation_count; i++) {
        const Animation *animation = &theme->animations[i];
        if (animation->rhythm == ALWAYS || animation->rhythm == ONCE) {
            continue;
        }
        if (!plays_in(animation, mode)) {
            expect(starts[i] == 0, theme, animation->name, "plays in the wrong mode");
            continue;
        }
        const double measured = HOURS * 3600.0 / (starts[i] > 0 ? starts[i] : 1), stated = gap_seconds(animation);
        expect(measured > stated * 0.95 && measured < stated * 1.05, theme, animation->name, "doesn't play as often as it says");
        printf("%-10s %-5s %-16s every %5.1f s, meant to be %5.1f s\n", theme->name, mode == MODE_DARK ? "dark" : "light", animation->name, measured, stated);
    }
    printf("%-10s %-5s longest time with nothing moving: %.2f s\n", theme->name, mode == MODE_DARK ? "dark" : "light", longest_quiet * TICK_LENGTH_MS / 1000.0);
    expect(longest_quiet * TICK_LENGTH_MS <= 1000, theme, "everything", "is still for more than a second");
}

int main()
{
    srand(1);
    for (ThemeId id = 0; id < THEME_COUNT; id++) {
        check_timing(theme_get(id));
        for (Mode mode = 0; mode < MODE_COUNT; mode++) {
            check_a_day(theme_get(id), mode);
        }
    }
    printf(failures == 0 ? "All good\n" : "%d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
