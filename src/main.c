#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "splash.h"
#include "tui/screen.h"
#include "tui/terminal.h"

#define TICK_MS 1000 // upper limit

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

        startup(&screen);
        if (draw(&screen, &fg, &bg, &attr) == -1) {
            return fail("Could not draw to the terminal");
        }

        struct pollfd input = { .fd = STDIN_FILENO, .events = POLLIN };
        const int ready = poll(&input, 1, TICK_MS);
        if (ready == -1) {
            if (errno == EINTR) {
                continue; // interrupt, which we handle ourselves!
            }
            return fail("Could not wait for input");
        }
        if (ready == 0) {
            continue;
        }

        char key;
        const ssize_t count = read(STDIN_FILENO, &key, 1);
        if (count == -1 && errno != EINTR) {
            return fail("Could not read input");
        }
        if (count == 0 || (count == 1 && (key == 'q' || key == 3))) { // 3 is Ctrl-C
            running = false;
        }
    }

    terminal_stop();
    screen_free(&screen);
    return 0;
}
