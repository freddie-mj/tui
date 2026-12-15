#include "app.h"

#include <stdio.h>

#include "tui/glyphs.h"
#include "tui/paint.h"
#include "views/calendar_agenda.h"
#include "views/quote_view.h"

// The header is the first thing to go when space is short.
#define HEADER_MIN_ROWS 28
#define HEADER_MIN_COLS 64
#define FOOTER_ROWS 1

static void update_saver(App *app, int64_t now_ms);
static void paint_app(const App *app, const Screen *scr);
static bool header_fits(const Screen *scr);
static const Palette *palette(const App *app);
static Rect view_area(ViewId id, Rect whole);
static void paint_view(const App *app, ViewId id, const Screen *scr, Rect area);
static void paint_footer(const App *app, const Screen *scr, Rect area);
static bool start_saver(App *app, const Event *event);
static bool change_look(App *app, const Event *event);
static void move_focus(App *app, const Event *event);
static bool pasted_text(const Event *event, Event *pasted);

void app_init(App *app)
{
    *app = (App){ .focused = VIEW_TODO, .used = true, .settings = settings_load() };
    todo_view_init(&app->todo);
    quotes_load(&app->quotes);
    calendar_sync_start(&app->calendar_sync);
    calendar_view_init(&app->calendar, &app->calendar_sync);
    header_init(&app->header);
    app->views[VIEW_TODO] = todo_view(&app->todo);
    app->views[VIEW_QUOTE] = quote_view(&app->quotes);
    app->views[VIEW_CALENDAR] = calendar_view(&app->calendar);
}

void app_free(App *app)
{
    todo_view_free(&app->todo);
    quotes_free(&app->quotes);
    calendar_view_free(&app->calendar);
    calendar_sync_free(&app->calendar_sync);
}

void app_update(App *app, const Screen *scr, const int64_t now_ms, const time_t time)
{
    update_saver(app, now_ms);
    const bool hidden = app->saving && app->saver.leaving_ms < SAVER_GONE_MS;
    const bool visible = !app->fullscreen && !hidden && header_fits(scr);
    header_update(&app->header, theme_get(app->settings.theme), app->settings.mode, visible, now_ms, time);
    todo_view_update(&app->todo, day_from_tm(&app->header.state.now), scr->rows);
    calendar_sync_update(&app->calendar_sync, now_ms);
    calendar_view_update(&app->calendar, time, scr->rows);
}

// When the next event starts, if that is soon, or 0.
static int64_t event_soon(const App *app)
{
    char words[WORDS_BYTES];
    const int next = agenda_next(&app->calendar, words);
    const int64_t start = next == -1 ? 0 : agenda_event(&app->calendar, next)->fields.start;
    return start - app->calendar.time <= APP_EVENT_SOON ? start : 0;
}

static void update_saver(App *app, const int64_t now_ms)
{
    if (app->used) {
        app->used_ms = now_ms;
        app->used = false;
    }
    // Something half typed, or a question, would be hidden. Those wait until you come back to them
    const bool busy = app->fullscreen && ((app->focused == VIEW_TODO && app->todo.mode != LIST_BROWSING)
        || (app->focused == VIEW_CALENDAR && app->calendar.mode != LIST_BROWSING));
    const int64_t soon = event_soon(app); // it stays away until that has started, unless asked for
    if (!app->saving && (app->saver_due || (!busy && soon == 0 && now_ms - app->used_ms >= APP_IDLE_MS))) {
        app->saving = true;
        app->saver_start_ms = now_ms;
        app->saver_leave_ms = -1;
        app->saver_event = soon;
        app->saver.seed = (int)(now_ms % 100000);
    }
    app->saver_due = false;
    if (!app->saving) {
        return;
    }

    app->saver.elapsed_ms = now_ms - app->saver_start_ms;
    if (app->saver_leave_ms == -1 && soon != 0 && soon != app->saver_event && app->saver.elapsed_ms >= SAVER_IN_MS) {
        app->saver_leave_ms = now_ms;
    }
    app->saver.leaving_ms = app->saver_leave_ms == -1 ? SAVER_STAYING : now_ms - app->saver_leave_ms;
    app->saving = app->saver.leaving_ms < SAVER_LEAVE_MS;
}

int app_timeout(const App *app, const int64_t now_ms, const int limit)
{
    if (app->saving) {
        const int wait = saver_timeout(&app->saver);
        return wait < limit ? wait : limit;
    }
    return header_timeout(&app->header, now_ms, limit);
}

void app_paint(const App *app, const Screen *scr)
{
    if (!app->saving || saver_shows_app(&app->saver)) {
        paint_app(app, scr);
    }
    if (app->saving) {
        char words[SAVER_WORDS_BYTES] = "";
        static_assert(SAVER_WORDS_BYTES >= WORDS_BYTES);
        agenda_next(&app->calendar, words); // not which event, as anyone might be looking
        saver_paint(scr, app->settings.theme, app->settings.mode, &app->saver, &app->header.state.now, words);
    }
}

