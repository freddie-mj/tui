#include <stdio.h>
#include <unistd.h>

#include "tui/screen.h"

int main()
{
    Screen screen = {0};
    if (screen_resize(&screen, 24, 80) == -1) {
        perror("Could not allocate the screen");
        return 1;
    }
    const uint32_t text = 0xF4E9FF, night = 0x0B1030;
    for (int i = 0; i < screen.rows * screen.cols; i++) {
        screen.back[i] = (Cell){ .ch = '#', .fg = text, .bg = night };
    }

    uint32_t fg = UINT32_MAX, bg = UINT32_MAX; // not real colours, so draw() always sends the first ones
    uint8_t attr = 0;
    if (draw(&screen, &fg, &bg, &attr) == -1) {
        perror("Could not draw to the terminal");
        return 1;
    }
    sleep(3);
    screen_free(&screen);
    return 0;
}
