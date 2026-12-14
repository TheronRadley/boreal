#include "edit_buffer.h"

int edit_buffer_init(struct edit_buffer *b, const char *text)
{
    size_t n = 0;
    while (n <= FS_FILE_MAX && text[n]) ++n;
    if (n > FS_FILE_MAX) return -1;
    for (size_t i = 0; i <= n; ++i) b->text[i] = text[i];
    b->length = n; b->cursor = 0; b->goal_column = 0; b->goal_valid = 0;
    return 0;
}
int edit_buffer_insert(struct edit_buffer *b, char c)
{
    if (!c || b->length == FS_FILE_MAX) return -1;
    for (size_t i = b->length + 1; i > b->cursor; --i) b->text[i] = b->text[i - 1];
    b->text[b->cursor++] = c; ++b->length; b->goal_valid = 0; return 0;
}
int edit_buffer_delete(struct edit_buffer *b)
{
    if (b->cursor == b->length) return 0;
    for (size_t i = b->cursor; i < b->length; ++i) b->text[i] = b->text[i + 1];
    --b->length; b->goal_valid = 0; return 1;
}
int edit_buffer_backspace(struct edit_buffer *b)
{
    if (!b->cursor) return 0;
    --b->cursor; return edit_buffer_delete(b);
}
void edit_buffer_left(struct edit_buffer *b) { if (b->cursor) --b->cursor; b->goal_valid = 0; }
void edit_buffer_right(struct edit_buffer *b) { if (b->cursor < b->length) ++b->cursor; b->goal_valid = 0; }
size_t edit_buffer_line_start(const struct edit_buffer *b, size_t pos)
{
    while (pos && b->text[pos - 1] != '\n') --pos;
    return pos;
}
size_t edit_buffer_line_end(const struct edit_buffer *b, size_t pos)
{
    while (pos < b->length && b->text[pos] != '\n') ++pos;
    return pos;
}
static void vertical(struct edit_buffer *b, int down)
{
    size_t start = edit_buffer_line_start(b, b->cursor);
    if (!b->goal_valid) { b->goal_column = b->cursor - start; b->goal_valid = 1; }
    if (down) {
        size_t end = edit_buffer_line_end(b, b->cursor);
        if (end == b->length) return;
        start = end + 1;
    } else {
        if (!start) return;
        start = edit_buffer_line_start(b, start - 1);
    }
    size_t end = edit_buffer_line_end(b, start);
    size_t width = end - start;
    b->cursor = start + (b->goal_column < width ? b->goal_column : width);
}
void edit_buffer_up(struct edit_buffer *b) { vertical(b, 0); }
void edit_buffer_down(struct edit_buffer *b) { vertical(b, 1); }
