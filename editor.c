#include "editor.h"
#include "edit_buffer.h"
#include "fs.h"
#include "keyboard.h"
#include "vga.h"
#include <stddef.h>

#define EDIT_X 3u
#define EDIT_Y 5u
#define EDIT_WIDTH 74u
#define EDIT_HEIGHT 17u

static struct edit_buffer buffer;
static struct vga_snapshot screen_before;

static void text(unsigned int x, unsigned int y, const char *s, unsigned int limit,
                 unsigned char fg, unsigned char bg)
{
    while (*s && limit-- && x < VGA_WIDTH) {
        unsigned char c = (unsigned char)*s++;
        vga_draw_cell(x++, y, c >= 32 && c <= 126 ? (char)c : '.', fg, bg);
    }
}
static void clear_row(unsigned int y, unsigned char fg, unsigned char bg)
{
    for (unsigned int x = 0; x < VGA_WIDTH; ++x) vga_draw_cell(x, y, ' ', fg, bg);
}
static void box(void)
{
    const unsigned char fg = VGA_LIGHT_GREY, bg = VGA_BLACK;
    vga_draw_cell(0, 2, (char)0xC9, fg, bg); vga_draw_cell(79, 2, (char)0xBB, fg, bg);
    vga_draw_cell(0, 22, (char)0xC8, fg, bg); vga_draw_cell(79, 22, (char)0xBC, fg, bg);
    for (unsigned int x = 1; x < 79; ++x) {
        vga_draw_cell(x, 2, (char)0xCD, fg, bg); vga_draw_cell(x, 22, (char)0xCD, fg, bg);
    }
    for (unsigned int y = 3; y < 22; ++y) {
        vga_draw_cell(0, y, (char)0xBA, fg, bg); vga_draw_cell(79, y, (char)0xBA, fg, bg);
    }
}
static void draw(const char *path, size_t *top, size_t *left, int dirty, int is_new, const char *status)
{
    size_t line = 0, start = edit_buffer_line_start(&buffer, buffer.cursor);
    for (size_t i = 0; i < start; ++i) if (buffer.text[i] == '\n') ++line;
    size_t col = buffer.cursor - start;
    if (line < *top) *top = line;
    if (line >= *top + EDIT_HEIGHT) *top = line - EDIT_HEIGHT + 1;
    if (col < *left) *left = col;
    if (col >= *left + EDIT_WIDTH) *left = col - EDIT_WIDTH + 1;

    for (unsigned int y = 0; y < VGA_HEIGHT; ++y) clear_row(y, VGA_LIGHT_GREY, VGA_BLACK);
    clear_row(0, VGA_WHITE, VGA_BLUE); clear_row(24, VGA_WHITE, VGA_BLUE);
    text(2, 0, "BOREAL", 8, VGA_WHITE, VGA_BLUE);
    text(11, 0, "TEXT EDITOR", 20, VGA_LIGHT_CYAN, VGA_BLUE);
    text(62, 0, "RAM FILES", 16, VGA_WHITE, VGA_BLUE);
    box(); text(3, 2, " EDIT FILE ", 11, VGA_LIGHT_CYAN, VGA_BLACK);
    text(3, 3, path, 52, VGA_WHITE, VGA_BLACK);
    text(59, 3, dirty ? "MODIFIED" : (is_new ? "NEW FILE" : "UNMODIFIED"), 18, VGA_LIGHT_BROWN, VGA_BLACK);
    text(2, 24, "CTRL-S Save RAM", 17, VGA_WHITE, VGA_BLUE);
    text(22, 24, "CTRL-Q Quit", 13, VGA_WHITE, VGA_BLUE);
    text(39, 24, "Arrows Move", 14, VGA_WHITE, VGA_BLUE);
    text(55, 24, "DEL / BACKSPACE", 23, VGA_WHITE, VGA_BLUE);
    if (status) text(3, 23, status, 74, VGA_LIGHT_BROWN, VGA_BLACK);
    size_t pos = 0;
    for (size_t i = 0; i < *top && pos < buffer.length; ++i) {
        pos = edit_buffer_line_end(&buffer, pos);
        if (pos < buffer.length) ++pos;
    }
    for (unsigned int y = 0; y < EDIT_HEIGHT; ++y) {
        size_t end = edit_buffer_line_end(&buffer, pos);
        for (size_t i = 0; i < EDIT_WIDTH && pos + *left + i < end; ++i) {
            unsigned char c = (unsigned char)buffer.text[pos + *left + i];
            vga_draw_cell(EDIT_X + (unsigned int)i, EDIT_Y + y,
                          c >= 32 && c <= 126 ? (char)c : '.', VGA_WHITE, VGA_BLACK);
        }
        if (end == buffer.length) break;
        pos = end + 1;
    }
    unsigned char c = (unsigned char)buffer.text[buffer.cursor];
    char shown = c >= 32 && c <= 126 ? (char)c : (c && c != '\n' ? '.' : ' ');
    vga_draw_cell(EDIT_X + (unsigned int)(col - *left), EDIT_Y + (unsigned int)(line - *top),
                  shown, VGA_BLACK, VGA_LIGHT_CYAN);
}
void editor_run(const char *path)
{
    if (!*path) { vga_puts("Usage: vedit <file>\n"); return; }
    int node = fs_resolve(path);
    if (fs_is_dir(node)) { vga_puts("Not a file.\n"); return; }
    const char *original = node >= 0 ? fs_read(node) : "";
    if (!original || edit_buffer_init(&buffer, original) < 0) { vga_puts("Cannot open file.\n"); return; }
    int is_new = node < 0, dirty = 0, confirm = 0;
    size_t top = 0, left = 0;
    const char *status = "Ctrl-S saves in RAM; use disk save separately.";
    vga_capture(&screen_before); vga_cursor_visible(0);
    for (;;) {
        draw(path, &top, &left, dirty, is_new, status);
        char key = keyboard_getchar();
        if (confirm) {
            if (key == 'y' || key == 'Y') break;
            if (key == 'n' || key == 'N' || key == KEY_ESCAPE) {
                confirm = 0; status = "Editing resumed.";
            }
            continue;
        }
        status = 0;
        if (key == KEY_CTRL_Q) {
            if (!dirty) break;
            confirm = 1; status = "Discard unsaved changes? Y / N";
        } else if (key == KEY_CTRL_S) {
            if ((is_new && fs_touch(path) < 0) || fs_write(path, buffer.text) < 0)
                status = "Save failed: invalid path or filesystem full.";
            else { is_new = dirty = 0; status = "Saved in RAM. Use disk save for persistence."; }
        } else if (key == KEY_LEFT) edit_buffer_left(&buffer);
        else if (key == KEY_RIGHT) edit_buffer_right(&buffer);
        else if (key == KEY_UP) edit_buffer_up(&buffer);
        else if (key == KEY_DOWN) edit_buffer_down(&buffer);
        else if (key == '\b') { if (edit_buffer_backspace(&buffer)) dirty = 1; }
        else if (key == KEY_DELETE) { if (edit_buffer_delete(&buffer)) dirty = 1; }
        else if (key == '\n' || (key >= ' ' && key <= '~')) {
            if (edit_buffer_insert(&buffer, key) < 0) status = "File full (1023 bytes).";
            else dirty = 1;
        }
    }
    vga_restore(&screen_before); vga_cursor_visible(1);
}
