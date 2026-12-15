#include "text_field.h"

#include <string.h>

#include "tui/glyphs.h"

static bool inside_character(const char byte)
{
    return ((uint8_t)byte & 0xC0) == 0x80;
}

static int before(const TextField *field, int at)
{
    do {
        at--;
    } while (at > 0 && inside_character(field->text[at]));
    return at < 0 ? 0 : at;
}

static int after(const TextField *field, int at)
{
    if (at >= field->length) {
        return field->length;
    }
    do {
        at++;
    } while (at < field->length && inside_character(field->text[at]));
    return at;
}

static void erase(TextField *field, const int from, const int to)
{
    memmove(field->text + from, field->text + to, field->length - to + 1); // and the '\0'
    field->length -= to - from;
    field->cursor = from;
}

static void insert(TextField *field, const uint32_t ch)
{
    char bytes[UTF8_MAX_BYTES];
    const int size = utf8_encode(ch, bytes);
    if (ch < 0x20 || ch == 0x7F || field->length + size >= TEXT_FIELD_BYTES) {
        return;
    }
    memmove(field->text + field->cursor + size, field->text + field->cursor, field->length - field->cursor + 1);
    memcpy(field->text + field->cursor, bytes, size);
    field->length += size;
    field->cursor += size;
}

void text_field_set(TextField *field, const char *text)
{
    int length = (int)strlen(text);
    if (length >= TEXT_FIELD_BYTES) {
        length = TEXT_FIELD_BYTES - 1;
        while (length > 0 && inside_character(text[length])) {
            length--;
        }
    }
    memcpy(field->text, text, length);
    field->text[length] = '\0';
    field->length = field->cursor = length;
}

bool text_field_handle(TextField *field, const Event *event)
{
    switch (event->type) {
        case EVENT_CHAR:
        case EVENT_PASTED_CHAR:
            insert(field, event->ch);
            return true;
        case EVENT_BACKSPACE:
            erase(field, before(field, field->cursor), field->cursor);
            return true;
        case EVENT_DELETE:
            erase(field, field->cursor, after(field, field->cursor));
            return true;
        case EVENT_LEFT:
            field->cursor = before(field, field->cursor);
            return true;
        case EVENT_RIGHT:
            field->cursor = after(field, field->cursor);
            return true;
        case EVENT_HOME:
            field->cursor = 0;
            return true;
        case EVENT_END:
            field->cursor = field->length;
            return true;
        default:
            return false;
    }
}

bool text_field_is_blank(const TextField *field)
{
    return strspn(field->text, " ") == (size_t)field->length;
}

void text_field_trim(const TextField *field, char *out)
{
    strcpy(out, field->text + strspn(field->text, " "));
    for (size_t end = strlen(out); end > 0 && out[end - 1] == ' '; end--) {
        out[end - 1] = '\0';
    }
}
