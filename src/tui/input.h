#ifndef INPUT_H
#define INPUT_H

#include <stdint.h>

typedef enum {
    EVENT_UNKNOWN, // a key we don't handle, safe to ignore
    EVENT_CHAR,
    EVENT_CTRL,
    EVENT_ENTER,
    EVENT_TAB,
    EVENT_SHIFT_TAB,
    EVENT_BACKSPACE,
    EVENT_DELETE,
    EVENT_ESCAPE,
    EVENT_UP,
    EVENT_DOWN,
    EVENT_LEFT,
    EVENT_RIGHT,
    EVENT_HOME,
    EVENT_END,
    EVENT_PAGE_UP,
    EVENT_PAGE_DOWN,
    EVENT_PASTE_START, // what follows was pasted rather than typed, until EVENT_PASTE_END
    EVENT_PASTE_END,
    EVENT_PASTED_CHAR, // app_handle() makes these, input_parse() never does
} EventType;

typedef struct {
    EventType type;
    uint32_t ch; // the character for EVENT_CHAR, or the lowercase letter for EVENT_CTRL
} Event;

// Reads one event from the start of bytes and returns how many bytes it used.
// Returns 0 if the bytes stop partway through a key. Once no more are coming,
// pass may_continue as false: it then always uses at least one byte.
int input_parse(const char *bytes, int count, bool may_continue, Event *event);

#endif //INPUT_H
