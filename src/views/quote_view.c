#include "quote_view.h"

#include "tui/paint.h"

static void paint(const void *state, const Screen *scr, const Rect area, const Palette *colours)
{
    (void)state;
    const uint8_t attributes = 0;
    stamp_centred(scr, area, "A quote goes here", area.rows / 2, &colours->text, nullptr, &attributes);
}

View quote_view()
{
    return (View){ .title = "Quote", .paint = paint };
}
