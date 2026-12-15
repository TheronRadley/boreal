#include "sysmon.h"
#include "log.h"
#include "memory.h"
#include "timer.h"
#include "fs.h"
#include "keyboard.h"
#include "vga.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static uint16_t cells[VGA_WIDTH * VGA_HEIGHT], original[VGA_WIDTH * VGA_HEIGHT];
static int captures, restores, hides, shows, step, downs, mode;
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
void vga_capture(struct vga_snapshot *s) { memcpy(s->cells, cells, sizeof(cells)); ++captures; }
void vga_restore(const struct vga_snapshot *s) { memcpy(cells, s->cells, sizeof(cells)); ++restores; }
void vga_cursor_visible(int visible) { if (visible) ++shows; else ++hides; }
void vga_putc(char c) { (void)c; }
uint32_t memory_free_frames(void) { return 100; }
uint32_t memory_total_frames(void) { return 200; }
uint32_t timer_ticks(void) { return 1234; }
int fs_has_unsaved_changes(void) { return 1; }
void fs_get_usage(struct fs_usage *u) { u->nodes = 3; u->files = 1; u->directories = 2; u->text_bytes = 5; }
char keyboard_getchar(void)
{
    assert(row_has(0, "SYSTEM MONITOR") && row_has(2, "KERNEL LOG"));
    assert(row_has(6, "400") && row_has(7, "800") && row_has(17, "Unsaved RAM changes"));
    if (mode == 1) {
        assert(row_has(5, "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"));
        assert(row_has(6, "BC")); /* Newline after exactly 35 columns: no extra row. */
        return KEY_ESCAPE;
    }
    if (mode == 2) {
        assert(row_has(5, "XXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXX"));
        assert(row_has(6, "XC")); /* A 36th character wraps without being lost. */
        return KEY_ESCAPE;
    }
    if (step == 0) { ++step; assert(row_has(5, "ROW00")); return KEY_DOWN; }
    if (step == 1) { ++step; assert(row_has(5, "ROW01.tail")); log_message("NEWENTRY"); return 'r'; }
    if (step == 2) { ++step; assert(row_has(5, "ROW00")); return KEY_UP; }
    if (step == 3) { ++step; assert(row_has(5, "ROW00")); return KEY_DOWN; }
    if (downs++ < 50) return KEY_DOWN;
    assert(row_has(19, "NEWENTRY"));
    return KEY_ESCAPE;
}
int main(void)
{
    for (unsigned int i = 0; i < VGA_WIDTH * VGA_HEIGHT; ++i) cells[i] = (uint16_t)(i ^ 0x6B6B);
    memcpy(original, cells, sizeof(cells));
    log_message("ROW00"); log_message("ROW01\001tail");
    for (int i = 2; i < 24; ++i) { char line[16]; snprintf(line, sizeof(line), "ROW%02d", i); log_message(line); }
    sysmon_run();
    assert(!memcmp(cells, original, sizeof(cells)));
    assert(captures == 1 && restores == 1 && hides == 1 && shows == 1);
    char snapshot[LOG_CAPACITY + 1];
    log_snapshot(snapshot, sizeof(snapshot));
    assert(strstr(snapshot, "NEWENTRY\n") != NULL);
    char message[LOG_CAPACITY];
    memset(message, 'C', sizeof(message) - 1);
    memset(message, 'A', 35); message[35] = '\n'; message[36] = 'B'; message[sizeof(message)-1] = 0;
    log_message(message); mode = 1; sysmon_run();
    memset(message, 'C', sizeof(message) - 1);
    memset(message, 'X', 36); message[sizeof(message)-1] = 0;
    log_message(message); mode = 2; sysmon_run();
    assert(!memcmp(cells, original, sizeof(cells)));
    assert(captures == 3 && restores == 3 && hides == 3 && shows == 3);
    puts("VGA system monitor interaction tests passed");
    return 0;
}
