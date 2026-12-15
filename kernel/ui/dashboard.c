#include "dashboard.h"
#include "keyboard.h"
#include "vga.h"
#include "memory.h"
#include "timer.h"
#include "fs.h"
#include <stddef.h>
#include <stdint.h>

/* The original terminal, including its cursor and per-cell colors, is restored
   when the full-screen interface closes. The launcher never writes to disk;
   the storage manager requires explicit confirmation before save or load. */
static struct vga_snapshot saved_screen;
struct item { const char *label, *description, *command; };
static const struct item items[] = {
    {"Command reference", "Browse available shell commands", "help"},
    {"About Boreal",      "Learn about this system",        "about"},
    {"System monitor",    "Inspect memory, RAM and log",   "sysmon"},
    {"Uptime",            "Show time since boot",            "uptime"},
    {"Browse files",      "Manage files in RAM",   "files"},
    {"Current directory", "Print the current path",         "pwd"},
    {"Disk status",       "Check IDE disk (read only)",      "disk status"},
    {"Verify snapshots",  "Check saved slots (read only)",   "disk verify"},
    {"Kernel log",        "View messages from boot",        "dmesg"},
    {"Boreal banner",     "Print the text logo",            "banner"},
    {"Clear terminal",    "Clear the terminal display",     "clear"},
    {"Filesystem usage", "Inspect RAM file capacity",      "fsinfo"},
    {"Compare snapshot", "Compare RAM files (read only)",  "disk compare"},
    {"Storage manager", "Manage snapshots safely",         "storage"}
};
struct theme { const char *name; uint8_t fg, bg; };
static const struct theme themes[] = {
    {"Classic", VGA_LIGHT_GREY, VGA_BLACK},
    {"Glacier", VGA_LIGHT_CYAN, VGA_BLACK},
    {"Amber", VGA_LIGHT_BROWN, VGA_BLACK},
    {"Ice blue", VGA_WHITE, VGA_BLUE}
};
#define ITEM_COUNT (sizeof(items) / sizeof(items[0]))
#define THEME_COUNT (sizeof(themes) / sizeof(themes[0]))

