#include "browser.h"
#include "fs.h"
#include "keyboard.h"
#include "editor.h"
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
    char result[FS_PATH_MAX];
    if (fs_get_path(node, result, sizeof(result)) < 0) {
        text(x, y, "(invalid path)", width, VGA_LIGHT_RED, VGA_BLACK); return;
    }
    unsigned int n = 0;
    while (result[n]) ++n;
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
static void number(unsigned int x, unsigned int y, unsigned int value)
{
    char digits[11]; unsigned int count = 0;
    do { digits[count++] = (char)('0' + value % 10); value /= 10; } while (value);
    for (unsigned int i = 0; i < count; ++i)
        vga_draw_cell(x + i, y, digits[count - i - 1], VGA_WHITE, VGA_BLACK);
}
static unsigned int child_count(int dir)
{
    unsigned int count = 0;
    while (fs_child_at(dir, count) >= 0) ++count;
    return count;
}
static void draw_browser(int dir, unsigned int selected, unsigned int top, unsigned int count,
                         const char *status, int clip_mode, const char *clip_name)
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
    text(3, 20, clip_mode == 1 ? "COPY:" : (clip_mode == 2 ? "MOVE:" : "Clipboard: empty"),
         16, VGA_LIGHT_CYAN, VGA_BLACK);
    if (clip_mode) text(9, 20, clip_name, 25, VGA_WHITE, VGA_BLACK);
    text(3, 21, "BACKSPACE / LEFT   parent", 32, VGA_LIGHT_BROWN, VGA_BLACK);
    if (count) {
        int node = fs_child_at(dir, selected);
        text(42, 4, fs_is_dir(node) ? "DIRECTORY" : "TEXT FILE", 34, VGA_LIGHT_BROWN, VGA_BLACK);
        text(42, 6, fs_name(node), 34, VGA_WHITE, VGA_BLACK);
        if (fs_is_dir(node)) text(42, 9, "Enter to open directory", 35, VGA_LIGHT_GREY, VGA_BLACK);
        else {
            const char *contents = fs_read(node);
            text(42, 8, "Bytes:", 6, VGA_LIGHT_GREY, VGA_BLACK);
            unsigned int size = 0; while (contents[size]) ++size;
            number(49, 8, size);
            text(42, 9, "PREVIEW", 35, VGA_LIGHT_CYAN, VGA_BLACK);
            if (!*contents) text(42, 10, "(empty file)", 35, VGA_DARK_GREY, VGA_BLACK);
            else file_text(contents, 0, 42, 10, 35, 9);
            text(42, 21, "Enter read   E edit", 35, VGA_LIGHT_GREY, VGA_BLACK);
        }
    } else text(42, 5, "No item selected", 35, VGA_DARK_GREY, VGA_BLACK);
    text(2, 23, status ? status : "C Copy  X Move  P Paste  |  RAM only; disk save persists.", 76,
         VGA_LIGHT_BROWN, VGA_BLACK);
    text(1, 24, "Arrows Move  Enter Open  E Edit  N New  M Dir  R Rename  D Delete  Esc Exit",
         78, VGA_WHITE, VGA_BLUE);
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
/* Input is a single component, not a path. Existing names may contain spaces;
   reject ambiguous leading/trailing spaces for new names. */
