#include "todo.h"

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "files.h"

static bool todo_path(char *out, const int space)
{
    return file_path("XDG_DATA_HOME", ".local/share", "todo", out, space);
}

// Reads a date up to the next tab, then steps past it.
static bool read_date(char **text, Day *day)
{
    char *tab = strchr(*text, '\t');
    if (tab == nullptr) {
        return false;
    }
    *tab = '\0';
    const bool dash = strcmp(*text, "-") == 0;
    const bool ok = dash || (strlen(*text) == 10 && day_parse(*text, 0, day) && *day != NO_DAY);
    if (dash) {
        *day = NO_DAY;
    }
    *tab = '\t';
    if (ok) {
        *text = tab + 1;
    }
    return ok;
}

static bool add_line(TodoList *list, char *line)
{
    char *title = line;
    Day due = NO_DAY, done = NO_DAY;
    if (!read_date(&title, &due) || !read_date(&title, &done)) {
        title = line; // edited by hand, perhaps, so keep the whole line rather than lose it
        due = done = NO_DAY;
    }
    const int index = todo_add(list, title, due);
    if (index == -1) {
        return false;
    }
    list->items[index].done = list->items[index].last_done = done;
    return true;
}

void todo_load(TodoList *list)
{
    char path[PATH_MAX];
    if (!todo_path(path, sizeof(path))) {
        return; // saving will report it
    }
    FILE *file = fopen(path, "r");
    if (file == nullptr) {
        list->file = errno == ENOENT ? TODO_FILE_OK : TODO_FILE_UNREADABLE;
        return;
    }

    char *line = nullptr;
    size_t space = 0;
    ssize_t length;
    bool ok = true;
    while (ok && (length = getline(&line, &space, file)) != -1) {
        if (length > 0 && line[length - 1] == '\n') {
            line[--length] = '\0';
        }
        ok = length == 0 || add_line(list, line);
    }
    if (!ok || ferror(file)) {
        list->file = TODO_FILE_UNREADABLE;
    }
    free(line);
    fclose(file);
}

static bool write_items(const TodoList *list, FILE *file)
{
    for (int i = 0; i < list->count; i++) {
        const TodoItem *item = &list->items[i];
        char due[DAY_TEXT_BYTES] = "-", done[DAY_TEXT_BYTES] = "-";
        if (item->due != NO_DAY) {
            day_format_iso(item->due, due);
        }
        if (item->done != NO_DAY) {
            day_format_iso(item->done, done);
        }
        fprintf(file, "%s\t%s\t%s\n", due, done, item->title);
    }
    return fflush(file) == 0 && !ferror(file) && fsync(fileno(file)) == 0;
}

// Writes a new file and swaps it in, so a crash or a full disk can't leave half a list behind.
static bool save(const TodoList *list)
{
    char path[PATH_MAX], fresh[PATH_MAX];
    if (!todo_path(path, sizeof(path)) || snprintf(fresh, sizeof(fresh), "%s.new", path) >= (int)sizeof(fresh)) {
        return false;
    }
    file_make_parents(path);
    FILE *file = fopen(fresh, "w");
    if (file == nullptr) {
        return false;
    }
    const bool written = write_items(list, file);
    const bool closed = fclose(file) == 0;
    if (!written || !closed || rename(fresh, path) == -1) {
        unlink(fresh);
        return false;
    }
    return true;
}

void todo_save(TodoList *list)
{
    if (list->file != TODO_FILE_UNREADABLE) {
        list->file = save(list) ? TODO_FILE_OK : TODO_FILE_UNSAVED;
    }
}

void todo_free(TodoList *list)
{
    for (int i = 0; i < list->count; i++) {
        free(list->items[i].title);
    }
    free(list->items);
    *list = (TodoList){0};
}

int todo_add(TodoList *list, const char *title, const Day due)
{
    if (list->count == list->space) {
        const int space = list->space == 0 ? 16 : list->space * 2;
        TodoItem *items = realloc(list->items, space * sizeof(*items));
        if (items == nullptr) {
            return -1;
        }
        list->items = items;
        list->space = space;
    }

    char *copy = strdup(title);
    if (copy == nullptr) {
        return -1;
    }
    list->items[list->count] = (TodoItem){ .title = copy, .due = due, .done = NO_DAY, .last_done = NO_DAY };
    return list->count++;
}

bool todo_rename(TodoItem *item, const char *title)
{
    char *copy = strdup(title);
    if (copy == nullptr) {
        return false;
    }
    free(item->title);
    item->title = copy;
    return true;
}

void todo_remove(TodoList *list, const int index)
{
    free(list->items[index].title);
    list->count--;
    memmove(&list->items[index], &list->items[index + 1], (list->count - index) * sizeof(*list->items));
}
