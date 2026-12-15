#include "screen.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "glyphs.h"

#define CELL_MAX_BYTES (24 + 19 + 19 + 36 + UTF8_MAX_BYTES) // cursor + fg + bg + att + character

static int write_all(const char *data, int size);

int screen_resize(Screen *scr, const int rows, const int cols)
{
    Cell *back = calloc(rows * cols, sizeof(Cell));
    Cell *front = calloc(rows * cols, sizeof(Cell));
    if (back == nullptr || front == nullptr) {
        free(back);
        free(front);
        return -1;
    }

    screen_free(scr);
    *scr = (Screen){ .cols = cols, .rows = rows, .back = back, .front = front };
    return 0;
}

void screen_free(Screen *scr)
{
    free(scr->back);
    free(scr->front);
    *scr = (Screen){0};
}

Rect screen_area(const Screen *scr)
{
    return (Rect){ .rows = scr->rows, .cols = scr->cols };
}

int draw(const Screen *scr, uint32_t *last_fg, uint32_t *last_bg, uint8_t *last_attr)
{
    const int buffer_size = scr->rows * scr->cols * CELL_MAX_BYTES + 1;

    char *buffer = malloc(buffer_size);
    if (buffer == nullptr) {
        return -1;
    }

    int cursor_pos = -1;
    int buffer_pos = 0;

    for (int flat_pos = 0; flat_pos < scr->cols * scr->rows; flat_pos++) {
        Cell *back_cell = &scr->back[flat_pos];
        Cell *front_cell = &scr->front[flat_pos];

        if (cell_equals(back_cell, front_cell)) {
            continue;
        }


        if (cursor_pos != flat_pos || cursor_pos % scr->cols == 0) {
            const int result = move_cursor(flat_pos, buffer + buffer_pos, buffer_size - buffer_pos, scr->cols);
            if (result == -1) {
                free(buffer);
                return -1;
            }

            buffer_pos += result;
        }

        if (back_cell->fg != *last_fg) {
            const int result = set_fg(back_cell->fg, buffer + buffer_pos, buffer_size - buffer_pos);
            *last_fg = back_cell->fg;
            if (result == -1) {
                free(buffer);
                return -1;
            }

            buffer_pos += result;
        }

        if (back_cell->bg != *last_bg) {
            const int result = set_bg(back_cell->bg, buffer + buffer_pos, buffer_size - buffer_pos);
            *last_bg = back_cell->bg;
            if (result == -1) {
                free(buffer);
                return -1;
            }

            buffer_pos += result;
        }

        if (back_cell->attr != *last_attr) {
            const int result = set_attr(back_cell->attr, buffer + buffer_pos, buffer_size - buffer_pos);
            *last_attr = back_cell->attr;
            if (result == -1) {
                free(buffer);
                return -1;
            }

            buffer_pos += result;
        }

        const int size = utf8_encode(back_cell->ch, buffer + buffer_pos);
        buffer_pos += size;
        cursor_pos = flat_pos + 1;
    }

    const int written = write_all(buffer, buffer_pos);

    free(buffer);

    if (written == -1) {
        return -1;
    }

    memcpy(scr->front, scr->back, scr->rows * scr->cols * sizeof(Cell));
    return written;
}

Cell *cell_at(const Screen *scr, const Rect area, const int row, const int col)
{
    if (row < 0 || row >= area.rows || col < 0 || col >= area.cols) {
        return nullptr;
    }

    const int screen_row = area.row + row;
    const int screen_col = area.col + col;
    if (screen_row < 0 || screen_row >= scr->rows || screen_col < 0 || screen_col >= scr->cols) {
        return nullptr;
    }
    return &CELL(scr->back, scr, screen_col, screen_row);
}

static int write_all(const char *data, const int size)
{
    int sent = 0;
    while (sent < size) {
        const int result = (int)write(STDOUT_FILENO, data + sent, size - sent);
        if (result < 0) {
            if (errno == EINTR) {
                continue; // a signal such as a resize interrupted us
            }
            return -1;
        }
        sent += result;
    }
    return sent;
}

int move_cursor(const int flat_pos, char *out, const int space, const int cols)
{
    const int row = flat_pos / cols + 1;
    const int col = flat_pos % cols + 1;

    const int len = snprintf(out, space, "\033[%d;%dH", row, col);
    if (len < 0 || len >= space) {
        errno = ENOBUFS;
        return -1;
    }
    return len;
}

int set_fg(const uint32_t fg, char *out, const int space)
{
    const uint8_t r = (uint8_t)((fg & 0x00FF0000) >> 16);
    const uint8_t g = (uint8_t)((fg & 0x0000FF00) >> 8);
    const uint8_t b = (uint8_t)((fg & 0x000000FF) >> 0);
    const int len = snprintf(out, space, "\033[38;2;%d;%d;%dm", r, g, b);
    if (len < 0 || len >= space) {
        errno = ENOBUFS;
        return -1;
    }
    return len;
}

int set_bg(const uint32_t fg, char *out, const int space)
{
    const uint8_t r = (uint8_t)((fg & 0x00FF0000) >> 16);
    const uint8_t g = (uint8_t)((fg & 0x0000FF00) >> 8);
    const uint8_t b = (uint8_t)((fg & 0x000000FF) >> 0);
    const int len = snprintf(out, space, "\033[48;2;%d;%d;%dm", r, g, b);
    if (len < 0 || len >= space) {
        errno = ENOBUFS;
        return -1;
    }
    return len;
}

int set_attr(const uint8_t attr, char *out, const int space)
{
    const int len = snprintf(out, space, "\033[22;23;24;25;27;28%s%s%s%s%s%s%sm",
                             attr & ATTR_BOLD ? ";1" : "", attr & ATTR_DIM ? ";2" : "",
                             attr & ATTR_ITALIC ? ";3" : "", attr & ATTR_UNDERLINE ? ";4" : "",
                             attr & ATTR_BLINK ? ";5" : "", attr & ATTR_REVERSE ? ";7" : "",
                             attr & ATTR_INVISIBLE ? ";8" : "");
    if (len < 0 || len >= space) {
        errno = ENOBUFS;
        return -1;
    }
    return len;
}
