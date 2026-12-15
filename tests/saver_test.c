// Checks when the screen saver starts and stops, that its clock can always be read, and who visits.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "app.h"
#include "tui/glyphs.h"
#include "tui/paint.h"
#include "visitors.h"

#define MINUTE_MS 60000LL
#define NOON 1797336000 // any moment will do

static int failures = 0;
static App app;
static Screen scr;
static int64_t now_ms = 1000;

static void expect(const bool ok, const char *what)
{
    if (!ok) {
        printf("FAIL %s\n", what);
        failures++;
    }
}

// Lets time pass, and returns whether the screen saver is showing at the end of it.
static bool after(const int64_t ms)
{
    now_ms += ms;
    app_update(&app, &scr, now_ms, NOON + now_ms / 1000);
    app_paint(&app, &scr);
    return app.saving;
}

// Returns false if the app should quit.
static bool press(const EventType type, const uint32_t ch)
{
    const bool going = app_handle(&app, &(Event){ .type = type, .ch = ch });
    after(1);
    return going;
}

static void test_idle()
{
    expect(!after(0) && !after(APP_IDLE_MS - 1), "it waits five minutes");
    expect(after(1), "then it starts");
    expect(after(90 * MINUTE_MS), "and carries on");
    expect(app_timeout(&app, now_ms, 1000) <= 250, "it keeps moving");
    expect(press(EVENT_UNKNOWN, 0) && app.saving, "a code that isn't a key doesn't wake it");

    expect(press(EVENT_CHAR, 'q') && !app.saving, "q wakes it, and doesn't quit");
    expect(!after(APP_IDLE_MS - 10), "the wait starts again from there");
    press(EVENT_TAB, 0);
    expect(!after(APP_IDLE_MS - 10), "and from every key");
    expect(after(10), "until there are none");
    const ViewId focused = app.focused;
    press(EVENT_TAB, 0);
    expect(!app.saving && app.focused == focused, "the key that wakes it does nothing else");
}

static void test_shortcut()
{
    press(EVENT_CHAR, 's');
    expect(app.saving, "s starts it");
    press(EVENT_CHAR, 's');
    expect(!app.saving, "s wakes it too");
    press(EVENT_CHAR, 's');
    expect(!press(EVENT_CTRL, 'c'), "Ctrl+C still quits");

    press(EVENT_CHAR, 's');
    press(EVENT_PASTE_START, 0);
    const Mode mode = app.settings.mode;
    press(EVENT_CHAR, 'm');
    press(EVENT_CHAR, 's');
    press(EVENT_PASTE_END, 0);
    expect(!app.saving && app.settings.mode == mode, "pasting wakes it, without pressing keys");
}

static void test_typing()
{
    app.focused = VIEW_TODO;
    press(EVENT_ENTER, 0);
    press(EVENT_CHAR, 'a');
    press(EVENT_CHAR, 's');
    expect(!app.saving && app.todo.title.length == 1, "s can be typed in a form");
    expect(!after(3 * APP_IDLE_MS), "it doesn't hide a form");
    press(EVENT_ESCAPE, 0);
    expect(!after(APP_IDLE_MS - 10) && after(20), "it starts once the form has closed");
    press(EVENT_UP, 0);
    expect(!app.saving && app.fullscreen, "it goes back to the same place");
    press(EVENT_CHAR, 's');
    expect(app.saving, "s works in a fullscreen list");
    press(EVENT_ESCAPE, 0);
    expect(!app.saving && app.fullscreen, "Escape only wakes it");
    press(EVENT_ESCAPE, 0);
}

static uint32_t pixel_at(const int pixel_row, const int col)
{
    const Cell *cell = &CELL(scr.back, &scr, col, pixel_row / 2);
    return cell->ch == BLK_FULL || (cell->ch == BLK_UPPER_HALF && pixel_row % 2 == 0) ? cell->fg : cell->bg;
}

static SaverState staying(const int seed, const int64_t elapsed_ms)
{
    return (SaverState){ .seed = seed, .elapsed_ms = elapsed_ms, .leaving_ms = SAVER_STAYING };
}

static void size_screen(const int rows, const int cols)
{
    if (screen_resize(&scr, rows, cols) == -1) {
        perror("Could not make a screen");
        exit(1);
    }
}

