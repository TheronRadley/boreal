#include "../edit_buffer.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    struct edit_buffer b;
    assert(edit_buffer_init(&b, "hello\nx\nworld") == 0);
    assert(!b.cursor && b.length == 13);
    edit_buffer_right(&b); edit_buffer_right(&b); edit_buffer_right(&b);
    assert(edit_buffer_backspace(&b) && !strcmp(b.text, "helo\nx\nworld"));
    assert(edit_buffer_insert(&b, 'l') == 0 && !strcmp(b.text, "hello\nx\nworld"));
    edit_buffer_down(&b); assert(b.cursor == 7); /* Short line clamps column. */
    edit_buffer_down(&b); assert(b.cursor == 11); /* Desired column is restored. */
    edit_buffer_up(&b); assert(b.cursor == 7);
    edit_buffer_up(&b); assert(b.cursor == 3);
    edit_buffer_left(&b); assert(edit_buffer_delete(&b));
    assert(!strcmp(b.text, "helo\nx\nworld"));
    assert(edit_buffer_insert(&b, '\n') == 0 && !strcmp(b.text, "he\nlo\nx\nworld"));
    assert(edit_buffer_backspace(&b) && !strcmp(b.text, "helo\nx\nworld"));
    assert(edit_buffer_init(&b, "") == 0 && !edit_buffer_backspace(&b) && !edit_buffer_delete(&b));
    edit_buffer_up(&b); edit_buffer_down(&b); assert(!b.cursor);
    assert(edit_buffer_insert(&b, 0) < 0);
    char full[FS_FILE_MAX + 2]; memset(full, 'x', sizeof(full)); full[FS_FILE_MAX] = 0;
    assert(edit_buffer_init(&b, full) == 0 && b.length == FS_FILE_MAX);
    assert(edit_buffer_insert(&b, 'y') < 0 && b.length == FS_FILE_MAX && b.text[FS_FILE_MAX] == 0);
    full[FS_FILE_MAX] = 'x'; full[FS_FILE_MAX + 1] = 0;
    assert(edit_buffer_init(&b, full) < 0);
    assert(edit_buffer_init(&b, "x\n") == 0);
    edit_buffer_down(&b); assert(b.cursor == 2);
    edit_buffer_up(&b); assert(b.cursor == 0);
    puts("editor buffer tests passed");
}