static void paint_app(const App *app, const Screen *scr)
{
    const Rect whole = screen_area(scr);
    const Palette *colours = palette(app);
    const uint8_t attributes = 0;
    fill(scr, whole, BLK_EMPTY, &colours->text, &colours->bg, &attributes);

    if (app->fullscreen) {
        paint_view(app, app->focused, scr, whole);
        return;
    }

    Rect body = whole;
    body.rows -= FOOTER_ROWS;
    if (header_fits(scr)) {
        const Rect top = { .rows = HEADER_ROWS, .cols = whole.cols };
        theme_get(app->settings.theme)->paint_header(scr, top, colours, &app->header.state);
        body.row += HEADER_ROWS;
        body.rows -= HEADER_ROWS;
    }
    for (ViewId id = 0; id < VIEW_COUNT; id++) {
        paint_view(app, id, scr, view_area(id, body));
    }
    paint_footer(app, scr, (Rect){ .row = whole.rows - FOOTER_ROWS, .rows = FOOTER_ROWS, .cols = whole.cols });
}

bool app_handle(App *app, const Event *event)
{
    if (event->type == EVENT_UNKNOWN) {
        return true; // perhaps not even a key
    }
    app->used = true;
    if (app->saving || app->saver_due) {
        app->saving = app->saver_due = false;
        app->pasting = event->type == EVENT_PASTE_START;
        return !(event->type == EVENT_CTRL && event->ch == 'c'); // any other key only wakes it, even q
    }
    if (event->type == EVENT_PASTE_START || event->type == EVENT_PASTE_END) {
        app->pasting = event->type == EVENT_PASTE_START;
        return true;
    }
    Event pasted;
    if (app->pasting) {
        if (!pasted_text(event, &pasted)) {
            return true;
        }
        event = &pasted;
    }

    if (!app->fullscreen) {
        if (!start_saver(app, event) && !change_look(app, event)) {
            move_focus(app, event);
        }
        return !app_is_quit(event);
    }

    // Ctrl-C always quits, but the view gets first refusal on everything else, so 'q' can be typed
    const bool ctrl_c = event->type == EVENT_CTRL && event->ch == 'c';
    const View *view = &app->views[app->focused];
    if (!ctrl_c && view->handle != nullptr && view->handle(view->state, event)) {
        return true;
    }
    if (event->type == EVENT_ESCAPE) {
        app->fullscreen = false;
        if (view->leave != nullptr) {
            view->leave(view->state);
        }
    }
    if (!start_saver(app, event)) {
        change_look(app, event);
    }
    return !app_is_quit(event);
}

// Pasted text must never act as keys, or a second line could edit or delete something.
// New lines and tabs become spaces, and anything else that isn't a character is dropped.
static bool pasted_text(const Event *event, Event *pasted)
{
    const bool gap = event->type == EVENT_ENTER || event->type == EVENT_TAB;
    *pasted = (Event){ .type = EVENT_PASTED_CHAR, .ch = gap ? ' ' : event->ch };
    return gap || event->type == EVENT_CHAR;
}

bool app_is_quit(const Event *event)
{
    return (event->type == EVENT_CHAR && event->ch == 'q') || (event->type == EVENT_CTRL && event->ch == 'c');
}

static bool header_fits(const Screen *scr)
{
    return scr->rows >= HEADER_MIN_ROWS && scr->cols >= HEADER_MIN_COLS;
}

static const Palette *palette(const App *app)
{
    return &theme_get(app->settings.theme)->colours[app->settings.mode];
}

// To-do and quote share the top, with the calendar below. One column is left at each side and two in the middle.
static Rect view_area(const ViewId id, const Rect whole)
{
    const int top_rows = whole.rows * 11 / 25; // a bit less than half, because a calendar needs the height
    const int left_cols = (whole.cols - 4) / 2;

    switch (id) {
        case VIEW_TODO:
            return (Rect){ .row = whole.row, .col = whole.col + 1, .rows = top_rows, .cols = left_cols };
        case VIEW_QUOTE:
            return (Rect){ .row = whole.row, .col = whole.col + left_cols + 3, .rows = top_rows, .cols = whole.cols - left_cols - 4 };
        case VIEW_CALENDAR:
            return (Rect){ .row = whole.row + top_rows, .col = whole.col + 1, .rows = whole.rows - top_rows, .cols = whole.cols - 2 };
        default:
            return (Rect){0};
    }
}