// Every digit's top row has sky in its first column and a stroke in its third, except 5 and 7. The minutes
// here only end in 0, and the colon is a stroke with sky under it.
static void test_reading(const int rows, const int cols)
{
    size_screen(rows, cols);
    for (int look = 0; look < THEME_COUNT * MODE_COUNT; look++) {
        bool clear = true, words = true, inside = true;
        for (int i = 0; i < 24 * 6 * 2 && inside; i++) { // twice round the clock
            const struct tm time = { .tm_hour = i / 6 % 24, .tm_min = i % 6 * 10 };
            const SaverState state = staying(look, SAVER_IN_MS + i * 9700LL);
            saver_paint(&scr, look / MODE_COUNT, look % MODE_COUNT, &state, &time, "Next in 25m");
            const Rect clock = saver_clock_area(&scr, state.elapsed_ms);
            inside = clock.row >= 0 && clock.col >= 0 && clock.row + clock.rows + 2 <= rows && clock.col + clock.cols <= cols;
            if (!inside) {
                break;
            }
            const int top = clock.row * 2;
            clear = clear && colour_contrast(pixel_at(top, clock.col), pixel_at(top, clock.col + 2)) >= 4.5
                && colour_contrast(pixel_at(top, clock.col + 28), pixel_at(top, clock.col + 30)) >= 4.5
                && colour_contrast(pixel_at(top + 6, clock.col + 16), pixel_at(top + 5, clock.col + 16)) >= 4.5;
            const Cell *cell = cell_at(&scr, screen_area(&scr), clock.row + clock.rows + 1, clock.col + clock.cols / 2);
            words = words && colour_contrast(cell->fg, cell->bg) >= 4.5;
        }
        expect(inside, "the clock stays on the screen");
        expect(clear, "the clock stands out from the sky");
        expect(words, "the words under it can be read");
    }
}

static int furthest(const uint32_t one, const uint32_t two)
{
    int most = 0;
    for (int shift = 0; shift < 24; shift += 8) {
        const int apart = abs((int)(one >> shift & 0xFF) - (int)(two >> shift & 0xFF));
        most = apart > most ? apart : most;
    }
    return most;
}

static void test_hours()
{
    for (int look = 0; look < THEME_COUNT * MODE_COUNT; look++) {
        int most = 0;
        Sky before = sky_at(&scr, look / MODE_COUNT, look % MODE_COUNT, 23 + 59 / 60.0, 0);
        for (int minute = 0; minute < 24 * 60; minute++) {
            const Sky sky = sky_at(&scr, look / MODE_COUNT, look % MODE_COUNT, minute / 60.0, 0);
            for (int i = 0; i < 3; i++) {
                const int moved = furthest(before.colours.shades[i], sky.colours.shades[i]);
                most = moved > most ? moved : most;
            }
            before = sky;
        }
        expect(most > 0 && most <= 2, "the sky changes with the hour, too slowly to notice");
    }
}

static void test_visits()
{
    for (int seed = 0; seed < 20; seed++) {
        int seen[VISITOR_COUNT] = {0}, last = -1;
        int64_t last_start = -1;
        bool here = false, spaced = true, varied = true, whole = true;
        for (int64_t ms = 0; ms < 120 * MINUTE_MS; ms += 50) {
            Visit visit;
            const bool was_here = here;
            here = visit_at(seed, ms, &visit);
            if (here && !was_here) {
                spaced = spaced && (last_start == -1 ? ms <= 40000 : ms - last_start >= 59000 && ms - last_start <= 121000);
                varied = varied && (int)visit.visitor != last;
                whole = whole && visit.ms < 50;
                seen[visit.visitor]++;
                last = (int)visit.visitor;
                last_start = ms;
            }
        }
        bool everyone = true;
        for (int i = 0; i < VISITOR_COUNT; i++) {
            everyone = everyone && seen[i] >= 10;
        }
        expect(spaced, "a visit every minute or two");
        expect(varied, "never the same one twice running");
        expect(whole, "each from its beginning");
        expect(everyone, "they all get a turn");
    }
}

