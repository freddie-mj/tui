#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "app.h"
#include "splash.h"
#include "tui/input.h"
#include "tui/screen.h"
#include "tui/terminal.h"

#define TICK_MS 1000 // upper limit
#define PARTIAL_KEY_MS 25 // how long to wait for the rest of a key

static volatile sig_atomic_t stop_requested = 0;
static volatile sig_atomic_t resize_requested = 0;

static void request_stop(const int signal_number)
{
    (void)signal_number;
    stop_requested = 1;
}

static void request_resize(const int signal_number)
{
    (void)signal_number;
    resize_requested = 1;
}

static int64_t now_ms()
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now); // unlike the time of day, this never jumps
    return (int64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

static int fail(const char *message)
{
    const int error = errno;
    terminal_stop();
    fprintf(stderr, "%s: %s\n", message, strerror(error));
    return 1;
}

int main() {
    int height = 0, width = 0;
    for (int tries = 0; tries < 20; tries++) {
        if (terminal_size(&height, &width) == -1) {
            perror("Could not read the terminal size");
            return 1;
        }
        if (height > 0 && width > 0) {
            break;
        }
        usleep(50 * 1000);
    }

    if (width == 0 || height == 0) {
        fprintf(stderr, "Terminal size is %d rows by %d columns, so there is nowhere to draw\n", height, width);
        return 1;
    }

    Screen screen = {0};
    if (screen_resize(&screen, height, width) == -1) {
        perror("Could not allocate the screen");
        return 1;
    }

    App app;
    app_init(&app);
    srand((unsigned)time(nullptr)); // only picks which animation plays next

    uint32_t fg = UINT32_MAX, bg = UINT32_MAX; // not real colours, so draw() always sends the first ones
    uint8_t attr = 0;

    const struct sigaction on_stop = { .sa_handler = request_stop };
    sigaction(SIGINT, &on_stop, nullptr);
    sigaction(SIGTERM, &on_stop, nullptr);
    sigaction(SIGHUP, &on_stop, nullptr);

    const struct sigaction on_resize = { .sa_handler = request_resize };
    sigaction(SIGWINCH, &on_resize, nullptr);

    if (terminal_start() == -1) {
        return fail("Could not set up the terminal");
    }

    const int64_t splash_start = now_ms();
    bool splash = true;

    char keys[64];
    int held = 0; // bytes in keys not yet turned into events

    bool running = true;
    while (running && !stop_requested) {
        if (resize_requested) {
            resize_requested = 0;
            if (terminal_size(&height, &width) == -1) {
                return fail("Could not read the terminal size");
            }
            if (height > 0 && width > 0 && screen_resize(&screen, height, width) == -1) {
                return fail("Could not resize the screen");
            }
        }

        const int64_t now = now_ms();
        const int shown_ms = (int)(now - splash_start < SPLASH_MS ? now - splash_start : SPLASH_MS);
        splash = splash && shown_ms < SPLASH_MS;
        if (!splash || shown_ms >= SPLASH_APP_MS) {
            app_update(&app, &screen, now, time(nullptr));
            app_paint(&app, &screen);
        }
        if (splash) {
            splash_paint(&screen, app.settings.theme, app.settings.mode, shown_ms);
        }
        if (draw(&screen, &fg, &bg, &attr) == -1) {
            return fail("Could not draw to the terminal");
        }

        int timeout = splash ? splash_timeout(shown_ms) : app_timeout(&app, now, TICK_MS);
        if (held > 0) {
            timeout = PARTIAL_KEY_MS;
        }

        struct pollfd waits[] = {
            { .fd = STDIN_FILENO, .events = POLLIN },
            { .fd = app.calendar_sync.fd, .events = POLLIN }, // ignored while it is -1
        };
        const int ready = poll(waits, 2, timeout);
        if (ready == -1) {
            if (errno == EINTR) {
                continue; // interrupt, which we handle ourselves!
            }
            return fail("Could not wait for input");
        }
        if (waits[1].revents != 0) {
            calendar_sync_read(&app.calendar_sync);
        }
        const bool typed = waits[0].revents != 0;
        if (!typed && (ready > 0 || held == 0)) {
            continue; // no keys, and any partial one still has time to finish
        }

        if (typed) {
            const int count = (int)read(STDIN_FILENO, keys + held, sizeof(keys) - held);
            if (count == -1) {
                if (errno == EINTR) {
                    continue;
                }
                return fail("Could not read input");
            }
            if (count == 0) {
                break; // end of file so terminal must be closed
            }
            held += count;
        }

        bool skipping = splash;
        int used = 0;
        while (used < held) {
            Event event;
            const int input_size = input_parse(keys + used, held - used, typed, &event);
            if (input_size == 0) {
                break; // wait for the rest of this key
            }
            used += input_size;

            if (event.type == EVENT_PASTE_START) {
                skipping = false; // the app has to see this, or it would take what follows for keys
            }
            if (skipping ? app_is_quit(&event) : !app_handle(&app, &event)) {
                running = false;
            }
            if (event.type != EVENT_UNKNOWN) {
                splash = false; // any key skips it, and does nothing else
            }
        }

        held -= used;
        memmove(keys, keys + used, held);
    }

    terminal_stop();
    app_free(&app);
    screen_free(&screen);
    return 0;
}
