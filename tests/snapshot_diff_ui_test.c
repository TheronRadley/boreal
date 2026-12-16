#include "snapshot_browser.h"
#include "fs.h"
#include "keyboard.h"
#include "vga.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static uint8_t snapshot[FS_SNAPSHOT_SIZE], before[FS_SNAPSHOT_SIZE], after[FS_SNAPSHOT_SIZE];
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
void vga_draw_cell(unsigned int x, unsigned int y, char c, uint8_t fg, uint8_t bg)
{
    assert(x < VGA_WIDTH && y < VGA_HEIGHT && fg < 16 && bg < 16);
    cells[y * VGA_WIDTH + x] = (uint8_t)c | ((uint16_t)((bg << 4) | fg) << 8);
}
void vga_capture(struct vga_snapshot *s) { memcpy(s->cells, cells, sizeof(cells)); ++captures; }
void vga_restore(const struct vga_snapshot *s) { memcpy(cells, s->cells, sizeof(cells)); ++restores; }
void vga_cursor_visible(int visible) { if (visible) ++shows; else ++hides; }
char keyboard_getchar(void)
{
    int s = step++;
    assert(contains("READ ONLY"));
    if (!s) { assert(contains("SNAPSHOT BROWSER")); return 'D'; }
    if (mode == 0) {
        if (s == 1) {
            assert(contains("SNAPSHOT CHANGES") && contains("No differences found."));
            return 'c';
        }
        if (s == 2) { assert(contains("Select a saved file")); return KEY_ESCAPE; }
        assert(s == 3 && contains("SNAPSHOT BROWSER")); return KEY_ESCAPE;
    }
    if (mode == 1) {
        if (s == 1) {
            assert(contains("SNAPSHOT CHANGES") && contains("EDIT") && contains("/note"));
            assert(contains("Saved only:   0") && contains("RAM only:     1") && contains("Edited files: 1"));
            return 'c';
        }
        if (s == 2) {
            assert(contains("FILE COMPARISON") && contains("SAVED") && contains("LIVE"));
            return KEY_ESCAPE;
        }
        if (s == 3) { assert(contains("SNAPSHOT CHANGES")); return KEY_DOWN; }
        if (s == 4) { assert(contains("/new") && contains("absent")); return 'c'; }
        if (s == 5) { assert(contains("Select a saved file")); return '\b'; }
        assert(s == 6 && contains("SNAPSHOT BROWSER")); return KEY_ESCAPE;
    }
    if (s >= 1 && s <= 61) {
        assert(contains("SNAPSHOT CHANGES") && contains("Saved only:   31") && contains("RAM only:     31"));
        return KEY_DOWN;
    }
    if (s == 62) { assert(contains("/r30") && contains("Path tail:")); return KEY_UP; }
    if (s == 63) { assert(contains("/r29")); return KEY_ESCAPE; }
    assert(s == 64 && contains("SNAPSHOT BROWSER")); return KEY_ESCAPE;
}
static void run(void)
{
    int cwd = fs_cwd(), dirty = fs_has_unsaved_changes();
    fs_export(before); step = 0;
    assert(snapshot_browser_run(snapshot, 1, 7) == 0);
    fs_export(after); assert(!memcmp(before, after, sizeof(before)));
    assert(fs_cwd() == cwd && fs_has_unsaved_changes() == dirty);
    assert(!memcmp(cells, original, sizeof(cells)));
}
int main(void)
{
    for (unsigned int i = 0; i < VGA_WIDTH * VGA_HEIGHT; ++i) cells[i] = (uint16_t)(i ^ 0x5a5a);
    memcpy(original, cells, sizeof(cells));
    fs_init(); assert(fs_touch("/note") > 0 && fs_write("/note", "SAVED") == 0); fs_export(snapshot);
    fs_mark_saved(); mode = 0; run(); assert(step == 4);
    assert(fs_write("/note", "LIVE") == 0 && fs_touch("/new") > 0);
    mode = 1; run(); assert(step == 7);
    fs_init();
    for (int i = 0; i < FS_MAX_NODES - 1; ++i) {
        char name[16]; snprintf(name, sizeof(name), "/s%02d", i); assert(fs_touch(name) > 0);
    }
    fs_export(snapshot); fs_init();
    for (int i = 0; i < FS_MAX_NODES - 1; ++i) {
        char name[16]; snprintf(name, sizeof(name), "/r%02d", i); assert(fs_touch(name) > 0);
    }
    mode = 2; run(); assert(step == 65);
    assert(captures == 3 && restores == 3 && hides == 3 && shows == 3);
    puts("Snapshot change overview UI interaction tests passed");
    return 0;
}
