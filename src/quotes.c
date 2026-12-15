#include "quotes.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "files.h"

bool quotes_path(char *out, const int space)
{
    return file_path("XDG_DATA_HOME", ".local/share", "quotes.csv", out, space);
}

// Returns the file as a string, or nullptr.
static char *read_file(const char *path)
{
    FILE *file = fopen(path, "r");
    if (file == nullptr) {
        return nullptr;
    }
    char *text = nullptr;
    size_t space = 0;
    const ssize_t length = getdelim(&text, &space, '\0', file); // there are no zero bytes, so this is all of it
    fclose(file);
    if (length == -1) {
        free(text);
        return nullptr;
    }
    return text;
}

// Takes one field from at and steps past it, unquoting it where it is. Sets row_ended after the last in a row.
static char *next_field(char **at, bool *row_ended)
{
    char *const field = *at;
    char *read = field, *write = field;
    bool quoted = *read == '"';
    if (quoted) {
        read++;
    }
    while (*read != '\0' && (quoted || (*read != ',' && *read != '\n'))) {
        if (quoted && *read == '"') {
            if (read[1] != '"') {
                quoted = false;
                read++;
                continue;
            }
            read++; // two quote marks stand for one
        } else if (!quoted && read[0] == '\r' && read[1] == '\n') {
            read++;
            continue;
        }
        *write++ = *read++;
    }
    *row_ended = *read != ',';
    *at = *read == '\0' ? read : read + 1;
    *write = '\0';
    return field;
}

static bool add(Quotes *quotes, int *space, const Quote quote)
{
    if (quotes->count == *space) {
        const int more = *space == 0 ? 64 : *space * 2;
        Quote *items = realloc(quotes->items, more * sizeof(*items));
        if (items == nullptr) {
            return false;
        }
        quotes->items = items;
        *space = more;
    }
    quotes->items[quotes->count++] = quote;
    return true;
}

static void read_quotes(Quotes *quotes)
{
    char *at = quotes->file;
    if (strncmp(at, "\xEF\xBB\xBF", 3) == 0) {
        at += 3; // Excel starts files with this
    }

    int text_column = -1, author_column = -1;
    bool row_ended = false;
    for (int column = 0; !row_ended; column++) {
        const char *name = next_field(&at, &row_ended);
        if (strcmp(name, "quote") == 0) {
            text_column = column;
        } else if (strcmp(name, "author") == 0) {
            author_column = column;
        }
    }

    int space = 0;
    while (text_column != -1 && *at != '\0') {
        Quote quote = { .text = "", .author = "" };
        row_ended = false;
        for (int column = 0; !row_ended; column++) {
            const char *field = next_field(&at, &row_ended);
            if (column == text_column) {
                quote.text = field;
            } else if (column == author_column) {
                quote.author = field;
            }
        }
        if (quote.text[strspn(quote.text, " \t\r\n")] != '\0' && !add(quotes, &space, quote)) {
            return; // out of memory, so make do with these
        }
    }
}

// Moves the one at place in order to the end, as the latest.
static void make_latest(Quotes *quotes, const int place)
{
    const int item = quotes->order[place];
    memmove(&quotes->order[place], &quotes->order[place + 1], (quotes->count - 1 - place) * sizeof(*quotes->order));
    quotes->order[quotes->count - 1] = item;
    quotes->current = item;
}

void quotes_load(Quotes *quotes)
{
    *quotes = (Quotes){ .current = -1 };
    char path[PATH_MAX];
    if (!quotes_path(path, sizeof(path)) || (quotes->file = read_file(path)) == nullptr) {
        return;
    }
    read_quotes(quotes);
    quotes->order = malloc((quotes->count + 1) * sizeof(*quotes->order));
    if (quotes->order == nullptr) {
        quotes->count = 0;
    }
    if (quotes->count == 0) {
        return;
    }
    for (int i = 0; i < quotes->count; i++) {
        quotes->order[i] = i;
    }
    make_latest(quotes, (int)arc4random_uniform(quotes->count));
}

void quotes_free(Quotes *quotes)
{
    free(quotes->file);
    free(quotes->items);
    free(quotes->order);
    *quotes = (Quotes){ .current = -1 };
}

void quotes_next(Quotes *quotes)
{
    if (quotes->count < 2) {
        return;
    }
    if (quotes->past_count == QUOTES_UNDOS) {
        quotes->past_count--;
        memmove(&quotes->past[0], &quotes->past[1], quotes->past_count * sizeof(*quotes->past));
    }
    quotes->past[quotes->past_count++] = quotes->current;
    make_latest(quotes, (int)arc4random_uniform(quotes->count / 2));
}

void quotes_undo(Quotes *quotes)
{
    if (quotes->past_count == 0) {
        return;
    }
    const int item = quotes->past[--quotes->past_count];
    int place = 0;
    while (quotes->order[place] != item) {
        place++;
    }
    make_latest(quotes, place);
}