// Seeds have different visitors at the same moment, so anything that differs near the clock is a visitor in its way.
static void test_visitors_keep_clear(const int rows, const int cols)
{
    size_screen(rows, cols);
    const size_t size = sizeof(Cell) * (size_t)(rows * cols);
    Cell *quiet = malloc(size);
    const struct tm time = { .tm_hour = 11, .tm_min = 11 };
    bool clear = true;
    int shown[VISITOR_COUNT] = {0};
    for (int64_t ms = 2000; ms < 27 * MINUTE_MS; ms += 370) { // long enough for every position of the clock
        Visit visit;
        int empty = -1;
        for (int seed = 1; seed < 200 && empty == -1; seed++) {
            Visit other;
            empty = visit_at(seed, ms, &other) ? -1 : seed;
        }
        if (!visit_at(0, ms, &visit) || empty == -1) {
            continue;
        }
        const SaverState without = staying(empty, ms), with = staying(0, ms);
        saver_paint(&scr, 0, 0, &without, &time, "Next in 25m");
        memcpy(quiet, scr.back, size);
        saver_paint(&scr, 0, 0, &with, &time, "Next in 25m");
        shown[visit.visitor] += memcmp(quiet, scr.back, size) != 0;
        const Rect clock = saver_clock_area(&scr, ms);
        for (int row = clock.row; row < clock.row + clock.rows + 2; row++) {
            clear = clear && memcmp(&quiet[row * cols + clock.col], &CELL(scr.back, &scr, clock.col, row), sizeof(Cell) * (size_t)clock.cols) == 0;
        }
    }
    free(quiet);
    expect(clear, "visitors keep clear of the clock");
    for (int i = 0; i < VISITOR_COUNT; i++) {
        expect(shown[i] > 0, "each visitor can be seen");
    }
}

static void add_event(const int64_t start)
{
    char id[CALENDAR_ID_BYTES];
    const EventFields fields = { .title = "Tea", .place = "", .start = start, .end = start + 600 };
    expect(calendar_add(&fields, id), "an event can be added");
    app.calendar.syncs_seen = -1; // so that it loads
    after(1);
}

static void test_event()
{
    press(EVENT_CHAR, 's');
    const int64_t start = NOON + now_ms / 1000 + 20 * 60;
    add_event(start);
    expect(after((start - NOON) * 1000 - now_ms - (APP_EVENT_SOON + 5) * 1000), "it stays until an event is close");
    expect(after(5 * 1000) && after(62) && app.saver.leaving_ms != SAVER_STAYING, "then begins to fade");
    expect(app_timeout(&app, now_ms, 1000) <= 62, "smoothly");
    expect(after(SAVER_GONE_MS) && !after(SAVER_LEAVE_MS - SAVER_GONE_MS), "back to the app");
    expect(!after(4 * MINUTE_MS), "which stays until the event starts");
    after(2 * MINUTE_MS);
    expect(after(1), "then it can come back");
    press(EVENT_UP, 0);

    add_event(NOON + now_ms / 1000 + 4 * 60);
    press(EVENT_CHAR, 's');
    expect(after(3 * MINUTE_MS), "asking for it just before an event keeps it");
    press(EVENT_UP, 0);
}

static void test_tiny()
{
    static constexpr int SIZES[][2] = { { 1, 1 }, { 1, 80 }, { 3, 4 }, { 5, 20 }, { 6, 33 } };
    const struct tm time = { .tm_hour = 23, .tm_min = 59 };
    for (size_t i = 0; i < sizeof(SIZES) / sizeof(SIZES[0]); i++) {
        screen_resize(&scr, SIZES[i][0], SIZES[i][1]);
        for (int64_t ms = 0; ms < 30 * MINUTE_MS; ms += 9700) {
            const SaverState state = staying(0, ms);
            saver_paint(&scr, 0, 0, &state, &time, "Next in 25m"); // the sanitizers catch anything out of bounds
        }
    }
}

int main()
{
    char folder[] = "/tmp/saver_test.XXXXXX", command[64];
    if (mkdtemp(folder) == nullptr || screen_resize(&scr, 30, 100) == -1) {
        perror("Could not get ready");
        return 1;
    }
    setenv("XDG_DATA_HOME", folder, 1);
    setenv("XDG_CONFIG_HOME", folder, 1);
    app_init(&app);
    while (app.calendar_sync.fd != -1) { // with nobody signed in, this soon gives up
        calendar_sync_read(&app.calendar_sync);
    }
    test_idle();
    test_shortcut();
    test_typing();
    test_event();
    app.calendar_sync.again = false;
    while (app.calendar_sync.fd != -1) {
        calendar_sync_read(&app.calendar_sync);
    }
    app_free(&app);
    test_reading(30, 100);
    test_reading(24, 80);
    test_reading(60, 220);
    test_reading(18, 64);
    test_hours();
    test_visits();
    test_visitors_keep_clear(18, 64);
    test_visitors_keep_clear(24, 80);
    test_visitors_keep_clear(23, 100);
    test_visitors_keep_clear(45, 160);
    test_tiny();
    screen_free(&scr);

    snprintf(command, sizeof(command), "rm -r '%s'", folder);
    system(command);
    printf(failures == 0 ? "All good\n" : "%d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
