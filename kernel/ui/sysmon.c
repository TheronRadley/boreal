#include "sysmon.h"
#include "fs.h"
#include "keyboard.h"
#include "log.h"
#include "memory.h"
#include "timer.h"
#include "vga.h"
#include <stdint.h>

#define LOG_WIDTH 35u
#define LOG_ROWS 15u
static struct vga_snapshot saved_screen;
static char log_text[LOG_CAPACITY + 1u];

static void fill(unsigned int x, unsigned int y, unsigned int w, unsigned int h, uint8_t fg, uint8_t bg)
{
    for (unsigned int dy = 0; dy < h; ++dy)
        for (unsigned int dx = 0; dx < w; ++dx) vga_draw_cell(x + dx, y + dy, ' ', fg, bg);
}
static void text(unsigned int x, unsigned int y, const char *s, unsigned int width, uint8_t fg, uint8_t bg)
{
    while (*s && width--) vga_draw_cell(x++, y, *s++, fg, bg);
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
static void number(unsigned int x, unsigned int y, uint32_t value)
{
    char digits[10]; unsigned int count = 0;
    do { digits[count++] = (char)('0' + value % 10); value /= 10; } while (value);
    for (unsigned int i = 0; i < count; ++i)
        vga_draw_cell(x + i, y, digits[count - i - 1], VGA_WHITE, VGA_BLACK);
}
/* Render from a stable copy, wrapping rather than interpreting control bytes.
   Return the visual row count, so scrolling cannot move beyond the end. */
static unsigned int log_rows(unsigned int offset)
{
    unsigned int row = 0, col = 0;
    const char *s = log_text;
    while (*s) {
        unsigned char c = (unsigned char)*s++;
        if (c == '\n') { ++row; col = 0; continue; }
        if (col == LOG_WIDTH) { ++row; col = 0; }
        if (row >= offset && row - offset < LOG_ROWS)
            vga_draw_cell(42 + col, 5 + row - offset, c >= 32 && c <= 126 ? (char)c : '.', VGA_WHITE, VGA_BLACK);
        ++col;
    }
    return row + (col != 0);
}
static unsigned int draw(unsigned int offset)
{
    fill(0, 0, VGA_WIDTH, VGA_HEIGHT, VGA_LIGHT_GREY, VGA_BLACK);
    fill(0, 0, VGA_WIDTH, 1, VGA_WHITE, VGA_BLUE);
    text(2, 0, "BOREAL", 8, VGA_WHITE, VGA_BLUE);
    text(11, 0, "SYSTEM MONITOR", 26, VGA_LIGHT_CYAN, VGA_BLUE);
    text(64, 0, "tty1  /  x86", 14, VGA_WHITE, VGA_BLUE);
    box(0, 39); box(39, 41);
    text(3, 2, " OVERVIEW ", 11, VGA_LIGHT_CYAN, VGA_BLACK);
    text(42, 2, " KERNEL LOG ", 12, VGA_LIGHT_CYAN, VGA_BLACK);
    text(3, 4, "PHYSICAL MEMORY", 33, VGA_LIGHT_BROWN, VGA_BLACK);
    uint32_t total = memory_total_frames(), free = memory_free_frames();
    text(3, 6, "Free", 16, VGA_LIGHT_GREY, VGA_BLACK); number(20, 6, free * 4);
    text(29, 6, "KiB", 3, VGA_WHITE, VGA_BLACK);
    text(3, 7, "Managed", 16, VGA_LIGHT_GREY, VGA_BLACK); number(20, 7, total * 4);
    text(29, 7, "KiB", 3, VGA_WHITE, VGA_BLACK);
    text(3, 8, "In use", 16, VGA_LIGHT_GREY, VGA_BLACK); number(20, 8, (total >= free ? total - free : 0) * 4);
    text(29, 8, "KiB", 3, VGA_WHITE, VGA_BLACK);
    text(3, 10, "UPTIME", 33, VGA_LIGHT_BROWN, VGA_BLACK);
    number(3, 11, timer_ticks() / TIMER_HZ); text(15, 11, "seconds", 8, VGA_WHITE, VGA_BLACK);
    text(3, 13, "RAM FILESYSTEM", 33, VGA_LIGHT_BROWN, VGA_BLACK);
    struct fs_usage usage; fs_get_usage(&usage);
    text(3, 14, "Nodes", 16, VGA_LIGHT_GREY, VGA_BLACK); number(20, 14, usage.nodes);
    text(24, 14, "/", 1, VGA_WHITE, VGA_BLACK); number(26, 14, FS_MAX_NODES);
    text(3, 15, "Text bytes", 16, VGA_LIGHT_GREY, VGA_BLACK); number(20, 15, usage.text_bytes);
    text(3, 17, fs_has_unsaved_changes() ? "Unsaved RAM changes" : "No RAM changes", 32,
         fs_has_unsaved_changes() ? VGA_LIGHT_BROWN : VGA_WHITE, VGA_BLACK);
    text(3, 19, "A clean flag is not a backup.", 33, VGA_DARK_GREY, VGA_BLACK);
    text(42, 3, "UP / DOWN scroll", 35, VGA_DARK_GREY, VGA_BLACK);
    unsigned int rows = log_rows(offset);
    if (!rows) text(42, 5, "(log is empty)", 35, VGA_DARK_GREY, VGA_BLACK);
    text(42, 20, "R refreshes the log snapshot", 35, VGA_DARK_GREY, VGA_BLACK);
    text(2, 23, "Read-only; memory and uptime refresh on input.", 76, VGA_LIGHT_BROWN, VGA_BLACK);
    fill(0, 24, VGA_WIDTH, 1, VGA_WHITE, VGA_BLUE);
    text(2, 24, "UP/DOWN Scroll log    R Refresh    ESC Return", 76, VGA_WHITE, VGA_BLUE);
    return rows;
}
void sysmon_run(void)
{
    unsigned int offset = 0;
    vga_capture(&saved_screen);
    vga_cursor_visible(0);
    log_snapshot(log_text, sizeof(log_text));
    for (;;) {
        unsigned int rows = draw(offset);
        char key = keyboard_getchar();
        if (key == KEY_ESCAPE) break;
        if (key == KEY_UP && offset) --offset;
        else if (key == KEY_DOWN && offset + LOG_ROWS < rows) ++offset;
        else if (key == 'r' || key == 'R') { log_snapshot(log_text, sizeof(log_text)); offset = 0; }
    }
    vga_restore(&saved_screen);
    vga_cursor_visible(1);
}
