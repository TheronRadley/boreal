#include "snapshot_browser.h"
#include "fs.h"
#include "keyboard.h"
#include "vga.h"
#include <stdint.h>

#define LIST_ROWS 15u
#define VIEW_WIDTH 74u
#define VIEW_ROWS 17u
#define COMPARE_WIDTH 32u
#define COMPARE_ROWS 16u
static struct vga_snapshot saved_screen;

static void fill(unsigned int x, unsigned int y, unsigned int w, unsigned int h, uint8_t fg, uint8_t bg)
{
    for (unsigned int dy = 0; dy < h; ++dy)
        for (unsigned int dx = 0; dx < w; ++dx) vga_draw_cell(x + dx, y + dy, ' ', fg, bg);
}
static void text(unsigned int x, unsigned int y, const char *s, unsigned int width, uint8_t fg, uint8_t bg)
{
    while (*s && width--) {
        unsigned char c = (unsigned char)*s++;
        vga_draw_cell(x++, y, c >= 32 && c <= 126 ? (char)c : '.', fg, bg);
    }
}
static void box(unsigned int x, unsigned int w)
{
    const uint8_t fg = VGA_LIGHT_GREY, bg = VGA_BLACK;
    vga_draw_cell(x, 2, (char)0xC9, fg, bg); vga_draw_cell(x + w - 1, 2, (char)0xBB, fg, bg);
    vga_draw_cell(x, 22, (char)0xC8, fg, bg); vga_draw_cell(x + w - 1, 22, (char)0xBC, fg, bg);
    for (unsigned int i = 1; i + 1 < w; ++i) {
        vga_draw_cell(x + i, 2, (char)0xCD, fg, bg); vga_draw_cell(x + i, 22, (char)0xCD, fg, bg);
    }
    for (unsigned int y = 3; y < 22; ++y) {
        vga_draw_cell(x, y, (char)0xBA, fg, bg); vga_draw_cell(x + w - 1, y, (char)0xBA, fg, bg);
    }
}
static void header(const char *title)
{
    fill(0, 0, VGA_WIDTH, VGA_HEIGHT, VGA_LIGHT_GREY, VGA_BLACK);
    fill(0, 0, VGA_WIDTH, 1, VGA_WHITE, VGA_BLUE);
    text(2, 0, "BOREAL", 8, VGA_WHITE, VGA_BLUE);
    text(11, 0, title, 36, VGA_LIGHT_CYAN, VGA_BLUE);
    text(58, 0, "DISK READ ONLY", 20, VGA_WHITE, VGA_BLUE);
    fill(0, 24, VGA_WIDTH, 1, VGA_WHITE, VGA_BLUE);
}
static void number(unsigned int x, unsigned int y, uint32_t value)
{
    char digits[10]; unsigned int count = 0;
    do { digits[count++] = (char)('0' + value % 10); value /= 10; } while (value);
    for (unsigned int i = 0; i < count; ++i)
        vga_draw_cell(x + i, y, digits[count - i - 1], VGA_WHITE, VGA_BLACK);
}
static void path(const uint8_t *data, int node, unsigned int x, unsigned int y, unsigned int width)
{
    char result[FS_PATH_MAX];
    if (fs_snapshot_get_path(data, node, result, sizeof(result)) < 0) {
        text(x, y, "(invalid path)", width, VGA_LIGHT_RED, VGA_BLACK); return;
    }
    unsigned int len = 0; while (result[len]) ++len;
    if (len > width) {
        text(x, y, "...", 3, VGA_LIGHT_CYAN, VGA_BLACK);
        text(x + 3, y, result + len - (width - 3), width - 3, VGA_LIGHT_CYAN, VGA_BLACK);
    } else text(x, y, result, width, VGA_LIGHT_CYAN, VGA_BLACK);
}
static unsigned int file_text(const char *s, unsigned int skip, unsigned int x, unsigned int y,
                              unsigned int width, unsigned int height)
{
    unsigned int row = 0, col = 0;
    while (*s) {
        unsigned char c = (unsigned char)*s++;
        if (c == '\n') { ++row; col = 0; continue; }
        if (col == width) { ++row; col = 0; }
        if (row >= skip && row - skip < height)
            vga_draw_cell(x + col, y + row - skip, c >= 32 && c <= 126 ? (char)c : '.', VGA_WHITE, VGA_BLACK);
        ++col;
    }
    return row + (col != 0);
}
static void view_file(const uint8_t *data, int node)
{
    const char *contents = fs_snapshot_read(data, node);
    unsigned int offset = 0;
    for (;;) {
        header("SNAPSHOT FILE"); box(0, 80);
        text(3, 2, " SAVED FILE ", 12, VGA_LIGHT_CYAN, VGA_BLACK);
        path(data, node, 3, 3, 74);
        unsigned int rows = file_text(contents, offset, 3, 5, VIEW_WIDTH, VIEW_ROWS);
        if (!*contents) text(3, 5, "(empty file)", 74, VGA_DARK_GREY, VGA_BLACK);
        text(2, 24, "UP/DOWN Scroll    ESC / BACKSPACE Back", 76, VGA_WHITE, VGA_BLUE);
        char key = keyboard_getchar();
        if (key == KEY_ESCAPE || key == '\b') break;
        if (key == KEY_UP && offset) --offset;
        else if (key == KEY_DOWN && offset + VIEW_ROWS < rows) ++offset;
    }
}
/* Compare by absolute path, not the shell's current directory. This is an
   aligned byte view, not a line diff: insertions shift subsequent bytes. */
