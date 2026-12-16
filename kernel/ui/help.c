#include "help.h"
#include "keyboard.h"
#include "vga.h"
#include <stddef.h>
#include <stdint.h>

/* Syntax and examples are deliberately separate from execution: navigating
   this reference can never run a command, especially a destructive one. */
struct entry {
    const char *name, *description, *syntax, *syntax2, *example, *note, *note2;
};
struct category { const char *name; const struct entry *entries; unsigned int count; };
#define ENTRY(n,d,s,s2,e,a,b) {n,d,s,s2,e,a,b}
#define COUNT(a) (sizeof(a) / sizeof((a)[0]))
static const struct entry workspace[] = {
    ENTRY("help", "Browse this command reference.", "help", "", "help", "Read-only; Esc returns.", ""),
    ENTRY("dashboard", "Open the system action panel.", "dashboard", "", "dashboard", "Select an action with arrows.", ""),
    ENTRY("files", "Browse and manage RAM files.", "files", "", "files", "Enter opens; E edits; Esc exits.", "Changes stay in RAM until saved.")
};
static const struct entry files[] = {
    ENTRY("ls", "List a directory.", "ls [directory]", "", "ls /docs", "Without a path, lists current dir.", ""),
    ENTRY("pwd", "Show the current directory.", "pwd", "", "pwd", "", ""),
    ENTRY("cd", "Change the current directory.", "cd [directory]", "", "cd /docs", "Without a path, goes to root.", ""),
    ENTRY("mkdir", "Create a directory in RAM.", "mkdir <directory>", "", "mkdir notes", "Parent directory must exist.", ""),
    ENTRY("touch", "Create an empty file in RAM.", "touch <file>", "", "touch notes/todo", "An existing file is left intact.", ""),
    ENTRY("write", "Create or replace a text file.", "write <file> <text>", "", "write note hello world", "Replaces file contents in RAM.", "Use disk save to persist changes."),
    ENTRY("cat", "Display a text file.", "cat <file>", "", "cat note", "", ""),
    ENTRY("cp", "Copy a file in RAM.", "cp <source> <destination>", "", "cp note backup", "No overwrite; files only.", "Paths cannot contain spaces."),
    ENTRY("mv", "Move or rename a file or tree.", "mv <source> <destination>", "", "mv note notes/note", "No overwrite or directory cycles.", "Paths cannot contain spaces."),
    ENTRY("rm", "Remove a file or empty directory.", "rm <path>", "", "rm note", "Removes from RAM immediately.", ""),
    ENTRY("edit", "Replace text using line input.", "edit <file>", "", "edit note", "Enter a single dot to finish.", "Changes stay in RAM until saved."),
    ENTRY("vedit", "Open the full-screen editor.", "vedit <file>", "", "vedit note", "Ctrl-S saves RAM; Ctrl-Q exits.", "Use disk save to persist changes.")
};
static const struct entry storage[] = {
    ENTRY("storage", "Inspect and manage snapshots.", "storage", "", "storage", "P previews without loading.", "Save/load need confirmation."),
    ENTRY("fsinfo", "Show RAM filesystem capacity.", "fsinfo", "", "fsinfo", "Not free disk space.", ""),
    ENTRY("disk status", "Check disk and RAM change status.", "disk status", "", "disk status", "Read-only; no backup is implied.", ""),
    ENTRY("disk verify", "Validate both snapshot slots.", "disk verify", "", "disk verify", "Read-only; does not repair data.", ""),
    ENTRY("disk compare", "Compare RAM to newest snapshot.", "disk compare", "", "disk compare", "Read-only; does not save files.", ""),
    ENTRY("disk save", "Save all RAM files to disk.", "disk save", "", "disk save", "Requires a formatted Boreal disk.", "Snapshots are experimental."),
    ENTRY("disk load", "Replace RAM with a saved snapshot.", "disk load [discard]", "disk load <0|1> [discard]", "disk load 0", "Unsaved RAM requires discard.", "Load replaces RAM; never merges."),
    ENTRY("disk format", "Initialize the primary IDE disk.", "disk format erase", "", "disk format erase", "DESTROYS disk and snapshot data!", "Only use a dedicated virtual disk."),
    ENTRY("disk acknowledge", "Allow saving after failed write.", "disk acknowledge risk", "", "disk acknowledge risk", "Verify and review snapshots first.", "Next save may replace a slot.")
};
static const struct entry programs[] = {
    ENTRY("run", "Run a built-in user program.", "run <builtin>", "", "run hello", "Others include fault, io and spin.", ""),
    ENTRY("runhex", "Run hex machine code from a file.", "runhex <file>", "", "runhex program.hex", "Experimental ring-3 programs.", ""),
    ENTRY("runelf", "Run a supported ELF32 program.", "runelf <file>", "", "runelf hello.elf", "Use example to create hello.elf.", ""),
    ENTRY("example", "Create a sample ELF in RAM.", "example", "", "example", "Then run: runelf hello.elf", ""),
    ENTRY("parallel", "Run two foreground programs.", "parallel <program> <program>", "", "parallel spin hello", "Built-ins or supported ELF files.", "")
};
static const struct entry system[] = {
    ENTRY("sysmon", "Open the read-only system monitor.", "sysmon", "", "sysmon", "Up/Down scrolls the log.", "R refreshes; Esc returns."),
    ENTRY("mem", "Show managed physical memory.", "mem", "", "mem", "Values are in KiB.", ""),
    ENTRY("uptime", "Show time since boot.", "uptime", "", "uptime", "", ""),
    ENTRY("dmesg", "Show the in-memory boot log.", "dmesg", "", "dmesg", "", ""),
    ENTRY("selftest", "Check memory allocator basics.", "selftest", "", "selftest", "", ""),
    ENTRY("about", "Describe Boreal.", "about", "", "about", "", ""),
    ENTRY("version", "Show the system version.", "version", "", "version", "", ""),
    ENTRY("reboot", "Restart the machine.", "reboot [discard]", "", "reboot", "Save RAM first; discard loses it.", "Also warns on uncertain disk writes."),
    ENTRY("halt", "Stop the machine.", "halt [discard]", "", "halt", "Save RAM first; discard loses it.", "Also warns on uncertain disk writes.")
};
static const struct entry terminal[] = {
    ENTRY("clear", "Clear the terminal.", "clear", "", "clear", "", ""),
    ENTRY("echo", "Print text to the terminal.", "echo <text>", "", "echo hello", "", ""),
    ENTRY("color", "Set terminal foreground and back.", "color <fg 0-15> <bg 0-15>", "", "color 7 0", "Theme lasts for this session only.", ""),
    ENTRY("banner", "Display the Boreal text logo.", "banner", "", "banner", "", "")
};
static const struct category categories[] = {
    {"Workspace", workspace, COUNT(workspace)}, {"Files", files, COUNT(files)},
    {"Storage", storage, COUNT(storage)}, {"Programs", programs, COUNT(programs)},
    {"System", system, COUNT(system)}, {"Terminal", terminal, COUNT(terminal)}
};
static struct vga_snapshot saved_screen;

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
    vga_draw_cell(x, 2, (char)0xC9, fg, bg); vga_draw_cell(x+w-1, 2, (char)0xBB, fg, bg);
    vga_draw_cell(x, 22, (char)0xC8, fg, bg); vga_draw_cell(x+w-1, 22, (char)0xBC, fg, bg);
    for (unsigned int i = 1; i + 1 < w; ++i) {
        vga_draw_cell(x+i, 2, (char)0xCD, fg, bg); vga_draw_cell(x+i, 22, (char)0xCD, fg, bg);
    }
    for (unsigned int y = 3; y < 22; ++y) {
        vga_draw_cell(x, y, (char)0xBA, fg, bg); vga_draw_cell(x+w-1, y, (char)0xBA, fg, bg);
    }
}
static void draw(unsigned int category, unsigned int selected)
{
    const struct category *group = &categories[category];
    const struct entry *item = &group->entries[selected];
    fill(0, 0, VGA_WIDTH, VGA_HEIGHT, VGA_LIGHT_GREY, VGA_BLACK);
    fill(0, 0, VGA_WIDTH, 1, VGA_WHITE, VGA_BLUE);
    text(2, 0, "BOREAL", 8, VGA_WHITE, VGA_BLUE);
    text(11, 0, "COMMAND REFERENCE", 30, VGA_LIGHT_CYAN, VGA_BLUE);
    text(64, 0, "tty1  /  x86", 14, VGA_WHITE, VGA_BLUE);
    box(0, 16); box(16, 21); box(37, 43);
    text(2, 2, " CATEGORIES ", 12, VGA_LIGHT_CYAN, VGA_BLACK);
    text(18, 2, " COMMANDS ", 11, VGA_LIGHT_CYAN, VGA_BLACK);
    text(39, 2, " DETAILS ", 9, VGA_LIGHT_CYAN, VGA_BLACK);
    text(2, 4, "LEFT / RIGHT", 13, VGA_DARK_GREY, VGA_BLACK);
    for (unsigned int i = 0; i < COUNT(categories); ++i) {
        uint8_t bg = i == category ? VGA_BLUE : VGA_BLACK;
        fill(1, 6+i, 14, 1, VGA_WHITE, bg);
        text(2, 6+i, categories[i].name, 13, VGA_WHITE, bg);
    }
    text(18, 4, "UP / DOWN", 17, VGA_DARK_GREY, VGA_BLACK);
    for (unsigned int i = 0; i < group->count; ++i) {
        uint8_t bg = i == selected ? VGA_BLUE : VGA_BLACK;
        fill(17, 6+i, 19, 1, VGA_WHITE, bg);
        text(18, 6+i, group->entries[i].name, 17, VGA_WHITE, bg);
    }
    text(39, 4, item->name, 38, VGA_LIGHT_BROWN, VGA_BLACK);
    text(39, 6, item->description, 38, VGA_WHITE, VGA_BLACK);
    text(39, 9, "SYNTAX", 38, VGA_LIGHT_CYAN, VGA_BLACK);
    text(39, 10, item->syntax, 38, VGA_WHITE, VGA_BLACK);
    text(39, 11, item->syntax2, 38, VGA_WHITE, VGA_BLACK);
    text(39, 13, "EXAMPLE", 38, VGA_LIGHT_CYAN, VGA_BLACK);
    text(39, 14, item->example, 38, VGA_WHITE, VGA_BLACK);
    text(39, 17, "NOTES", 38, VGA_LIGHT_CYAN, VGA_BLACK);
    text(39, 18, item->note, 38, VGA_LIGHT_BROWN, VGA_BLACK);
    text(39, 19, item->note2, 38, VGA_LIGHT_BROWN, VGA_BLACK);
    text(2, 23, "Read-only reference: return to the shell to type a command.", 76, VGA_LIGHT_GREY, VGA_BLACK);
    fill(0, 24, VGA_WIDTH, 1, VGA_WHITE, VGA_BLUE);
    text(2, 24, "LEFT/RIGHT Category   UP/DOWN Command   ESC Return", 76, VGA_WHITE, VGA_BLUE);
}
void help_run(void)
{
    unsigned int category = 0, selected = 0;
    vga_capture(&saved_screen);
    vga_cursor_visible(0);
    for (;;) {
        draw(category, selected);
        char key = keyboard_getchar();
        if (key == KEY_ESCAPE || key == '\b') break;
        if (key == KEY_LEFT) { category = category ? category - 1 : COUNT(categories) - 1; selected = 0; }
        else if (key == KEY_RIGHT || key == '\t') { category = (category + 1) % COUNT(categories); selected = 0; }
        else if (key == KEY_UP) selected = selected ? selected - 1 : categories[category].count - 1;
        else if (key == KEY_DOWN) selected = (selected + 1) % categories[category].count;
    }
    vga_restore(&saved_screen);
    vga_cursor_visible(1);
}
