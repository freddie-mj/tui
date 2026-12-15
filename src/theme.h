#ifndef THEME_H
#define THEME_H

#include <stdint.h>
#include <time.h>

#include "tui/screen.h"

// The splash screen's colours. Everything else takes its colours from a Palette.
static constexpr uint32_t COL_NIGHT  = 0x0B1030;
static constexpr uint32_t COL_DUSK   = 0xB0487F;
static constexpr uint32_t COL_SHADOW = 0x070919;
static constexpr uint32_t COL_PINK   = 0xFF5FA2;
static constexpr uint32_t COL_GOLD   = 0xFFC857;
static constexpr uint32_t COL_TEXT   = 0xF4E9FF;

#define HEADER_ROWS 4
#define TICK_LENGTH_MS 125 // 8 a second, and everything that moves counts in them
#define MAX_ANIMATIONS 16
#define AT_REST (-1)      // the frame of an animation that isn't playing
#define NO_ANIMATION (-1)

typedef enum { MODE_DARK, MODE_LIGHT, MODE_COUNT } Mode;
typedef enum { PANEL_BORDER, PANEL_TONE } PanelStyle;

// Named by role, so views never need to know which theme is on.
typedef struct {
    uint32_t bg;
    uint32_t panel;  // an unfocused panel
    uint32_t raised; // a focused panel
    uint32_t line;   // unfocused borders and dividers
    uint32_t text;
    uint32_t muted;  // dates, notes, anything past or done
    uint32_t gold;   // focus and today
    uint32_t rose;   // overdue and the current time
    uint32_t lilac;  // event times
    uint32_t sage;   // done ticks
    uint32_t select; // the selected row
    uint32_t field;  // a field being typed in
    uint32_t resting; // the still picture on an empty screen
} Palette;

typedef enum {
    ALWAYS,  // never stops: its frame counts up for ever
    REGULAR, // starts every gap ticks exactly
    RANDOM,  // starts at random, every gap seconds on average
    ONCE,    // only when something asks for it
} Rhythm;

typedef enum { ANY_MODE, ONLY_DARK, ONLY_LIGHT } ModeFilter;

// Within a theme, the ticks of every ALWAYS and the gap of every REGULAR animation must be coprime,
// so they never settle into a pattern. No gap may average more than 2 minutes. themes_test checks both.
typedef struct {
    const char *name;
    Rhythm rhythm;
    int gap;    // from one start to the next, in ticks if REGULAR and seconds if RANDOM
    int frames; // in one showing, unused if ALWAYS
    int ticks;  // how long each frame lasts
    ModeFilter only;
} Animation;

typedef struct {
    int frame; // or AT_REST
    int turn;  // how many times it has played before, for things that vary
} Play;

// Everything a header needs to paint itself, so painting has no hidden state.
typedef struct {
    time_t time;
    struct tm now; // the same moment in local time
    Mode mode;
    Play plays[MAX_ANIMATIONS]; // in the order of the theme's animations
} HeaderState;

// Half-block pixels, as stamp_sprite() takes them.
typedef struct {
    const char *const *art;
    int rows;
} Picture;

typedef struct {
    const char *name;
    Palette colours[MODE_COUNT];
    PanelStyle panels;
    void (*paint_header)(const Screen *scr, Rect area, const Palette *colours, const HeaderState *state);
    const Animation *animations;
    int animation_count;
    int entrance; // plays at launch and on switching to this theme, RANDOM or ONCE
    int midnight; // plays when the date changes, RANDOM or ONCE, or NO_ANIMATION
    Picture resting; // shown still, when there is nothing else to show
} Theme;

typedef enum { THEME_AFTERGLOW, THEME_EPHEMERIS, THEME_COUNT } ThemeId;

const Theme *theme_get(ThemeId id);

#endif //THEME_H