static unsigned int byte_length(const char *s)
{
    unsigned int n = 0;
    while (s[n]) ++n;
    return n;
}
static void compare_bytes(const char *s, unsigned int length, const char *other,
                          unsigned int other_length, unsigned int start, unsigned int x)
{
    for (unsigned int i = 0; i < COMPARE_WIDTH * COMPARE_ROWS && start + i < length; ++i) {
        unsigned int pos = start + i;
        unsigned char c = (unsigned char)s[pos];
        int changed = other && (pos >= other_length || c != (unsigned char)other[pos]);
        vga_draw_cell(x + i % COMPARE_WIDTH, 5 + i / COMPARE_WIDTH,
                      c >= 32 && c <= 126 ? (char)c : '.',
                      changed ? VGA_LIGHT_RED : VGA_WHITE, VGA_BLACK);
    }
}
static void compare_file(const uint8_t *data, int node, unsigned int slot, uint32_t generation)
{
    char saved_path[FS_PATH_MAX];
    const char *saved = fs_snapshot_read(data, node);
    if (!saved || fs_snapshot_get_path(data, node, saved_path, sizeof(saved_path)) < 0) return;
    int live_node = fs_resolve(saved_path);
    const char *live = live_node >= 0 ? fs_read(live_node) : 0;
    unsigned int saved_len = byte_length(saved), live_len = live ? byte_length(live) : 0;
    unsigned int first = 0, offset = 0;
    if (live) while (first < saved_len && first < live_len && saved[first] == live[first]) ++first;
    int differs = live && (first < saved_len || first < live_len);
    unsigned int max_len = saved_len > live_len ? saved_len : live_len;
    for (;;) {
        header("FILE COMPARISON"); box(0, 39); box(39, 41);
        text(2, 1, "Path:", 5, VGA_LIGHT_BROWN, VGA_BLACK);
        path(data, node, 8, 1, 70);
        text(3, 2, " SAVED SLOT ", 13, VGA_LIGHT_CYAN, VGA_BLACK);
        number(16, 2, slot);
        text(19, 2, "Gen", 3, VGA_LIGHT_GREY, VGA_BLACK); number(23, 2, generation);
        text(42, 2, " SAME PATH IN RAM ", 19, VGA_LIGHT_CYAN, VGA_BLACK);
        text(3, 3, "Bytes:", 6, VGA_LIGHT_GREY, VGA_BLACK); number(10, 3, saved_len);
        if (live) { text(42, 3, "Bytes:", 6, VGA_LIGHT_GREY, VGA_BLACK); number(49, 3, live_len); }
        else text(42, 3, live_node < 0 ? "RAM path missing" : "RAM is a directory", 35, VGA_LIGHT_BROWN, VGA_BLACK);
        text(3, 4, "BYTE-ALIGNED CONTENT", 32, VGA_LIGHT_BROWN, VGA_BLACK);
        text(42, 4, "BYTE-ALIGNED CONTENT", 32, VGA_LIGHT_BROWN, VGA_BLACK);
        if (!saved_len) text(3, 5, "(empty file)", 32, VGA_DARK_GREY, VGA_BLACK);
        else compare_bytes(saved, saved_len, live, live_len, offset, 3);
        if (live && !live_len) text(42, 5, "(empty file)", 32, VGA_DARK_GREY, VGA_BLACK);
        else if (live) compare_bytes(live, live_len, saved, saved_len, offset, 42);
        text(3, 21, "Window starts at byte:", 23, VGA_LIGHT_GREY, VGA_BLACK); number(26, 21, offset);
        if (live) {
            text(42, 21, differs ? "First difference byte:" : "Contents identical", 23,
                 differs ? VGA_LIGHT_BROWN : VGA_LIGHT_GREEN, VGA_BLACK);
            if (differs) number(65, 21, first);
        }
        text(2, 23, "Red = different; dots = non-printable. Offsets start at 0; not a line diff.", 76, VGA_LIGHT_BROWN, VGA_BLACK);
        text(2, 24, "UP/DOWN Scroll 32 bytes   ESC / BACKSPACE Back   No changes made", 76, VGA_WHITE, VGA_BLUE);
        char key = keyboard_getchar();
        if (key == KEY_ESCAPE || key == '\b') break;
        if (key == KEY_UP && offset >= COMPARE_WIDTH) offset -= COMPARE_WIDTH;
        else if (key == KEY_DOWN && offset + COMPARE_WIDTH * COMPARE_ROWS < max_len) offset += COMPARE_WIDTH;
    }
}
static unsigned int child_count(const uint8_t *data, int dir)
{
    unsigned int count = 0;
    while (fs_snapshot_child_at(data, dir, count) >= 0) ++count;
    return count;
}
static void draw(const uint8_t *data, unsigned int slot, uint32_t generation, int dir,
                 unsigned int selected, unsigned int top, unsigned int count, const char *status)
{
    header("SNAPSHOT BROWSER"); box(0, 38); box(39, 41);
    text(3, 2, " SAVED DIRECTORY ", 18, VGA_LIGHT_CYAN, VGA_BLACK);
    text(42, 2, " DETAILS ", 10, VGA_LIGHT_CYAN, VGA_BLACK);
    path(data, dir, 3, 3, 32);
    text(42, 3, "Slot:", 5, VGA_LIGHT_GREY, VGA_BLACK); number(48, 3, slot);
    text(52, 3, "Generation:", 11, VGA_LIGHT_GREY, VGA_BLACK); number(64, 3, generation);
    if (!count) text(3, 6, "(empty directory)", 32, VGA_DARK_GREY, VGA_BLACK);
    for (unsigned int i = 0; i < LIST_ROWS && top + i < count; ++i) {
        int node = fs_snapshot_child_at(data, dir, top + i);
        uint8_t bg = top + i == selected ? VGA_BLUE : VGA_BLACK;
        fill(2, 5 + i, 34, 1, VGA_WHITE, bg);
        text(3, 5 + i, top + i == selected ? ">" : " ", 1, VGA_LIGHT_CYAN, bg);
        text(5, 5 + i, fs_snapshot_is_dir(data, node) ? "[D]" : "[F]", 3, VGA_LIGHT_BROWN, bg);
        text(9, 5 + i, fs_snapshot_name(data, node), 26, VGA_WHITE, bg);
    }
    text(3, 21, "BACKSPACE / LEFT   parent", 32, VGA_LIGHT_BROWN, VGA_BLACK);
    if (count) {
        int node = fs_snapshot_child_at(data, dir, selected);
        text(42, 5, fs_snapshot_is_dir(data, node) ? "DIRECTORY" : "TEXT FILE", 35, VGA_LIGHT_BROWN, VGA_BLACK);
        text(42, 7, fs_snapshot_name(data, node), 35, VGA_WHITE, VGA_BLACK);
        if (fs_snapshot_is_dir(data, node)) text(42, 10, "Enter to open directory", 35, VGA_LIGHT_GREY, VGA_BLACK);
        else {
            const char *contents = fs_snapshot_read(data, node);
            text(42, 9, "PREVIEW", 35, VGA_LIGHT_CYAN, VGA_BLACK);
            if (!*contents) text(42, 10, "(empty file)", 35, VGA_DARK_GREY, VGA_BLACK);
            else file_text(contents, 0, 42, 10, 35, 9);
            text(42, 21, "Enter opens full saved file", 35, VGA_LIGHT_GREY, VGA_BLACK);
        }
    } else text(42, 5, "No item selected", 35, VGA_DARK_GREY, VGA_BLACK);
    text(2, 23, status ? status : "C compares same path in RAM; R restores. Disk is never written.", 76, VGA_LIGHT_BROWN, VGA_BLACK);
    text(2, 24, "UP/DOWN Select  ENTER Open  C Compare  R Restore  BACKSPACE Parent  ESC", 76, VGA_WHITE, VGA_BLUE);
}
/* Show the tail of a deep destination, explicitly marking truncation. */
static void ram_path(unsigned int x, unsigned int y, unsigned int width)
{
    char result[FS_PATH_MAX];
    if (fs_get_path(fs_cwd(), result, sizeof(result)) < 0) {
        text(x, y, "(invalid path)", width, VGA_LIGHT_RED, VGA_BLACK); return;
    }
    unsigned int len = 0; while (result[len]) ++len;
    if (len > width) {
        text(x, y, "...", 3, VGA_LIGHT_CYAN, VGA_BLACK);
        text(x + 3, y, result + len - (width - 3), width - 3, VGA_LIGHT_CYAN, VGA_BLACK);
    } else text(x, y, result, width, VGA_LIGHT_CYAN, VGA_BLACK);
}
static void restore_screen(const uint8_t *data, int node, const char *name, const char *error, int confirm)
{
    header("RESTORE FILE TO RAM"); box(0, 80);
    text(3, 2, " RECOVER ONE FILE ", 18, VGA_LIGHT_CYAN, VGA_BLACK);
    text(3, 4, "Saved source:", 74, VGA_LIGHT_BROWN, VGA_BLACK);
    path(data, node, 3, 5, 74);
    text(3, 7, "Destination directory (shell current directory):", 74, VGA_LIGHT_BROWN, VGA_BLACK);
    ram_path(3, 8, 74);
    text(3, 10, "Restore as:", 15, VGA_LIGHT_CYAN, VGA_BLACK);
    text(3, 11, name, FS_NAME_MAX, VGA_WHITE, VGA_BLACK);
    if (!confirm) {
        unsigned int len = 0; while (name[len]) ++len;
        vga_draw_cell(3 + len, 11, ' ', VGA_BLACK, VGA_LIGHT_CYAN);
    }
    text(3, 14, "Never overwrites an existing file or directory.", 74, VGA_LIGHT_GREY, VGA_BLACK);
    text(3, 15, "RAM only: use disk save separately to persist.", 74, VGA_LIGHT_BROWN, VGA_BLACK);
    if (error) text(2, 23, error, 76, VGA_LIGHT_RED, VGA_BLACK);
    text(2, 24, confirm ? "Y Restore to RAM   N / ESC Cancel" :
         "Edit name  ENTER Review  BACKSPACE Erase  ESC Cancel", 76, VGA_WHITE, VGA_BLUE);
}
static int restore_file(const uint8_t *data, int node)
{
    char name[FS_NAME_MAX + 1], target[FS_PATH_MAX];
    const char *source_name = fs_snapshot_name(data, node);
    unsigned int len = 0;
    while (source_name[len] && len < FS_NAME_MAX) { name[len] = source_name[len]; ++len; }
    name[len] = '\0';
    const char *error = 0;
    for (;;) {
        restore_screen(data, node, name, error, 0);
        char key = keyboard_getchar();
        if (key == KEY_ESCAPE) return 0;
        if (key == '\b') { if (len) name[--len] = '\0'; error = 0; continue; }
        if (key == '\n') {
            int valid = len && name[0] != ' ' && name[len - 1] != ' ' &&
                        !(len == 1 && name[0] == '.') &&
                        !(len == 2 && name[0] == '.' && name[1] == '.');
            for (unsigned int i = 0; i < len; ++i)
                if (name[i] < ' ' || name[i] > '~' || name[i] == '/') valid = 0;
            if (!valid) { error = "Invalid name; no slash or leading/trailing spaces."; continue; }
            if (fs_get_path(fs_cwd(), target, sizeof(target)) < 0) return -1;
            size_t pos = 0; while (target[pos]) ++pos;
            size_t slash = pos > 1 ? 1u : 0u;
            if (pos + slash + len + 1 > sizeof(target)) { error = "Destination path is too long."; continue; }
            if (slash) target[pos++] = '/';
            for (unsigned int i = 0; i <= len; ++i) target[pos + i] = name[i];
            if (fs_resolve(target) >= 0) { error = "Name already exists in RAM; choose another."; continue; }
            restore_screen(data, node, name, "Confirm the source, destination and filename before restoring.", 1);
            for (;;) {
                key = keyboard_getchar();
                if (key == 'n' || key == 'N' || key == KEY_ESCAPE) return 0;
                if (key == 'y' || key == 'Y') return fs_restore_snapshot_file(data, node, target) == 0 ? 1 : -1;
            }
        }
        if (key == '/') error = "A filename cannot contain a slash.";
        else if (key >= ' ' && key <= '~') {
            if (len == FS_NAME_MAX) error = "Name is full (31 characters).";
            else { name[len++] = key; name[len] = '\0'; error = 0; }
        }
    }
}
int snapshot_browser_run(const uint8_t *data, unsigned int slot, uint32_t generation)
{
    if (!data || !fs_snapshot_valid(data)) return -1;
    int dir = 0, restored = 0; unsigned int selected = 0, top = 0;
    const char *status = 0;
    vga_capture(&saved_screen); vga_cursor_visible(0);
    for (;;) {
        unsigned int count = child_count(data, dir);
        if (selected >= count) selected = count ? count - 1 : 0;
        if (selected < top) top = selected;
        if (selected >= top + LIST_ROWS) top = selected - LIST_ROWS + 1;
        draw(data, slot, generation, dir, selected, top, count, status);
        char key = keyboard_getchar();
        if (key == KEY_ESCAPE) break;
        status = 0;
        if (key == KEY_UP && selected) --selected;
        else if (key == KEY_DOWN && selected + 1 < count) ++selected;
        else if (key == '\b' || key == KEY_LEFT) {
            dir = fs_snapshot_parent_node(data, dir); selected = top = 0;
        } else if (key == 'c' || key == 'C') {
            int node = count ? fs_snapshot_child_at(data, dir, selected) : -1;
            if (!fs_snapshot_read(data, node)) status = "Select a file to compare; directories are not supported.";
            else compare_file(data, node, slot, generation);
        } else if (key == 'r' || key == 'R') {
            int node = count ? fs_snapshot_child_at(data, dir, selected) : -1;
            if (!fs_snapshot_read(data, node)) status = "Select a file to restore; directories are not supported.";
            else {
                int result = restore_file(data, node);
                if (result > 0) { restored = 1; status = "Restored to RAM; use disk save to persist."; }
                else if (!result) status = "Restore cancelled; RAM files unchanged.";
                else status = "Restore failed; RAM may be full or destination invalid.";
            }
        } else if ((key == '\n' || key == KEY_RIGHT) && count) {
            int node = fs_snapshot_child_at(data, dir, selected);
            if (fs_snapshot_is_dir(data, node)) { dir = node; selected = top = 0; }
            else if (key == '\n') view_file(data, node);
        }
    }
    vga_restore(&saved_screen); vga_cursor_visible(1); return restored;
}
