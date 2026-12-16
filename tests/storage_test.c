#include "storage.h"
#include "disk.h"
#include "fs.h"
#include "keyboard.h"
#include "vga.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static uint16_t cells[VGA_WIDTH * VGA_HEIGHT], original[VGA_WIDTH * VGA_HEIGHT];
static int captures, restores, hides, shows, dirty, saves, latest_loads, slot_loads[2], verifies, comparisons, previews;
static enum disk_result device = DISK_OK, save_result = DISK_OK;
static int uncertain, acknowledgements;
int disk_write_uncertain(void) { return uncertain; }
enum disk_result disk_acknowledge_write(void)
{
    ++acknowledgements;
    if (device != DISK_OK) return device;
    uncertain = 0; return DISK_OK;
}
struct step { char key; const char *visible; int saves, loads, dirty; };
static const struct step *script;
static unsigned int pos;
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
int fs_has_unsaved_changes(void) { return dirty; }
enum disk_result disk_verify(struct disk_report *report)
{
    ++verifies;
    report->newest = device == DISK_OK ? 1 : -1;
    for (int i = 0; i < 2; ++i) {
        report->slots[i].state = (device == DISK_OK || device == DISK_AMBIGUOUS) ? DISK_SLOT_VALID : DISK_SLOT_UNKNOWN;
        report->slots[i].generation = (uint32_t)i + 12;
    }
    if (device == DISK_IO_ERROR) {
        report->slots[0].state = DISK_SLOT_IO_ERROR;
        report->slots[1].state = DISK_SLOT_VALID;
    }
    return device;
}
enum disk_result disk_compare(struct disk_comparison *comparison)
{
    ++comparisons;
    if (device != DISK_OK) return device;
    comparison->slot = 1; comparison->generation = 13; comparison->matches = !dirty;
    return DISK_OK;
}
enum disk_result disk_read_snapshot(unsigned int slot, uint8_t *out, size_t capacity, uint32_t *generation)
{
    assert(slot < 2 && capacity == FS_SNAPSHOT_SIZE);
    if (device != DISK_OK && device != DISK_AMBIGUOUS) return device;
    out[0] = 42; *generation = 12 + slot; return DISK_OK;
}
static int preview_dirty = 1;
int snapshot_browser_run(const uint8_t *data, unsigned int slot, uint32_t generation)
{
    assert(data[0] == 42 && slot == 0 && generation == 12 && dirty == preview_dirty);
    ++previews; return previews == 2 ? 1 : 0;
}
enum disk_result disk_save(void)
{
    ++saves;
    if (uncertain) return DISK_WRITE_UNCERTAIN;
    if (save_result == DISK_OK) dirty = 0;
    else if (save_result != DISK_AMBIGUOUS) { dirty = 1; uncertain = 1; }
    return save_result;
}
static int load_fallback;
enum disk_result disk_load_report(int discard, struct disk_load_info *info)
{
    assert(discard == 0 && !dirty && info);
    ++latest_loads;
    if (device == DISK_AMBIGUOUS) return device;
    info->slot = 1; info->generation = 13; info->fallback_or_uncertain = load_fallback;
    return DISK_OK;
}
enum disk_result disk_load_slot(unsigned int slot, int discard)
{
    assert(slot < 2 && discard == 0 && !dirty);
    ++slot_loads[slot]; return DISK_OK;
}
char keyboard_getchar(void)
{
    const struct step *s = &script[pos++];
    assert(s->key && contains("STORAGE MANAGER") && contains(s->visible));
    assert(saves == s->saves && latest_loads + slot_loads[0] + slot_loads[1] == s->loads && dirty == s->dirty);
    return s->key;
}
static void run(const struct step *steps)
{
    script = steps; pos = 0;
    storage_run();
    assert(!memcmp(cells, original, sizeof(cells)));
}
int main(void)
{
    for (unsigned int i = 0; i < VGA_WIDTH * VGA_HEIGHT; ++i) cells[i] = (uint16_t)(i ^ 0xA55A);
    memcpy(original, cells, sizeof(cells));
    const struct step no_disk[] = {
        {'c', "No supported primary IDE disk.", 0, 0, 0},
        {'p', "No supported primary IDE disk.", 0, 0, 0},
        {'0', "Preview which slot?", 0, 0, 0},
        {'s', "No supported primary IDE disk.", 0, 0, 0},
        {'x', "Save RAM to disk?", 0, 0, 0},
        {'n', "Save RAM to disk?", 0, 0, 0},
        {'r', "Save cancelled", 0, 0, 0},
        {KEY_ESCAPE, "No supported primary IDE disk.", 0, 0, 0}
    };
    device = DISK_NO_DEVICE; run(no_disk);
    assert(!saves && !latest_loads && comparisons == 1);
    const struct step operations[] = {
        {'p', "Unsaved changes", 0, 0, 1},
        {'0', "Preview which slot?", 0, 0, 1},
        {'p', "Preview closed; RAM and disk unchanged.", 0, 0, 1},
        {'0', "Preview which slot?", 0, 0, 1},
        {'p', "Restored file to RAM; use disk save to persist.", 0, 0, 1},
        {KEY_ESCAPE, "Preview which slot?", 0, 0, 1},
        {'l', "Preview cancelled", 0, 0, 1},
        {'0', "Unsaved RAM: save before loading", 0, 0, 1},
        {'s', "Unsaved RAM: save before loading", 0, 0, 1},
        {'n', "Save RAM to disk?", 0, 0, 1},
        {'S', "Save cancelled", 0, 0, 1},
        {'Y', "Save RAM to disk?", 0, 0, 1},
        {'c', "Saved RAM to disk.", 1, 0, 0},
        {'l', "RAM matches the newest snapshot.", 1, 0, 0},
        {KEY_ESCAPE, "Load available?", 1, 0, 0},
        {'0', "Load cancelled", 1, 0, 0},
        {'y', "Load slot 0?", 1, 0, 0},
        {'1', "Snapshot loaded", 1, 1, 0},
        {'y', "Load slot 1?", 1, 1, 0},
        {'l', "Snapshot loaded", 1, 2, 0},
        {'y', "Load available?", 1, 2, 0},
        {'r', "Loaded slot 1 gen 13: RAM files replaced.", 1, 3, 0},
        {KEY_ESCAPE, "Refreshed", 1, 3, 0}
    };
    device = DISK_OK; dirty = 1; run(operations);
    assert(saves == 1 && latest_loads == 1 && slot_loads[0] == 1 && slot_loads[1] == 1);
    const struct step fallback[] = {
        {'l', "No changes since boot/save/load", 1, 3, 0},
        {'y', "Load available?", 1, 3, 0},
        {KEY_ESCAPE, "fallback/read error; newest not confirmed", 1, 4, 0}
    };
    load_fallback = 1; run(fallback);
    const struct step failed_save[] = {
        {'s', "No changes since boot/save/load", 1, 4, 0},
        {'y', "Save RAM to disk?", 1, 4, 0},
        {'l', "Write outcome uncertain. R verify; A review risk.", 2, 4, 1},
        {KEY_ESCAPE, "Unsaved RAM: save before loading", 2, 4, 1}
    };
    save_result = DISK_IO_ERROR; run(failed_save);
    const struct step read_error[] = {
        {'c', "Read error", 2, 4, 1},
        {KEY_ESCAPE, "Disk I/O or verification error.", 2, 4, 1}
    };
    device = DISK_IO_ERROR; run(read_error);
    const struct step review[] = {
        {'a', "Write outcome uncertain!", 2, 4, 1},
        {'n', "Allow future saves to replace a slot?", 2, 4, 1},
        {'a', "Risk review cancelled; saves remain blocked.", 2, 4, 1},
        {'y', "Allow future saves to replace a slot?", 2, 4, 1},
        {'a', "Disk I/O or verification error.", 2, 4, 1},
        {'y', "Allow future saves to replace a slot?", 2, 4, 1},
        {KEY_ESCAPE, "Disk I/O or verification error.", 2, 4, 1}
    };
    run(review); assert(uncertain && acknowledgements == 2);
    const struct step reviewed[] = {
        {'a', "Write outcome uncertain!", 2, 4, 1},
        {'y', "Allow future saves to replace a slot?", 2, 4, 1},
        {KEY_ESCAPE, "Risk acknowledged; next save may replace a slot.", 2, 4, 1}
    };
    device = DISK_OK; run(reviewed); assert(!uncertain && acknowledgements == 3);
    const struct step ambiguous[] = {
        {'c', "Snapshot order ambiguous", 2, 4, 0},
        {'p', "Ambiguous generations; preview or load exact slot.", 2, 4, 0},
        {'0', "Preview which slot?", 2, 4, 0},
        {'s', "Preview closed; RAM and disk unchanged.", 2, 4, 0},
        {'y', "Save RAM to disk?", 2, 4, 0},
        {'l', "Ambiguous generations; preview or load exact slot.", 3, 4, 0},
        {'y', "Load available?", 3, 4, 0},
        {'0', "Ambiguous generations; preview or load exact slot.", 3, 5, 0},
        {'y', "Load slot 0?", 3, 5, 0},
        {KEY_ESCAPE, "Snapshot loaded; RAM files replaced.", 3, 6, 0}
    };
    device = DISK_AMBIGUOUS; save_result = DISK_AMBIGUOUS; dirty = 0; preview_dirty = 0;
    run(ambiguous);
    assert(captures == 8 && restores == 8 && hides == 11 && shows == 8 && previews == 3);
    assert(verifies >= 12 && comparisons == 4);
    puts("VGA storage manager safety and interaction tests passed");
    return 0;
}
