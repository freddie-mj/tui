#ifndef TEXT_FIELD_H
#define TEXT_FIELD_H

#include "tui/input.h"

#define TEXT_FIELD_BYTES 512

// One line of text being typed. Zero it to start empty.
typedef struct {
    char text[TEXT_FIELD_BYTES]; // UTF-8, always ends in '\0'
    int length; // in bytes
    int cursor; // in bytes, always between characters
} TextField;

// Replaces the text and puts the cursor at the end. Text that is too long is cut.
void text_field_set(TextField *field, const char *text);

// Returns true if the event typed, deleted or moved the cursor.
bool text_field_handle(TextField *field, const Event *event);

bool text_field_is_blank(const TextField *field);

// Copies the text without the spaces around it. out needs TEXT_FIELD_BYTES.
void text_field_trim(const TextField *field, char *out);

#endif //TEXT_FIELD_H
