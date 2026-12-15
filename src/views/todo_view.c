#include "todo_view.h"

#include "tui/paint.h"

static void paint(const void *state, const Screen *scr, const Rect area, const Palette *colours)
{
    (void)state;
    const uint8_t attributes = 0;
    stamp_centred(scr, area, "Your to-dos will appear here", area.rows / 2, &colours->text, nullptr, &attributes);
}

View todo_view()
{
    return (View){ .title = "To-do", .paint = paint };
}