static int ask_name(const char *label, char *name)
{
    unsigned int len = 0;
    const char *error = 0;
    name[0] = '\0';
    for (;;) {
        fill(0, 23, VGA_WIDTH, 1, VGA_LIGHT_GREY, VGA_BLACK);
        fill(0, 24, VGA_WIDTH, 1, VGA_WHITE, VGA_BLUE);
        text(2, 23, label, 16, VGA_LIGHT_CYAN, VGA_BLACK);
        text(19, 23, name, FS_NAME_MAX, VGA_WHITE, VGA_BLACK);
        vga_draw_cell(19 + len, 23, ' ', VGA_BLACK, VGA_LIGHT_CYAN);
        if (error) text(53, 23, error, 26, VGA_LIGHT_RED, VGA_BLACK);
        text(2, 24, "ENTER Confirm  ESC Cancel  BACKSPACE Erase  Max 31 characters", 76,
             VGA_WHITE, VGA_BLUE);
        char key = keyboard_getchar();
        if (key == KEY_ESCAPE) return 0;
        if (key == '\n') {
            if (!len || name[0] == ' ' || name[len - 1] == ' ' ||
                (len == 1 && name[0] == '.') ||
                (len == 2 && name[0] == '.' && name[1] == '.')) {
                error = "Invalid name"; continue;
            }
            return 1;
        }
        if (key == '\b') { if (len) name[--len] = '\0'; error = 0; }
        else if (key == '/') error = "No slash in a name";
        else if (key >= ' ' && key <= '~') {
            if (len == FS_NAME_MAX) error = "Name is full";
            else { name[len++] = key; name[len] = '\0'; error = 0; }
        }
    }
}
static int confirm_delete(void)
{
    fill(0, 23, VGA_WIDTH, 1, VGA_LIGHT_GREY, VGA_BLACK);
    text(2, 23, "Delete selected entry from RAM? Y / N", 76, VGA_LIGHT_RED, VGA_BLACK);
    for (;;) {
        char key = keyboard_getchar();
        if (key == 'y' || key == 'Y') return 1;
        if (key == 'n' || key == 'N' || key == KEY_ESCAPE) return 0;
    }
}
static int child_path(int dir, const char *name, char *out, size_t capacity)
{
    if (fs_get_path(dir, out, capacity) < 0) return -1;
    size_t len = 0, extra = 0;
    while (out[len]) ++len;
    while (name[extra]) ++extra;
    size_t slash = len > 1 ? 1u : 0u;
    if (len + slash + extra + 1 > capacity) return -1;
    if (slash) out[len++] = '/';
    for (size_t i = 0; i <= extra; ++i) out[len + i] = name[i];
    return 0;
}
static void select_node(int dir, int node, unsigned int *selected)
{
    for (unsigned int i = 0; i < FS_MAX_NODES; ++i) {
        int child = fs_child_at(dir, i);
        if (child < 0) break;
        if (child == node) { *selected = i; break; }
    }
}
void browser_run(void)
{
    int dir = fs_cwd();
    unsigned int selected = 0, top = 0;
    const char *status = 0;
    char source[FS_PATH_MAX], target[FS_PATH_MAX], name[FS_NAME_MAX + 1];
    char clip_path[FS_PATH_MAX], clip_name[FS_NAME_MAX + 1];
    int clip_mode = 0; /* 1 = copy file; 2 = move file or directory. */
    clip_path[0] = clip_name[0] = '\0';
    vga_capture(&saved_screen);
    vga_cursor_visible(0);
    for (;;) {
        unsigned int count = child_count(dir);
        if (selected >= count) selected = count ? count - 1 : 0;
        if (selected < top) top = selected;
        if (selected >= top + LIST_ROWS) top = selected - LIST_ROWS + 1;
        draw_browser(dir, selected, top, count, status, clip_mode, clip_name);
        char key = keyboard_getchar();
        if (key == KEY_ESCAPE) break;
        status = 0;
        if (key == KEY_UP && selected) --selected;
        else if (key == KEY_DOWN && selected + 1 < count) ++selected;
        else if (key == '\b' || key == KEY_LEFT) {
            dir = fs_parent(dir); selected = top = 0;
        } else if ((key == '\n' || key == KEY_RIGHT) && count) {
            int node = fs_child_at(dir, selected);
            if (fs_is_dir(node)) { dir = node; selected = top = 0; }
            else if (key == '\n') view_file(node);
        } else if ((key == 'e' || key == 'E') && count) {
            int node = fs_child_at(dir, selected);
            if (fs_is_dir(node)) status = "Select a file to edit.";
            else if (fs_get_path(node, source, sizeof(source)) < 0) status = "Cannot resolve path.";
            else { editor_run(source); vga_cursor_visible(0); clip_mode = 0; }
        } else if (key == 'n' || key == 'N' || key == 'm' || key == 'M') {
            int file = key == 'n' || key == 'N';
            if (!ask_name(file ? "New file:" : "New directory:", name)) status = "Cancelled.";
            else if (child_path(dir, name, target, sizeof(target)) < 0) status = "Path too long.";
            else if (fs_resolve(target) >= 0) status = "Name already exists; no changes made.";
            else if (file) {
                editor_run(target); vga_cursor_visible(0); clip_mode = 0;
                int node = fs_resolve(target);
                if (node >= 0) { select_node(dir, node, &selected); status = "File saved in RAM; use disk save."; }
                else status = "No file created.";
            } else {
                int node = fs_mkdir(target);
                if (node < 0) status = "Cannot create directory (filesystem full or invalid).";
                else { clip_mode = 0; select_node(dir, node, &selected); status = "Directory created in RAM; use disk save."; }
            }
        } else if ((key == 'r' || key == 'R') && count) {
            int node = fs_child_at(dir, selected);
            if (fs_get_path(node, source, sizeof(source)) < 0) status = "Cannot resolve path.";
            else if (!ask_name("Rename to:", name)) status = "Cancelled.";
            else if (child_path(dir, name, target, sizeof(target)) < 0) status = "Path too long.";
            else if (fs_move(source, target) < 0) status = "Cannot rename; destination may already exist.";
            else { clip_mode = 0; status = "Renamed in RAM; use disk save."; }
        } else if ((key == 'd' || key == 'D') && count) {
            int node = fs_child_at(dir, selected);
            if (fs_get_path(node, source, sizeof(source)) < 0) status = "Cannot resolve path.";
            else if (!confirm_delete()) status = "Delete cancelled.";
            else if (fs_remove(source) < 0) status = "Cannot delete current or nonempty directory.";
            else { clip_mode = 0; status = "Deleted in RAM; use disk save."; }
        } else if ((key == 'c' || key == 'C' || key == 'x' || key == 'X') && count) {
            int node = fs_child_at(dir, selected);
            int copy_mode = key == 'c' || key == 'C';
            if (copy_mode && fs_is_dir(node)) status = "Copy supports files only; X can move directories.";
            else if (fs_get_path(node, clip_path, sizeof(clip_path)) < 0) status = "Cannot resolve path.";
            else {
                const char *p = fs_name(node); unsigned int i = 0;
                while (p[i] && i < FS_NAME_MAX) { clip_name[i] = p[i]; ++i; }
                clip_name[i] = '\0'; clip_mode = copy_mode ? 1 : 2;
                status = copy_mode ? "Copy selected. Open destination and press P." :
                                     "Move selected. Open destination and press P.";
            }
        } else if (key == 'p' || key == 'P') {
            if (!clip_mode) status = "Clipboard empty; select C copy or X move.";
            else if (child_path(dir, clip_name, target, sizeof(target)) < 0) status = "Destination path too long.";
            else if (fs_resolve(clip_path) < 0) { clip_mode = 0; status = "Source no longer exists; clipboard cleared."; }
            else if (fs_resolve(target) >= 0) status = "Destination exists; no changes made.";
            else {
                int moved = clip_mode == 2;
                int result = moved ? fs_move(clip_path, target) : fs_copy(clip_path, target);
                if (result < 0) status = "Cannot paste (full, invalid, or directory cycle).";
                else {
                    clip_mode = 0; select_node(dir, fs_resolve(target), &selected);
                    status = moved ? "Moved in RAM; use disk save." : "Copied in RAM; use disk save.";
                }
            }
        }
    }
    vga_restore(&saved_screen);
    vga_cursor_visible(1);
}
