#include "terminal.h"

#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

static const char ENTER[] = "\033[?1049h\033[?25l\033[2J\033[H\033[?2004h"; // alternate screen, hide cursor, clear, seek to top-left, mark pasted text
static const char LEAVE[] = "\033[?2004l\033[0m\033[?25h\033[?1049l"; // reset colours, show cursor, back to the normal screen

static struct termios original;
static bool active = false;

int terminal_start()
{
    if (tcgetattr(STDIN_FILENO, &original) == -1) {
        return -1;
    }

    struct termios raw = original;
    raw.c_lflag &= ~(ECHO | ICANON | ISIG | IEXTEN);
    raw.c_iflag &= ~IXON;
    raw.c_cc[VMIN] = 1;
    raw.c_cc[VTIME] = 0;

    if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw) == -1) {
        return -1;
    }
    active = true;
    atexit(terminal_stop);

    if (write(STDOUT_FILENO, ENTER, strlen(ENTER)) == -1) {
        return -1;
    }
    return 0;
}

void terminal_stop()
{
    if (!active) {
        return;
    }
    active = false;

    write(STDOUT_FILENO, LEAVE, strlen(LEAVE));
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &original);
}

int terminal_size(int *rows, int *cols)
{
    struct winsize size = {0};
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) == -1) {
        return -1;
    }
    *rows = size.ws_row;
    *cols = size.ws_col;
    return 0;
}
