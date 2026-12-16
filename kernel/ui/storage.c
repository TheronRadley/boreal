#include "storage.h"
#include "disk.h"
#include "fs.h"
#include "keyboard.h"
#include "snapshot_browser.h"
#include "vga.h"
#include <stdint.h>

/* Disk formatting is intentionally absent. No operation here discards dirty
   RAM, even if the user confirms a load. The disk layer checks again. */
static struct vga_snapshot saved_screen;
static uint8_t preview[FS_SNAPSHOT_SIZE];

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
static const char *result_message(enum disk_result result)
{
    switch (result) {
    case DISK_NO_DEVICE: return "No supported primary IDE disk.";
    case DISK_UNFORMATTED: return "Disk is not formatted for Boreal.";
    case DISK_NO_SNAPSHOT: return "No valid snapshot available.";
    case DISK_IO_ERROR: return "Disk I/O or verification error.";
    case DISK_UNSAVED: return "Unsaved RAM: save before loading.";
    case DISK_AMBIGUOUS: return "Ambiguous generations; preview or load exact slot.";
    case DISK_WRITE_UNCERTAIN: return "Write outcome uncertain. R verify; A review risk.";
    case DISK_OK: return "Ready.";
    }
    return "Unknown disk error.";
}
static void slot_row(unsigned int row, unsigned int slot, const struct disk_slot_info *info)
{
    text(3, row, slot ? "Slot 1" : "Slot 0", 7, VGA_WHITE, VGA_BLACK);
    if (info->state == DISK_SLOT_VALID) {
        text(13, row, "VALID  Gen", 10, VGA_LIGHT_GREEN, VGA_BLACK);
        number(24, row, info->generation);
    } else if (info->state == DISK_SLOT_INVALID)
        text(13, row, "Empty or invalid", 23, VGA_LIGHT_GREY, VGA_BLACK);
    else if (info->state == DISK_SLOT_IO_ERROR)
        text(13, row, "Read error", 23, VGA_LIGHT_RED, VGA_BLACK);
    else text(13, row, "Not checked", 23, VGA_DARK_GREY, VGA_BLACK);
}
static void draw(enum disk_result result, const struct disk_report *report, const char *message, int warning)
{
    fill(0, 0, VGA_WIDTH, VGA_HEIGHT, VGA_LIGHT_GREY, VGA_BLACK);
    fill(0, 0, VGA_WIDTH, 1, VGA_WHITE, VGA_BLUE);
    text(2, 0, "BOREAL", 8, VGA_WHITE, VGA_BLUE);
    text(11, 0, "STORAGE MANAGER", 26, VGA_LIGHT_CYAN, VGA_BLUE);
    text(64, 0, "tty1  /  x86", 14, VGA_WHITE, VGA_BLUE);
    box(0, 39); box(39, 41);
    text(3, 2, " SNAPSHOTS ", 12, VGA_LIGHT_CYAN, VGA_BLACK);
    text(42, 2, " ACTIONS ", 10, VGA_LIGHT_CYAN, VGA_BLACK);
    text(3, 4, "PRIMARY IDE MASTER", 33, VGA_LIGHT_BROWN, VGA_BLACK);
    text(3, 5, result == DISK_OK ? "Boreal disk ready" :
         (result == DISK_AMBIGUOUS ? "Snapshot order ambiguous" : result_message(result)), 33,
         result == DISK_OK ? VGA_WHITE : VGA_LIGHT_RED, VGA_BLACK);
    slot_row(8, 0, &report->slots[0]); slot_row(10, 1, &report->slots[1]);
    text(3, 12, "Newest:", 8, VGA_LIGHT_GREY, VGA_BLACK);
    if (report->newest >= 0) number(12, 12, (uint32_t)report->newest);
    else text(12, 12, result == DISK_OK ? "No valid snapshot" :
              (result == DISK_AMBIGUOUS ? "Ambiguous" : "Unknown"), 23, VGA_WHITE, VGA_BLACK);
    text(3, 15, "RAM FILESYSTEM", 30, VGA_LIGHT_BROWN, VGA_BLACK);
    text(3, 17, fs_has_unsaved_changes() ? "Unsaved changes" : "No changes since boot/save/load", 33,
         fs_has_unsaved_changes() ? VGA_LIGHT_BROWN : VGA_WHITE, VGA_BLACK);
    text(3, 19, disk_write_uncertain() ? "Write outcome uncertain!" : "A clear flag is not a backup.", 33,
         disk_write_uncertain() ? VGA_LIGHT_RED : VGA_DARK_GREY, VGA_BLACK);
    if (disk_write_uncertain()) text(3, 20, "R verify, A review risk", 33, VGA_LIGHT_BROWN, VGA_BLACK);
    text(42, 4, "R  Refresh and verify snapshots", 35, VGA_WHITE, VGA_BLACK);
    text(42, 6, "C  Compare RAM with newest", 35, VGA_WHITE, VGA_BLACK);
    text(42, 8, "S  Save RAM to disk", 35, VGA_WHITE, VGA_BLACK);
    text(42, 10, "L  Load newest available", 35, VGA_WHITE, VGA_BLACK);
    text(42, 12, "0 / 1  Load an exact slot", 35, VGA_WHITE, VGA_BLACK);
    text(42, 14, "P  Preview a saved slot", 35, VGA_WHITE, VGA_BLACK);
    text(42, 16, "A  Review failed write risk", 35, VGA_WHITE, VGA_BLACK);
    text(42, 18, "Save may replace the older slot.", 35, VGA_LIGHT_BROWN, VGA_BLACK);
    text(42, 19, "Load replaces RAM; may fall back.", 35, VGA_LIGHT_BROWN, VGA_BLACK);
    text(42, 20, "No format or discard here.", 35, VGA_LIGHT_GREY, VGA_BLACK);
    text(2, 23, message, 76, warning ? VGA_LIGHT_RED : VGA_LIGHT_BROWN, VGA_BLACK);
    fill(0, 24, VGA_WIDTH, 1, VGA_WHITE, VGA_BLUE);
    text(2, 24, "R Verify  C Compare  P Preview  S Save  L Load  0/1 Slot  A Review  ESC", 76, VGA_WHITE, VGA_BLUE);
}
/* Format a bounded result without libc; maximum is comfortably under 76 chars. */
static void loaded_message(char *out, const struct disk_load_info *info)
{
    const char *prefix = "Loaded slot ";
    while (*prefix) *out++ = *prefix++;
    *out++ = (char)('0' + info->slot);
    const char *middle = " gen ";
    while (*middle) *out++ = *middle++;
    char digits[10]; unsigned int count = 0; uint32_t value = info->generation;
    do { digits[count++] = (char)('0' + value % 10); value /= 10; } while (value);
    while (count) *out++ = digits[--count];
    const char *suffix = info->fallback_or_uncertain ?
                         ": fallback/read error; newest not confirmed." : ": RAM files replaced.";
    while (*suffix) *out++ = *suffix++;
    *out = '\0';
}
/* Only an explicit Y authorizes a write or a RAM replacement. */
static int confirm(void)
{
    for (;;) {
        char key = keyboard_getchar();
        if (key == 'y' || key == 'Y') return 1;
        if (key == 'n' || key == 'N' || key == KEY_ESCAPE) return 0;
    }
}
void storage_run(void)
{
    struct disk_report report;
    struct disk_comparison comparison;
    struct disk_load_info load_info;
    char load_message[76];
    enum disk_result result;
    const char *message = "Refresh and compare are read-only. Save/load require confirmation.";
    int warning = 0;
    vga_capture(&saved_screen);
    vga_cursor_visible(0);
    result = disk_verify(&report);
    for (;;) {
        draw(result, &report, message, warning);
        char key = keyboard_getchar();
        if (key == KEY_ESCAPE) break;
        warning = 0;
        if (key == 'r' || key == 'R') {
            result = disk_verify(&report);
            message = result == DISK_OK ? "Refreshed; no files or disk data changed." : result_message(result);
            warning = result != DISK_OK;
        } else if (key == 'a' || key == 'A') {
            if (!disk_write_uncertain()) { message = "No write risk is pending in this session."; continue; }
            result = disk_verify(&report);
            draw(result, &report, "Review slots above. Allow future saves to replace a slot? Y / N", 1);
            if (!confirm()) { message = "Risk review cancelled; saves remain blocked."; warning = 1; continue; }
            enum disk_result reviewed = disk_acknowledge_write();
            result = disk_verify(&report);
            message = reviewed == DISK_OK ? "Risk acknowledged; next save may replace a slot." : result_message(reviewed);
            warning = reviewed != DISK_OK;
        } else if (key == 'c' || key == 'C') {
            enum disk_result check = disk_compare(&comparison);
            if (check == DISK_OK) message = comparison.matches ? "RAM matches the newest snapshot." : "RAM differs from the newest snapshot.";
            else { message = result_message(check); warning = 1; }
        } else if (key == 'p' || key == 'P') {
            draw(result, &report, "Preview which slot? Press 0 or 1; ESC cancels.", 0);
            char choice;
            do { choice = keyboard_getchar(); } while (choice != '0' && choice != '1' && choice != KEY_ESCAPE);
            if (choice == KEY_ESCAPE) { message = "Preview cancelled; nothing changed."; continue; }
            uint32_t generation;
            enum disk_result read = disk_read_snapshot((unsigned int)(choice - '0'), preview, sizeof(preview), &generation);
            if (read != DISK_OK) {
                message = read == DISK_NO_SNAPSHOT ? "Selected slot invalid or empty." : result_message(read);
                warning = 1;
            }
            else {
                int restored = snapshot_browser_run(preview, (unsigned int)(choice - '0'), generation);
                if (restored < 0) { message = "Snapshot validation failed."; warning = 1; }
                else {
                    vga_cursor_visible(0);
                    message = restored ? "Restored file to RAM; use disk save to persist." :
                                         "Preview closed; RAM and disk unchanged.";
                }
            }
        } else if (key == 's' || key == 'S') {
            draw(result, &report, "Save RAM to disk? Older slot may be replaced. Y / N", 1);
            if (!confirm()) { message = "Save cancelled; nothing was written."; continue; }
            enum disk_result save = disk_save();
            result = disk_verify(&report);
            message = save == DISK_OK ? "Saved RAM to disk." :
                      (disk_write_uncertain() ? result_message(DISK_WRITE_UNCERTAIN) : result_message(save));
            warning = save != DISK_OK;
        } else if (key == 'l' || key == 'L' || key == '0' || key == '1') {
            if (fs_has_unsaved_changes()) {
                message = "Unsaved RAM: save before loading; no files were replaced."; warning = 1; continue;
            }
            const char *question = key == '0' ? "Load slot 0? This replaces all RAM files. Y / N" :
                                   key == '1' ? "Load slot 1? This replaces all RAM files. Y / N" :
                                                "Load available? This replaces all RAM files. Y / N";
            draw(result, &report, question, 1);
            if (!confirm()) { message = "Load cancelled; RAM files unchanged."; continue; }
            int exact = key == '0' || key == '1';
            enum disk_result load = exact ? disk_load_slot((unsigned int)(key - '0'), 0) :
                                            disk_load_report(0, &load_info);
            result = disk_verify(&report);
            if (load != DISK_OK) { message = result_message(load); warning = 1; }
            else if (exact) message = "Snapshot loaded; RAM files replaced.";
            else {
                loaded_message(load_message, &load_info);
                message = load_message; warning = load_info.fallback_or_uncertain;
            }
        }
    }
    vga_restore(&saved_screen);
    vga_cursor_visible(1);
}
