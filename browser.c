#include "browser.h"
#include "fs.h"
#include "keyboard.h"
#include "vga.h"
#include <stddef.h>

#define LIST_ROWS 15u
#define VIEW_ROWS 17u
#define VIEW_WIDTH 74u

static struct vga_snapshot saved_screen;

static void fill(unsigned int x, unsigned int y, unsigned int w, unsigned int h,
                 unsigned char fg, unsigned char bg)
{
    for (unsigned int row = 0; row < h; ++row)
        for (unsigned int col = 0; col < w; ++col)
            vga_draw_cell(x + col, y + row, ' ', fg, bg);
}
static char printable(char c)
{
    unsigned char u = (unsigned char)c;
    return u >= 32 && u <= 126 ? c : '.';
}
static void text(unsigned int x, unsigned int y, const char *s, unsigned int limit,
                 unsigned char fg, unsigned char bg)
{
    while (*s && limit-- && x < VGA_WIDTH) vga_draw_cell(x++, y, printable(*s++), fg, bg);
}
static void box(unsigned int x, unsigned int y, unsigned int w, unsigned int h)
{
    const unsigned char fg = VGA_LIGHT_GREY, bg = VGA_BLACK;
    vga_draw_cell(x, y, (char)0xC9, fg, bg);
    vga_draw_cell(x + w - 1, y, (char)0xBB, fg, bg);
    vga_draw_cell(x, y + h - 1, (char)0xC8, fg, bg);
    vga_draw_cell(x + w - 1, y + h - 1, (char)0xBC, fg, bg);
    for (unsigned int i = 1; i + 1 < w; ++i) {
        vga_draw_cell(x + i, y, (char)0xCD, fg, bg);
        vga_draw_cell(x + i, y + h - 1, (char)0xCD, fg, bg);
    }
    for (unsigned int i = 1; i + 1 < h; ++i) {
        vga_draw_cell(x, y + i, (char)0xBA, fg, bg);
        vga_draw_cell(x + w - 1, y + i, (char)0xBA, fg, bg);
    }
}
static void header(const char *title)
{
    fill(0, 0, VGA_WIDTH, VGA_HEIGHT, VGA_LIGHT_GREY, VGA_BLACK);
    fill(0, 0, VGA_WIDTH, 1, VGA_WHITE, VGA_BLUE);
    text(2, 0, "BOREAL", 8, VGA_WHITE, VGA_BLUE);
    text(11, 0, title, 40, VGA_LIGHT_CYAN, VGA_BLUE);
    text(64, 0, "tty1  /  x86", 14, VGA_WHITE, VGA_BLUE);
    fill(0, 24, VGA_WIDTH, 1, VGA_WHITE, VGA_BLUE);
}
/* Draw only the tail of deep paths; all filesystem names remain bounded. */
static void path(int node, unsigned int x, unsigned int y, unsigned int width)
{
    int parts[FS_MAX_NODES];
    char result[FS_MAX_NODES * (FS_NAME_MAX + 1) + 1];
    unsigned int count = 0, n = 0;
    while (node && count < FS_MAX_NODES) { parts[count++] = node; node = fs_parent(node); }
    result[n++] = '/';
    while (count) {
        const char *name = fs_name(parts[--count]);
        while (*name) result[n++] = *name++;
        if (count) result[n++] = '/';
    }
    result[n] = 0;
    if (n > width) {
        text(x, y, "...", 3, VGA_LIGHT_CYAN, VGA_BLACK);
        text(x + 3, y, result + n - (width - 3), width - 3, VGA_LIGHT_CYAN, VGA_BLACK);
    } else text(x, y, result, width, VGA_LIGHT_CYAN, VGA_BLACK);
}
/* Render wrapped text without interpreting file contents as terminal controls.
   Return the number of visual rows, for scroll limits. */
