#include "snapshot_browser.h"
#include "fs.h"
#include "keyboard.h"
#include "vga.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static uint8_t saved[FS_SNAPSHOT_SIZE], saved_before[FS_SNAPSHOT_SIZE];
static uint8_t before[FS_SNAPSHOT_SIZE], after[FS_SNAPSHOT_SIZE];
static uint16_t cells[VGA_WIDTH * VGA_HEIGHT], original[VGA_WIDTH * VGA_HEIGHT];
static int step, mode, captures, restores, hides, shows;

static int contains(const char *needle)
{
    for (unsigned int y = 0; y < VGA_HEIGHT; ++y) {
        char line[VGA_WIDTH + 1];
        for (unsigned int x = 0; x < VGA_WIDTH; ++x) line[x] = (char)cells[y * VGA_WIDTH + x];
        line[VGA_WIDTH] = 0;
        if (strstr(line, needle)) return 1;
    }
    return 0;
}
static char cell(unsigned int x, unsigned int y) { return (char)cells[y * VGA_WIDTH + x]; }
static unsigned int fg(unsigned int x, unsigned int y) { return (cells[y * VGA_WIDTH + x] >> 8) & 15; }
void vga_draw_cell(unsigned int x, unsigned int y, char c, uint8_t fg_color, uint8_t bg)
{
    assert(x < VGA_WIDTH && y < VGA_HEIGHT && fg_color < 16 && bg < 16);
    cells[y * VGA_WIDTH + x] = (uint8_t)c | ((uint16_t)((bg << 4) | fg_color) << 8);
}
void vga_capture(struct vga_snapshot *s) { memcpy(s->cells, cells, sizeof(cells)); ++captures; }
void vga_restore(const struct vga_snapshot *s) { memcpy(cells, s->cells, sizeof(cells)); ++restores; }
void vga_cursor_visible(int visible) { if (visible) ++shows; else ++hides; }

char keyboard_getchar(void)
{
    int s = step++;
    assert(contains("READ ONLY"));
    if (s == 0) { assert(contains("SNAPSHOT BROWSER")); return 'c'; }
    if (s == 1) { assert(contains("Select a file to compare")); return '\n'; }
    if (s == 2) { assert(contains("/doc") && contains("note")); return 'C'; }
    if (s == 3) {
        assert(contains("FILE COMPARISON") && contains("/doc/note"));
        assert(contains("SAME PATH IN RAM"));
        assert(contains("Red = different") && contains("Offsets start at 0"));
        if (mode == 0) {
            assert(contains("First difference byte: 2"));
            assert(cell(3, 5) == 'A' && cell(42, 5) == 'A');
            assert(cell(5, 5) == 'A' && cell(44, 5) == 'B');
            assert(fg(5, 5) == VGA_LIGHT_RED && fg(44, 5) == VGA_LIGHT_RED);
            assert(cell(6, 5) == '.' && cell(45, 5) == '.');
            assert(fg(6, 5) == VGA_WHITE);
            return KEY_DOWN;
        }
        if (mode == 1) assert(contains("Contents identical"));
        if (mode == 2) assert(contains("RAM path missing"));
        if (mode == 3) assert(contains("RAM is a directory"));
        if (mode == 4) assert(contains("First difference byte: 3"));
        if (mode == 5) assert(contains("(empty file)") && contains("Contents identical"));
        return KEY_DOWN; /* short files cannot scroll */
    }
    if (s == 4) {
        if (mode == 0) {
            assert(contains("Window starts at byte: 32"));
            assert(cell(3, 5) == 'A');
            return KEY_UP;
        }
        assert(contains("Window starts at byte: 0"));
        return KEY_ESCAPE;
    }
    if (mode == 0 && s == 5) {
        assert(contains("Window starts at byte: 0"));
        return '\b';
    }
    assert(contains("SNAPSHOT BROWSER") && contains("/doc"));
    return KEY_ESCAPE;
}

int main(void)
{
    for (mode = 0; mode < 6; ++mode) {
        char content[601];
        memset(content, 'A', 600); content[600] = 0; content[3] = '\n';
        fs_init(); assert(fs_mkdir("/doc") > 0); assert(fs_touch("/doc/note") > 0);
        const char *saved_text = mode == 0 ? content : (mode == 5 ? "" : "abc");
        assert(fs_write("/doc/note", saved_text) == 0); fs_export(saved);
        memcpy(saved_before, saved, sizeof(saved));
        assert(fs_mkdir("/other") > 0 && fs_cd("/other") == 0);
        if (mode == 0) { content[2] = 'B'; assert(fs_write("/doc/note", content) == 0); }
        if (mode == 2 || mode == 3) assert(fs_remove("/doc/note") == 0);
        if (mode == 3) assert(fs_mkdir("/doc/note") > 0);
        if (mode == 4) assert(fs_write("/doc/note", "abcd") == 0);
        if (mode % 2 == 0) fs_mark_saved();
        int dirty = fs_has_unsaved_changes(), cwd = fs_cwd();
        fs_export(before);
        for (unsigned int i = 0; i < VGA_WIDTH * VGA_HEIGHT; ++i) cells[i] = (uint16_t)(i ^ 0x5a5a);
        memcpy(original, cells, sizeof(cells));
        step = 0;
        assert(snapshot_browser_run(saved, 1, 42) == 0);
        assert(step == (mode == 0 ? 7 : 6));
        assert(fs_cwd() == cwd && fs_has_unsaved_changes() == dirty);
        fs_export(after); assert(!memcmp(before, after, sizeof(before)));
        assert(!memcmp(saved, saved_before, sizeof(saved)));
        assert(!memcmp(cells, original, sizeof(cells)));
    }
    assert(captures == 6 && restores == 6 && hides == 6 && shows == 6);
    puts("Snapshot file comparison UI and no-mutation tests passed");
    return 0;
}