static void draw_text(unsigned int x, unsigned int y, const char *s,
                      unsigned int max, uint8_t fg, uint8_t bg)
{
    while (*s && max && x < VGA_WIDTH) {
        vga_draw_cell(x++, y, *s++, fg, bg);
        --max;
    }
}
static void fill(unsigned int x, unsigned int y, unsigned int width,
                 unsigned int height, char c, uint8_t fg, uint8_t bg)
{
    for (unsigned int dy = 0; dy < height; ++dy)
        for (unsigned int dx = 0; dx < width; ++dx)
            vga_draw_cell(x + dx, y + dy, c, fg, bg);
}
static void box(unsigned int x, unsigned int y, unsigned int w, unsigned int h)
{
    const uint8_t fg = VGA_LIGHT_GREY, bg = VGA_BLACK;
    /* CP437 double-line box drawing characters in VGA text mode. */
    vga_draw_cell(x, y, (char)0xC9, fg, bg);
    vga_draw_cell(x + w - 1, y, (char)0xBB, fg, bg);
    vga_draw_cell(x, y + h - 1, (char)0xC8, fg, bg);
    vga_draw_cell(x + w - 1, y + h - 1, (char)0xBC, fg, bg);
    for (unsigned int i = 1; i < w - 1; ++i) {
        vga_draw_cell(x + i, y, (char)0xCD, fg, bg);
        vga_draw_cell(x + i, y + h - 1, (char)0xCD, fg, bg);
    }
    for (unsigned int i = 1; i < h - 1; ++i) {
        vga_draw_cell(x, y + i, (char)0xBA, fg, bg);
        vga_draw_cell(x + w - 1, y + i, (char)0xBA, fg, bg);
    }
}
static void draw_number(unsigned int x, unsigned int y, uint32_t number)
{
    char digits[11];
    unsigned int count = 0;
    do { digits[count++] = (char)('0' + number % 10); number /= 10; } while (number);
    for (unsigned int i = 0; i < count; ++i)
        vga_draw_cell(x + i, y, digits[count - i - 1], VGA_WHITE, VGA_BLACK);
}
static void draw(unsigned int selected, int settings_focus, unsigned int theme, int custom)
{
    fill(0, 0, VGA_WIDTH, VGA_HEIGHT, ' ', VGA_LIGHT_GREY, VGA_BLACK);
    fill(0, 0, VGA_WIDTH, 1, ' ', VGA_WHITE, VGA_BLUE);
    draw_text(2, 0, "BOREAL", 8, VGA_WHITE, VGA_BLUE);
    draw_text(11, 0, "SYSTEM DASHBOARD", 25, VGA_LIGHT_CYAN, VGA_BLUE);
    draw_text(64, 0, "tty1  /  x86", 14, VGA_WHITE, VGA_BLUE);
    box(0, 2, 52, 21);
    box(52, 2, 28, 21);
    draw_text(3, 2, " ACTIONS ", 10, VGA_LIGHT_CYAN, VGA_BLACK);
    draw_text(54, 2, " SYSTEM & SETTINGS ", 20, VGA_LIGHT_CYAN, VGA_BLACK);
    draw_text(3, 3, "QUICK ACTIONS", 22, VGA_DARK_GREY, VGA_BLACK);
    draw_text(27, 3, "STORAGE & TOOLS", 22, VGA_DARK_GREY, VGA_BLACK);
    /* Two columns expose every action at once; navigation remains a single
       predictable list so existing keyboard shortcuts keep working. */
    for (unsigned int i = 0; i < ITEM_COUNT; ++i) {
        unsigned int x = i < 7 ? 2 : 26;
        unsigned int y = 5 + (i < 7 ? i : i - 7);
        int active = !settings_focus && selected == i;
        uint8_t bg = active ? VGA_BLUE : VGA_BLACK;
        uint8_t fg = active ? VGA_WHITE : VGA_LIGHT_GREY;
        fill(x, y, 23, 1, ' ', fg, bg);
        draw_text(x + 1, y, active ? ">" : " ", 1, VGA_LIGHT_CYAN, bg);
        draw_text(x + 3, y, items[i].label, 19, fg, bg);
    }
    draw_text(3, 14, "SELECTED ACTION", 22, VGA_LIGHT_BROWN, VGA_BLACK);
    draw_text(3, 16, items[selected].label, 45, VGA_WHITE, VGA_BLACK);
    draw_text(3, 18, items[selected].description, 45, VGA_LIGHT_GREY, VGA_BLACK);
    draw_text(3, 20, "Command:", 8, VGA_DARK_GREY, VGA_BLACK);
    draw_text(12, 20, items[selected].command, 35, VGA_LIGHT_CYAN, VGA_BLACK);
    draw_text(3, 21, "Enter runs the selected action.", 45, VGA_DARK_GREY, VGA_BLACK);

    draw_text(54, 4, "OVERVIEW", 24, VGA_LIGHT_BROWN, VGA_BLACK);
    draw_text(54, 6, "System", 11, VGA_LIGHT_GREY, VGA_BLACK);
    draw_text(65, 6, "Boreal v1.0", 13, VGA_WHITE, VGA_BLACK);
    draw_text(54, 8, "Free RAM", 11, VGA_LIGHT_GREY, VGA_BLACK);
    draw_number(65, 8, memory_free_frames() * 4);
    draw_text(74, 8, "KiB", 3, VGA_WHITE, VGA_BLACK);
    draw_text(54, 9, "Uptime", 11, VGA_LIGHT_GREY, VGA_BLACK);
    draw_number(65, 9, timer_ticks() / TIMER_HZ);
    draw_text(74, 9, "sec", 3, VGA_WHITE, VGA_BLACK);
    draw_text(54, 11, "RAM nodes", 11, VGA_LIGHT_GREY, VGA_BLACK);
    struct fs_usage usage; fs_get_usage(&usage);
    draw_number(65, 11, usage.nodes);
    draw_text(68, 11, "/", 1, VGA_WHITE, VGA_BLACK);
    draw_number(70, 11, FS_MAX_NODES);
    draw_text(54, 13, fs_has_unsaved_changes() ? "Unsaved changes" : "No RAM changes", 23,
              fs_has_unsaved_changes() ? VGA_LIGHT_BROWN : VGA_WHITE, VGA_BLACK);
    draw_text(54, 15, "APPEARANCE", 22, VGA_LIGHT_BROWN, VGA_BLACK);
    uint8_t bg = settings_focus ? VGA_BLUE : VGA_BLACK;
    fill(54, 17, 23, 1, ' ', VGA_WHITE, bg);
    draw_text(55, 17, "Theme:", 6, VGA_LIGHT_GREY, bg);
    draw_text(62, 17, custom ? "Custom" : themes[theme].name, 14, VGA_WHITE, bg);
    draw_text(54, 19, "Tab switches pane", 23, VGA_DARK_GREY, VGA_BLACK);
    draw_text(54, 20, "Enter cycles theme", 23, VGA_DARK_GREY, VGA_BLACK);
    draw_text(54, 21, "Files need disk save", 23, VGA_LIGHT_BROWN, VGA_BLACK);
    fill(0, 24, VGA_WIDTH, 1, ' ', VGA_WHITE, VGA_BLUE);
    draw_text(2, 24, "UP/DOWN  Select", 18, VGA_WHITE, VGA_BLUE);
    draw_text(23, 24, "TAB  Switch pane", 19, VGA_WHITE, VGA_BLUE);
    draw_text(48, 24, "ENTER  Open", 13, VGA_WHITE, VGA_BLUE);
    draw_text(66, 24, "ESC  Return", 13, VGA_WHITE, VGA_BLUE);
}

