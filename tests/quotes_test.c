// Checks how quotes are read from their file, picked and undone.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "quotes.h"

static int failures = 0;

static void expect(const bool ok, const char *what)
{
    if (!ok) {
        printf("FAIL %s\n", what);
        failures++;
    }
}

static void load(Quotes *quotes, const char *csv)
{
    char path[1024];
    quotes_path(path, sizeof(path));
    FILE *file = fopen(path, "w");
    fputs(csv, file);
    fclose(file);
    quotes_load(quotes);
}

static bool is(const Quotes *quotes, const int index, const char *text, const char *author)
{
    return index < quotes->count && strcmp(quotes->items[index].text, text) == 0
        && strcmp(quotes->items[index].author, author) == 0;
}

static void test_reading()
{
    Quotes quotes;
    load(&quotes, "\xEF\xBB\xBFid,quote,author,char_count\r\n"
                  "1,Plain,Ann,5\r\n"
                  "2,\"One, two\",\"Søren, Jr.\",8\r\n"
                  "\r\n"
                  "3,\"She said \"\"yes\"\"\",,0\r\n"
                  "4,\"Two\nlines\",Bob,9\r\n"
                  "5,,Nobody,0\r\n"
                  "6,No author");
    expect(quotes.count == 5, "blank lines and blank quotes are left out");
    expect(is(&quotes, 0, "Plain", "Ann"), "plain fields");
    expect(is(&quotes, 1, "One, two", "Søren, Jr."), "commas inside quote marks");
    expect(is(&quotes, 2, "She said \"yes\"", ""), "doubled quote marks and an empty author");
    expect(is(&quotes, 3, "Two\nlines", "Bob"), "a new line inside quote marks");
    expect(is(&quotes, 4, "No author", ""), "a short last row with no new line");
    quotes_free(&quotes);

    load(&quotes, "author,quote\nAnn,Swapped\n");
    expect(is(&quotes, 0, "Swapped", "Ann"), "columns go by name, not position");
    quotes_next(&quotes);
    expect(quotes.current == 0 && quotes.past_count == 0, "with one quote there is nothing to change to");
    quotes_free(&quotes);

    const char *const useless[] = { "", "\n", "quote", "quote\n", "a,b\n1,2\n", "quote\n\"", "\"" };
    for (size_t i = 0; i < sizeof(useless) / sizeof(useless[0]); i++) {
        load(&quotes, useless[i]);
        expect(quotes.count == 0 && quotes.current == -1, "a file with no quotes in it");
        quotes_next(&quotes);
        quotes_undo(&quotes);
        quotes_free(&quotes);
    }
}

static void test_picking()
{
    Quotes quotes;
    load(&quotes, "quote\na\nb\nc\nd\ne\nf\ng\nh\ni\nj\n");
    bool seen[10] = {0};
    for (int i = 0; i < 2000; i++) {
        const int start = quotes.current;
        quotes_next(&quotes);
        const int skipped = quotes.current;
        expect(skipped != start, "a new quote is different");
        quotes_undo(&quotes);
        expect(quotes.current == start, "undo goes back");
        quotes_next(&quotes);
        expect(quotes.current != start && quotes.current != skipped, "after an undo, the next is new again");
        seen[quotes.current] = true;
    }
    for (int i = 0; i < 10; i++) {
        expect(seen[i], "every quote comes up");
    }

    int shown[6];
    for (int i = 0; i < 6; i++) {
        shown[i] = quotes.current;
        quotes_next(&quotes);
    }
    for (int i = 5; i >= 3; i--) {
        quotes_undo(&quotes);
        expect(quotes.current == shown[i], "three undos, newest first");
    }
    quotes_undo(&quotes);
    expect(quotes.current == shown[3], "a fourth undo does nothing");
    quotes_free(&quotes);
}

int main()
{
    char folder[] = "/tmp/quotes_test.XXXXXX", path[1024];
    if (mkdtemp(folder) == nullptr) {
        perror("Could not make a folder");
        return 1;
    }
    setenv("XDG_DATA_HOME", folder, 1);
    snprintf(path, sizeof(path), "%s/tui", folder);
    mkdir(path, 0700);

    Quotes quotes;
    quotes_load(&quotes);
    expect(quotes.current == -1, "no file");
    quotes_free(&quotes);
    test_reading();
    test_picking();

    quotes_path(path, sizeof(path));
    unlink(path);
    *strrchr(path, '/') = '\0';
    rmdir(path);
    rmdir(folder);
    printf("%s\n", failures == 0 ? "ok" : "failed");
    return failures != 0;
}