static unsigned int file_text(const char *s, unsigned int skip, unsigned int x,
                              unsigned int y, unsigned int width, unsigned int height)
{
    unsigned int line = 0, col = 0;
    if (!*s) return 0;
    while (*s) {
        char c = *s++;
        if (c == '\n') { ++line; col = 0; continue; }
        if (col == width) { ++line; col = 0; }
        if (line >= skip && line - skip < height)
            vga_draw_cell(x + col, y + line - skip, printable(c), VGA_WHITE, VGA_BLACK);
        ++col;
    }
    return line + (col != 0);
}
static unsigned int child_count(int dir)
{
    unsigned int count = 0;
    while (fs_child_at(dir, count) >= 0) ++count;
    return count;
}
static void draw_browser(int dir, unsigned int selected, unsigned int top, unsigned int count)
{
    header("FILE BROWSER");
    box(0, 2, 38, 21); box(39, 2, 41, 21);
    text(3, 2, " DIRECTORY ", 12, VGA_LIGHT_CYAN, VGA_BLACK);
    text(42, 2, " DETAILS ", 10, VGA_LIGHT_CYAN, VGA_BLACK);
    path(dir, 3, 3, 32);
    if (!count) text(3, 6, "(empty directory)", 32, VGA_DARK_GREY, VGA_BLACK);
    for (unsigned int i = 0; i < LIST_ROWS && top + i < count; ++i) {
        int node = fs_child_at(dir, top + i);
        int active = top + i == selected;
        unsigned char bg = active ? VGA_BLUE : VGA_BLACK;
        fill(2, 5 + i, 34, 1, VGA_WHITE, bg);
        text(3, 5 + i, active ? ">" : " ", 1, VGA_LIGHT_CYAN, bg);
        text(5, 5 + i, fs_is_dir(node) ? "[D]" : "[F]", 3, VGA_LIGHT_BROWN, bg);
        text(9, 5 + i, fs_name(node), 26, VGA_WHITE, bg);
    }
    text(3, 21, "RAM only; disk save is manual", 32, VGA_LIGHT_BROWN, VGA_BLACK);
    if (count) {
        int node = fs_child_at(dir, selected);
        text(42, 4, fs_is_dir(node) ? "DIRECTORY" : "TEXT FILE", 34, VGA_LIGHT_BROWN, VGA_BLACK);
        text(42, 6, fs_name(node), 34, VGA_WHITE, VGA_BLACK);
        if (fs_is_dir(node)) text(42, 9, "Enter to open directory", 35, VGA_LIGHT_GREY, VGA_BLACK);
        else {
            const char *contents = fs_read(node);
            text(42, 8, "PREVIEW", 35, VGA_LIGHT_CYAN, VGA_BLACK);
            if (!*contents) text(42, 10, "(empty file)", 35, VGA_DARK_GREY, VGA_BLACK);
            else file_text(contents, 0, 42, 10, 35, 9);
            text(42, 21, "Enter to read / scroll", 35, VGA_LIGHT_GREY, VGA_BLACK);
        }
    } else text(42, 5, "No item selected", 35, VGA_DARK_GREY, VGA_BLACK);
    text(2, 24, "UP/DOWN Select", 18, VGA_WHITE, VGA_BLUE);
    text(22, 24, "ENTER Open", 14, VGA_WHITE, VGA_BLUE);
    text(42, 24, "BACKSPACE Parent", 18, VGA_WHITE, VGA_BLUE);
    text(66, 24, "ESC Return", 12, VGA_WHITE, VGA_BLUE);
}
static void view_file(int node)
{
    const char *contents = fs_read(node);
    unsigned int offset = 0;
    for (;;) {
        header("FILE VIEWER  /  READ ONLY");
        box(0, 2, 80, 21);
        text(3, 2, " FILE ", 8, VGA_LIGHT_CYAN, VGA_BLACK);
        path(node, 3, 3, 74);
        unsigned int rows = file_text(contents, offset, 3, 5, VIEW_WIDTH, VIEW_ROWS);
        if (!*contents) text(3, 5, "(empty file)", 74, VGA_DARK_GREY, VGA_BLACK);
        text(2, 24, "UP/DOWN Scroll", 18, VGA_WHITE, VGA_BLUE);
        text(45, 24, "ESC / BACKSPACE Back", 25, VGA_WHITE, VGA_BLUE);
        char key = keyboard_getchar();
        if (key == KEY_ESCAPE || key == '\b') break;
        if (key == KEY_UP && offset) --offset;
        if (key == KEY_DOWN && offset + VIEW_ROWS < rows) ++offset;
    }
}
void browser_run(void)
{
    int dir = fs_cwd();
    unsigned int selected = 0, top = 0;
    vga_capture(&saved_screen);
    vga_cursor_visible(0);
    for (;;) {
        unsigned int count = child_count(dir);
        draw_browser(dir, selected, top, count);
        char key = keyboard_getchar();
        if (key == KEY_ESCAPE) break;
        if (key == KEY_UP && selected) --selected;
        else if (key == KEY_DOWN && selected + 1 < count) ++selected;
        else if (key == '\b' || key == KEY_LEFT) {
            dir = fs_parent(dir); selected = top = 0;
        } else if ((key == '\n' || key == KEY_RIGHT) && count) {
            int node = fs_child_at(dir, selected);
            if (fs_is_dir(node)) { dir = node; selected = top = 0; }
            else if (key == '\n') view_file(node);
        }
        if (selected < top) top = selected;
        if (selected >= top + LIST_ROWS) top = selected - LIST_ROWS + 1;
    }
    vga_restore(&saved_screen);
    vga_cursor_visible(1);
}
