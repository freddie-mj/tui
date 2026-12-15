#ifndef TODO_H
#define TODO_H

#include "date.h"

typedef struct {
    char *title;
    Day due;  // or NO_DAY
    Day done; // when it was ticked, or NO_DAY while it is open
    Day last_done; // kept after unticking, so the item doesn't move until the view lets it
    bool held;     // ticked or unticked just now, so still shown in the group it came from
} TodoItem;

typedef enum {
    TODO_FILE_OK,
    TODO_FILE_UNREADABLE, // so it won't be written either, in case that loses what is in it
    TODO_FILE_UNSAVED,    // the last save failed
} TodoFile;

// Items stay in the order they were added. Zero it before loading.
typedef struct {
    TodoItem *items;
    int count, space;
    TodoFile file;
} TodoList;

// Kept in $XDG_DATA_HOME/tui/todo, or ~/.local/share/tui/todo. One item a line, separated by tabs:
// due date, date done, title. A missing date is a dash.
void todo_load(TodoList *list);
void todo_save(TodoList *list);
void todo_free(TodoList *list);

// Returns the new item's index, or -1 if there is no memory. Neither this nor the others save.
int todo_add(TodoList *list, const char *title, Day due);
bool todo_rename(TodoItem *item, const char *title);
void todo_remove(TodoList *list, int index);

#endif //TODO_H