const char *dashboard_run(void)
{
    unsigned int selected = 0, theme = 0;
    int settings_focus = 0, custom = 1, theme_changed = 0;
    const char *command = 0;
    uint8_t current = vga_get_color();
    for (unsigned int i = 0; i < THEME_COUNT; ++i) {
        if (current == (uint8_t)((themes[i].bg << 4) | themes[i].fg)) {
            theme = i; custom = 0; break;
        }
    }
    vga_capture(&saved_screen);
    vga_cursor_visible(0);
    for (;;) {
        draw(selected, settings_focus, theme, custom);
        char key = keyboard_getchar();
        if (key == KEY_ESCAPE) break;
        if (key == '\t' || key == KEY_LEFT || key == KEY_RIGHT) {
            if (key == KEY_LEFT) settings_focus = 0;
            else if (key == KEY_RIGHT) settings_focus = 1;
            else settings_focus = !settings_focus;
        } else if (!settings_focus && key == KEY_UP) {
            selected = selected ? selected - 1 : (unsigned int)ITEM_COUNT - 1;
        } else if (!settings_focus && key == KEY_DOWN) {
            selected = (selected + 1) % (unsigned int)ITEM_COUNT;
        } else if (!settings_focus && key == '\n') {
            command = items[selected].command;
            break;
        } else if (settings_focus && (key == '\n' || key == KEY_UP || key == KEY_DOWN)) {
            if (custom) { theme = 0; custom = 0; }
            else if (key == KEY_UP) theme = theme ? theme - 1 : (unsigned int)THEME_COUNT - 1;
            else theme = (theme + 1) % (unsigned int)THEME_COUNT;
            theme_changed = 1;
        }
    }
    vga_restore(&saved_screen);
    if (theme_changed) vga_set_color(themes[theme].fg, themes[theme].bg);
    vga_cursor_visible(1);
    return command;
}
