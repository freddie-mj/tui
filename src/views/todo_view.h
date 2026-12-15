#ifndef TODO_VIEW_H
#define TODO_VIEW_H

#include "rows.h"
#include "text_field.h"
#include "todo.h"
#include "view.h"

typedef struct {
    enum { TODO_LINE_HEADING, TODO_LINE_GAP, TODO_LINE_ITEM, TODO_LINE_FORM } kind;
    int group;
    int item; // index into the list, for TODO_LINE_ITEM
} TodoLine;

typedef struct {
    TodoList list;
    Day today;
    ListMode mode;
    int selected; // index into the list, or -1 when nothing is showing

    TodoLine *lines; // the list as it is shown, rebuilt whenever something changes
    int line_count;
    int top;     // the first line on screen
    int visible; // how many lines fit

    TextField title, due;
    bool on_due; // which field is being typed in
} TodoState;

void todo_view_init(TodoState *state);
void todo_view_free(TodoState *state);

// Call before painting, with the date and the height of the screen.
void todo_view_update(TodoState *state, Day today, int screen_rows);

View todo_view(TodoState *state);

#endif //TODO_VIEW_H
