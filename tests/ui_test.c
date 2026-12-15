#include "help.h"
#include "dashboard.h"
#include "keyboard.h"
#include "vga.h"
#include "memory.h"
#include "timer.h"
#include "fs.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static uint16_t cells[VGA_WIDTH * VGA_HEIGHT], original[VGA_WIDTH * VGA_HEIGHT];
static uint8_t color = 0x07;
static unsigned int captures, restores, hides, shows;
static int mode, step, group, entry, tested_enter;
static const char *const names[][12] = {
    {"help", "dashboard", "files"},
    {"ls", "pwd", "cd", "mkdir", "touch", "write", "cat", "cp", "mv", "rm", "edit", "vedit"},
    {"storage", "fsinfo", "disk status", "disk verify", "disk compare", "disk save", "disk load", "disk format"},
    {"run", "runhex", "runelf", "example", "parallel"},
    {"sysmon", "mem", "uptime", "dmesg", "selftest", "about", "version", "reboot", "halt"},
    {"clear", "echo", "color", "banner"}
};
static const int counts[] = {3, 12, 8, 5, 9, 4};
static int row_has(unsigned int y, const char *needle)
{
    char line[VGA_WIDTH + 1];
    for (unsigned int x = 0; x < VGA_WIDTH; ++x) line[x] = (char)cells[y * VGA_WIDTH + x];
    line[VGA_WIDTH] = 0;
    return strstr(line, needle) != NULL;
}
void vga_draw_cell(unsigned int x, unsigned int y, char c, uint8_t fg, uint8_t bg)
{
    assert(x < VGA_WIDTH && y < VGA_HEIGHT && fg < 16 && bg < 16);
    cells[y * VGA_WIDTH + x] = (uint8_t)c | ((uint16_t)((bg << 4) | fg) << 8);
}
void vga_capture(struct vga_snapshot *s)
{ memcpy(s->cells, cells, sizeof(cells)); s->color = color; ++captures; }
void vga_restore(const struct vga_snapshot *s)
{ memcpy(cells, s->cells, sizeof(cells)); color = s->color; ++restores; }
void vga_cursor_visible(int visible) { if (visible) ++shows; else ++hides; }
uint8_t vga_get_color(void) { return color; }
void vga_set_color(uint8_t fg, uint8_t bg) { color = (uint8_t)((bg << 4) | fg); }
uint32_t memory_free_frames(void) { return 100; }
uint32_t timer_ticks(void) { return 1234; }
int fs_has_unsaved_changes(void) { return 1; }
void fs_get_usage(struct fs_usage *u) { u->nodes = 3; u->files = 1; u->directories = 2; u->text_bytes = 5; }
char keyboard_getchar(void)
{
    if (mode == 0) {
        assert(row_has(0, "COMMAND REFERENCE"));
        assert(row_has(4, names[group][entry]));
        assert(row_has(9, "SYNTAX") && row_has(13, "EXAMPLE"));
        if (group == 1 && entry == 7) {
            assert(row_has(10, "cp <source> <destination>"));
            assert(row_has(14, "cp note backup"));
        }
        if (group == 2 && entry == 6) {
            assert(row_has(10, "disk load [discard]"));
            assert(row_has(11, "disk load <0|1> [discard]"));
        }
        if (group == 2 && entry == 7) {
            assert(row_has(18, "DESTROYS"));
            if (!tested_enter++) return '\n'; /* Reference must not execute commands. */
        }
        if (entry + 1 < counts[group]) { ++entry; return KEY_DOWN; }
        if (group + 1 < 6) { ++group; entry = 0; return KEY_RIGHT; }
        return KEY_ESCAPE;
    }
    if (mode == 3) {
        if (step++ == 0) { assert(row_has(4, "help")); return KEY_LEFT; }
        if (step == 2) { assert(row_has(4, "clear")); return KEY_UP; }
        if (step == 3) { assert(row_has(4, "banner")); return KEY_RIGHT; }
        assert(row_has(4, "help")); return KEY_ESCAPE;
    }
    if (mode == 1) {
        assert(row_has(0, "SYSTEM DASHBOARD"));
        if (step++ == 0) {
            assert(row_has(5, "Command reference") && row_has(5, "Verify snapshots"));
            assert(row_has(20, "Command: help"));
            assert(row_has(13, "Unsaved changes"));
            return KEY_DOWN;
        }
        assert(row_has(20, "Command: about"));
        return '\n';
    }
    if (step++ == 0) return KEY_RIGHT;
    if (step == 2) return '\n';
    assert(row_has(17, "Glacier"));
    return KEY_ESCAPE;
}
static void seed(void)
{
    for (unsigned int i = 0; i < VGA_WIDTH * VGA_HEIGHT; ++i) cells[i] = (uint16_t)(i ^ 0x5A5A);
    memcpy(original, cells, sizeof(cells));
}
int main(void)
{
    seed(); mode = 0; help_run();
    assert(tested_enter == 2 && !memcmp(cells, original, sizeof(cells)));
    assert(captures == 1 && restores == 1 && hides == 1 && shows == 1);
    mode = 1; step = 0;
    assert(!strcmp(dashboard_run(), "about"));
    assert(!memcmp(cells, original, sizeof(cells)));
    mode = 2; step = 0;
    assert(dashboard_run() == NULL && color == 0x0B);
    assert(!memcmp(cells, original, sizeof(cells)));
    mode = 3; step = 0; help_run();
    assert(!memcmp(cells, original, sizeof(cells)));
    assert(captures == 4 && restores == 4 && hides == 4 && shows == 4);
    puts("VGA dashboard and command reference tests passed");
    return 0;
}
