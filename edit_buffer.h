#ifndef BOREAL_EDIT_BUFFER_H
#define BOREAL_EDIT_BUFFER_H
#include "fs.h"
#include <stddef.h>

struct edit_buffer {
    char text[FS_FILE_MAX + 1];
    size_t length, cursor, goal_column;
    int goal_valid;
};
int edit_buffer_init(struct edit_buffer *b, const char *text);
int edit_buffer_insert(struct edit_buffer *b, char c);
int edit_buffer_backspace(struct edit_buffer *b);
int edit_buffer_delete(struct edit_buffer *b);
void edit_buffer_left(struct edit_buffer *b);
void edit_buffer_right(struct edit_buffer *b);
void edit_buffer_up(struct edit_buffer *b);
void edit_buffer_down(struct edit_buffer *b);
size_t edit_buffer_line_start(const struct edit_buffer *b, size_t pos);
size_t edit_buffer_line_end(const struct edit_buffer *b, size_t pos);
#endif
