#include "input.h"

#include "glyphs.h"

#define ESC '\033'
#define SEQUENCE_MAX_BYTES 32 // anything bigger, give up

static int parse_escape(const char *bytes, int count, bool may_continue, Event *event);
static EventType sequence_type(char last, int number);

int input_parse(const char *bytes, const int count, const bool may_continue, Event *event)
{
    *event = (Event){ .type = EVENT_UNKNOWN };
    if (count <= 0) {
        return 0;
    }

    const uint8_t first = (uint8_t)bytes[0];
    switch (first) {
        case ESC:
            return parse_escape(bytes, count, may_continue, event);
        case '\r':
        case '\n':
            event->type = EVENT_ENTER;
            return 1;
        case '\t':
            event->type = EVENT_TAB;
            return 1;
        case 0x08:
        case 0x7F:
            event->type = EVENT_BACKSPACE;
            return 1;
        default:
            break;
    }

    if (first >= 1 && first <= 26) {
        *event = (Event){ .type = EVENT_CTRL, .ch = first - 1 + 'a' };
        return 1;
    }
    if (first < 0x20) {
        return 1;
    }

    uint32_t cp;
    const int size = utf8_decode(bytes, count, &cp);
    if (size == 0 && may_continue) {
        return 0;
    }
    if (size <= 0) {
        return 1;
    }
    *event = (Event){ .type = EVENT_CHAR, .ch = cp };
    return size;
}

// Special keys arrive as ESC [ numbers letter, or ESC O letter
static int parse_escape(const char *bytes, const int count, const bool may_continue, Event *event)
{
    if (count == 1 && may_continue) {
        return 0;
    }
    if (count == 1 || (bytes[1] != '[' && bytes[1] != 'O')) {
        event->type = EVENT_ESCAPE;
        return 1;
    }

    int number = 0;
    bool in_first_number = true;
    for (int i = 2; i < count && i < SEQUENCE_MAX_BYTES; i++) {
        const char c = bytes[i];
        if (c >= 0x40 && c <= 0x7E) {
            event->type = sequence_type(c, number);
            return i + 1;
        }
        if (c < 0x20 || c > 0x7E) {
            return i; // not part of a sequence, so leave it for the next event
        }

        if (c < '0' || c > '9') {
            in_first_number = false;
        } else if (in_first_number && number < 1000) {
            number = number * 10 + (c - '0');
        }
    }

    if (count >= SEQUENCE_MAX_BYTES) {
        return SEQUENCE_MAX_BYTES;
    }
    if (may_continue) {
        return 0;
    }
    if (count == 2) {
        event->type = EVENT_ESCAPE; // Escape, then a typed [ or O
        return 1;
    }
    return count;
}

static EventType sequence_type(const char last, const int number)
{
    switch (last) {
        case 'A': return EVENT_UP;
        case 'B': return EVENT_DOWN;
        case 'C': return EVENT_RIGHT;
        case 'D': return EVENT_LEFT;
        case 'H': return EVENT_HOME;
        case 'F': return EVENT_END;
        case 'Z': return EVENT_SHIFT_TAB;
        case '~': break;
        default: return EVENT_UNKNOWN;
    }

    switch (number) {
        case 1:
        case 7: return EVENT_HOME;
        case 3: return EVENT_DELETE;
        case 4:
        case 8: return EVENT_END;
        case 5: return EVENT_PAGE_UP;
        case 6: return EVENT_PAGE_DOWN;
        case 200: return EVENT_PASTE_START;
        case 201: return EVENT_PASTE_END;
        default: return EVENT_UNKNOWN;
    }
}
