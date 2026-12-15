#ifndef QUOTES_H
#define QUOTES_H

#define QUOTES_UNDOS 3

typedef struct {
    const char *text;
    const char *author; // or ""
} Quote;

// Zero it before loading.
typedef struct {
    char *file; // the whole file, which the quotes point into
    Quote *items;
    int *order; // indexes into items, from the one picked longest ago to the latest
    int count;
    int current; // index into items, or -1 if there are none
    int past[QUOTES_UNDOS]; // what undo goes back to, newest last
    int past_count;
} Quotes;

// Where they are kept: $XDG_DATA_HOME/tui/quotes.csv, or ~/.local/share/tui/quotes.csv.
bool quotes_path(char *out, int space);

// Reads the file and picks one. The first line names the columns: quote is needed, author is
// used if it is there, and any others are ignored.
void quotes_load(Quotes *quotes);
void quotes_free(Quotes *quotes);

// Picks another at random. It is never one of the latest half to be picked, even if that was undone.
void quotes_next(Quotes *quotes);
void quotes_undo(Quotes *quotes);

#endif //QUOTES_H
