#include "splash.h"

#include <string.h>

#include "theme.h"
#include "tui/paint.h"

void startup(const Screen *scr)
{
    static const char *const logo[] = {
        "##### #   # ###",
        "  #   #   #  # ",
        "  #   #   #  # ",
        "  #   #   #  # ",
        "  #    ###  ###",
    };
    const int logo_rows = sizeof(logo) / sizeof(logo[0]);
    const int logo_cols = (int)strlen(logo[0]) * ART_PIXEL_COLS;

    const Rect area = screen_area(scr);
    fill_gradient(scr, area, COL_NIGHT, COL_DUSK);

    const int top = (area.rows - (logo_rows + 3)) / 2;
    const int left = (area.cols - (logo_cols + 2)) / 2;
    stamp_art(scr, area, logo, logo_rows, top + 1, left + 1, COL_SHADOW, COL_SHADOW);
    stamp_art(scr, area, logo, logo_rows, top, left, COL_PINK, COL_GOLD);

    const uint8_t attributes = 0;
    stamp(scr, area, "a terminal-based dashboard", scr->rows - 1, scr->cols - 26, &COL_TEXT, nullptr, &attributes);
}