// Both styles use the same cells, so nothing inside moves when the theme changes. Where one has
// its top and bottom borders, the other has the title on its own and a gap.
static void paint_view(const App *app, const ViewId id, const Screen *scr, const Rect area)
{
    const View *view = &app->views[id];
    const Palette *colours = palette(app);
    const bool bordered = theme_get(app->settings.theme)->panels == PANEL_BORDER;
    const bool focused = id == app->focused;
    const uint32_t *title_colour = focused ? &colours->gold : &colours->text;
    const uint8_t plain = 0;
    const uint8_t title_attributes = focused || !bordered ? ATTR_BOLD : 0;

    if (bordered) {
        stamp_box(scr, area, focused ? colours->gold : colours->line);
    } else {
        const Rect panel = { .row = area.row, .col = area.col, .rows = area.rows - 1, .cols = area.cols };
        fill(scr, panel, BLK_EMPTY, &colours->text, focused ? &colours->raised : &colours->panel, &plain);
        if (focused) {
            const Rect edge = { .row = panel.row, .col = panel.col, .rows = panel.rows, .cols = 1 };
            fill(scr, edge, BLK_LEFT_HALF, &colours->gold, &colours->raised, &plain);
        }
    }

    // leave the corners alone
    const Rect edges = { .row = area.row, .col = area.col + 1, .rows = area.rows, .cols = area.cols - 2 };
    const int title_cells = text_cells(view->title);
    stamp(scr, edges, " ", 0, 1, title_colour, nullptr, &plain);
    stamp(scr, edges, view->title, 0, 2, title_colour, nullptr, &title_attributes);
    stamp(scr, edges, " ", 0, 2 + title_cells, title_colour, nullptr, &plain);

    char note[64] = "";
    if (view->note != nullptr) {
        view->note(view->state, note, sizeof(note));
    }
    if (note[0] != '\0') {
        const int col = edges.cols - text_cells(note) - 2;
        stamp(scr, edges, " ", 0, col - 1, &colours->muted, nullptr, &plain);
        stamp(scr, edges, note, 0, col, &colours->muted, nullptr, &plain);
        stamp(scr, edges, " ", 0, col + text_cells(note), &colours->muted, nullptr, &plain);
    }

    // the footer already says how to open a panel, so only fullscreen always needs a hint
    if (focused && (bordered || app->fullscreen)) {
        char hint[32] = " Enter open ";
        if (app->fullscreen) {
            snprintf(hint, sizeof(hint), " Esc %s ", view->escape_does != nullptr ? view->escape_does(view->state) : "back");
        }
        stamp(scr, edges, hint, area.rows - 1, edges.cols - text_cells(hint) - 1, &colours->gold, nullptr, &plain);
    }

    const Rect inside = { .row = area.row + 1, .col = area.col + 1, .rows = area.rows - 2, .cols = area.cols - 2 };
    if (app->fullscreen && view->paint_full != nullptr) {
        view->paint_full(view->state, scr, inside, theme_get(app->settings.theme), colours);
    } else {
        view->paint(view->state, scr, inside, colours);
    }
}

static void paint_footer(const App *app, const Screen *scr, const Rect area)
{
    const Palette *colours = palette(app);
    const char *const hints[][2] = {
        { "Tab", "move" },
        { "Enter", "open" },
        { "t", "theme" },
        { "m", app->settings.mode == MODE_DARK ? "light" : "dark" },
        { "s", "saver" },
        { "q", "quit" },
    };
    const uint8_t plain = 0, bold = ATTR_BOLD;

    int col = 4;
    for (size_t i = 0; i < sizeof(hints) / sizeof(hints[0]); i++) {
        stamp(scr, area, hints[i][0], 0, col, &colours->text, nullptr, &bold);
        col += text_cells(hints[i][0]) + 1;
        stamp(scr, area, hints[i][1], 0, col, &colours->muted, nullptr, &plain);
        col += text_cells(hints[i][1]) + 3;
    }
}

// Returns true if the event asked for the screen saver.
static bool start_saver(App *app, const Event *event)
{
    if (event->type != EVENT_CHAR || event->ch != 's') {
        return false;
    }
    app->saver_due = true;
    return true;
}

// Returns true if the event switched the theme or its mode.
static bool change_look(App *app, const Event *event)
{
    if (event->type != EVENT_CHAR) {
        return false;
    }
    if (event->ch == 't') {
        app->settings.theme = (app->settings.theme + 1) % THEME_COUNT;
        app->header.entering = true;
    } else if (event->ch == 'm') {
        app->settings.mode = (app->settings.mode + 1) % MODE_COUNT;
    } else {
        return false;
    }
    settings_save(&app->settings);
    return true;
}

static void move_focus(App *app, const Event *event)
{
    switch (event->type) {
        case EVENT_TAB:
            app->focused = (app->focused + 1) % VIEW_COUNT;
            break;
        case EVENT_SHIFT_TAB:
            app->focused = (app->focused + VIEW_COUNT - 1) % VIEW_COUNT;
            break;
        case EVENT_DOWN:
            app->focused = VIEW_CALENDAR;
            break;
        case EVENT_UP:
            if (app->focused == VIEW_CALENDAR) {
                app->focused = VIEW_TODO;
            }
            break;
        case EVENT_LEFT:
            if (app->focused == VIEW_QUOTE) {
                app->focused = VIEW_TODO;
            }
            break;
        case EVENT_RIGHT:
            if (app->focused == VIEW_TODO) {
                app->focused = VIEW_QUOTE;
            }
            break;
        case EVENT_ENTER:
            app->fullscreen = true;
            if (app->views[app->focused].enter != nullptr) {
                app->views[app->focused].enter(app->views[app->focused].state);
            }
            break;
        default:
            break;
    }
}
