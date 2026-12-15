#include "snapshot_browser.h"
#include "fs.h"
#include "keyboard.h"
#include "vga.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static uint8_t snapshot[FS_SNAPSHOT_SIZE], live_before[FS_SNAPSHOT_SIZE], live_after[FS_SNAPSHOT_SIZE];
static uint16_t cells[VGA_WIDTH * VGA_HEIGHT], original[VGA_WIDTH * VGA_HEIGHT];
static int captures, restores, hides, shows, step, mode;
struct scripted_key { char key; const char *visible; };
static const struct scripted_key restore_keys[] = {
    {'\n', "SNAPSHOT BROWSER"}, {'r', "SAVED CONTENT"},
    {'\n', "RESTORE FILE TO RAM"}, {'\b', "Name already exists"},
    {'\b', "RESTORE FILE TO RAM"}, {'\b', "RESTORE FILE TO RAM"}, {'\b', "RESTORE FILE TO RAM"},
    {'\n', "RESTORE FILE TO RAM"}, {'/', "Invalid name"}, {'r', "cannot contain a slash"},
    {'e', "RESTORE FILE TO RAM"}, {'s', "RESTORE FILE TO RAM"}, {'t', "RESTORE FILE TO RAM"},
    {'o', "RESTORE FILE TO RAM"}, {'r', "RESTORE FILE TO RAM"}, {'e', "RESTORE FILE TO RAM"}, {'d', "RESTORE FILE TO RAM"},
    {'\n', "RESTORE FILE TO RAM"}, {'n', "Y Restore to RAM"},
    {'r', "Restore cancelled; RAM files unchanged."},
    {'\b', "RESTORE FILE TO RAM"}, {'\b', "RESTORE FILE TO RAM"}, {'\b', "RESTORE FILE TO RAM"}, {'\b', "RESTORE FILE TO RAM"},
    {'r', "RESTORE FILE TO RAM"}, {'e', "RESTORE FILE TO RAM"}, {'s', "RESTORE FILE TO RAM"}, {'t', "RESTORE FILE TO RAM"},
    {'o', "RESTORE FILE TO RAM"}, {'r', "RESTORE FILE TO RAM"}, {'e', "RESTORE FILE TO RAM"}, {'d', "RESTORE FILE TO RAM"},
    {'\n', "RESTORE FILE TO RAM"}, {'y', "Y Restore to RAM"},
    {KEY_DOWN, "Restored to RAM; use disk save"}, {'r', "DIRECTORY"},
    {KEY_ESCAPE, "Select a file to restore"}
};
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
    assert(contains("READ ONLY"));
    if (mode == 1) {
        assert((unsigned int)step < sizeof(restore_keys) / sizeof(restore_keys[0]));
        const struct scripted_key *next = &restore_keys[step++];
        assert(contains(next->visible));
        if (contains("Y Restore to RAM")) {
            assert(contains("/docs/note") && contains("Destination directory"));
            assert(contains("restored") && fs_resolve("/docs/restored") < 0);
        }
        if (contains("Restore cancelled; RAM files unchanged.")) assert(fs_resolve("/docs/restored") < 0);
        return next->key;
    }
    int state = step++;
    if (state == 0) { assert(contains("SNAPSHOT BROWSER") && contains("docs")); return '\n'; }
    if (state == 1) { assert(contains("/docs") && contains("SAVED CONTENT") && contains("Slot:")); return '\n'; }
    if (state >= 2 && state < 12) {
        assert(contains("SNAPSHOT FILE"));
        if (state == 2) assert(contains("SAVED CONTENT") && contains("control.x"));
        return KEY_DOWN;
    }
    if (state == 12) { assert(contains("ENDMARKER")); return KEY_ESCAPE; }
    if (state == 13) { assert(contains("SNAPSHOT BROWSER")); return KEY_DOWN; }
    if (state == 14) { assert(contains("DIRECTORY") && contains("sub")); return '\n'; }
    if (state == 15) { assert(contains("/docs/sub") && contains("(empty directory)")); return '\b'; }
    if (state == 16) { assert(contains("/docs")); return '\b'; }
    if (state == 17) { assert(contains("docs")); return KEY_DOWN; }
    if (state == 18) { assert(contains("empty")); return '\n'; }
    assert(state == 19 && contains("/empty") && contains("(empty directory)"));
    return KEY_ESCAPE;
}
int main(void)
{
    fs_init();
    assert(fs_mkdir("/docs") > 0 && fs_touch("/docs/note") > 0);
    assert(fs_mkdir("/docs/sub") > 0 && fs_mkdir("/empty") > 0);
    char content[600] = "SAVED CONTENT\ncontrol\001x\n";
    for (int i = 0; i < 22; ++i) {
        char line[24]; snprintf(line, sizeof(line), "line%02d\n", i); strcat(content, line);
    }
    strcat(content, "ENDMARKER");
    assert(fs_write("/docs/note", content) == 0); fs_export(snapshot);
    assert(fs_snapshot_valid(snapshot));
    assert(fs_write("/docs/note", "LIVE CONTENT") == 0 && fs_cd("/docs") == 0);
    int cwd = fs_cwd(); fs_export(live_before);
    for (unsigned int i = 0; i < VGA_WIDTH * VGA_HEIGHT; ++i) cells[i] = (uint16_t)(i ^ 0x5A5A);
    memcpy(original, cells, sizeof(cells));
    assert(snapshot_browser_run(NULL, 0, 1) < 0 && captures == 0);
    assert(snapshot_browser_run(snapshot, 0, 1) == 0);
    assert(step == 20 && captures == 1 && restores == 1 && hides == 1 && shows == 1);
    assert(!memcmp(cells, original, sizeof(cells)) && fs_cwd() == cwd && fs_has_unsaved_changes());
    fs_export(live_after); assert(!memcmp(live_before, live_after, sizeof(live_before)));
    assert(!strcmp(fs_read(fs_resolve("/docs/note")), "LIVE CONTENT"));
    mode = 1; step = 0;
    assert(snapshot_browser_run(snapshot, 0, 1) == 1);
    assert((unsigned int)step == sizeof(restore_keys) / sizeof(restore_keys[0]));
    assert(captures == 2 && restores == 2 && hides == 2 && shows == 2);
    assert(!memcmp(cells, original, sizeof(cells)) && fs_cwd() == cwd && fs_has_unsaved_changes());
    assert(!strcmp(fs_read(fs_resolve("/docs/restored")), content));
    assert(!strcmp(fs_read(fs_resolve("/docs/note")), "LIVE CONTENT"));
    assert(fs_snapshot_matches(snapshot) == 0);
    snapshot[0] = 0;
    assert(snapshot_browser_run(snapshot, 0, 1) < 0 && captures == 2);
    puts("Snapshot browser and safe file recovery tests passed");
    return 0;
}
