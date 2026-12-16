#include "shell.h"
#include "keyboard.h"
#include "vga.h"
#include "io.h"
#include "console.h"
#include "memory.h"
#include "timer.h"
#include "fs.h"
#include "log.h"
#include "paging.h"
#include "disk.h"
#include "ata.h"
#include "user.h"
#include "dashboard.h"
#include "storage.h"
#include "sysmon.h"
#include "help.h"
#include "browser.h"
#include "editor.h"
#include <stddef.h>
#include <stdint.h>

#define LINE_SIZE 256
#define HISTORY_SIZE 8
static char history[HISTORY_SIZE][LINE_SIZE];
static unsigned int history_count;
static const char *const commands[] = {
    "help", "dashboard", "files", "clear", "echo", "about", "version", "color", "banner", "reboot", "halt",
    "uptime", "mem", "fsinfo", "storage", "sysmon", "dmesg", "selftest", "disk", "run", "runhex", "runelf", "example", "parallel", "ls", "pwd", "cd", "mkdir", "touch", "write", "cat", "cp", "mv", "rm", "edit", "vedit"
};

static int equal(const char *a, const char *b)
{
    while (*a && *a == *b) { ++a; ++b; }
    return *a == *b;
}
static size_t length(const char *s) { size_t n = 0; while (s[n]) ++n; return n; }
static void copy(char *d, const char *s) { while ((*d++ = *s++)) { } }
static int prefix(const char *s, const char *p)
{
    while (*p) if (*s++ != *p++) return 0;
    return 1;
}
static void banner(void)
{
    vga_puts(" ____                            _ \n"
             "| __ )  ___  _ __ ___  __ _  | |\n"
             "|  _ \\ / _ \\| '__/ _ \\/ _` | | |\n"
             "| |_) | (_) | | |  __/ (_| | | |\n"
             "|____/ \\___/|_|  \\___|\\__,_| |_|\n"
             "Boreal OS v1.0\n");
}
static void replace_line(char *line, size_t *len, const char *replacement)
{
    while (*len) { vga_putc('\b'); --*len; }
    while (*replacement && *len < LINE_SIZE - 1) {
        line[(*len)++] = *replacement; vga_putc(*replacement++);
    }
    line[*len] = '\0';
}

/* End-of-line editing only; arrows navigate shell history, Tab completes a
   unique command name. Editor input deliberately has no history/completion. */
static void read_line(char *line, int shell_mode)
{
    size_t len = 0;
    unsigned int position = history_count;
    char draft[LINE_SIZE];
    draft[0] = line[0] = '\0';
    for (;;) {
        char c = keyboard_getchar();
        if (c == '\n') { vga_putc('\n'); line[len] = '\0'; return; }
        if (c == '\b') {
            if (len) { --len; line[len] = '\0'; vga_putc('\b'); }
        } else if (shell_mode && c == KEY_UP) {
            if (position) {
                if (position == history_count) copy(draft, line);
                --position; replace_line(line, &len, history[position]);
            }
        } else if (shell_mode && c == KEY_DOWN) {
            if (position < history_count) {
                ++position;
                replace_line(line, &len, position == history_count ? draft : history[position]);
            }
        } else if (shell_mode && c == '\t') {
            const char *match = 0; unsigned int matches = 0;
            if (!len) continue;
            for (size_t i = 0; i < sizeof(commands) / sizeof(commands[0]); ++i)
                if (prefix(commands[i], line)) { match = commands[i]; ++matches; }
            if (matches == 1) replace_line(line, &len, match);
        } else if (c >= ' ' && c <= '~' && len < LINE_SIZE - 1) {
            line[len++] = c; line[len] = '\0'; vga_putc(c);
        }
    }
}
static void remember(const char *line)
{
    if (!*line) return;
    if (history_count == HISTORY_SIZE) {
        for (unsigned int i = 1; i < HISTORY_SIZE; ++i) copy(history[i - 1], history[i]);
        --history_count;
    }
    copy(history[history_count++], line);
}
static void skip_spaces(const char **p) { while (**p == ' ' || **p == '\t') ++*p; }
static int parse_color(const char **p, uint8_t *value)
{
    unsigned int n = 0; int digits = 0;
    while (**p >= '0' && **p <= '9') {
        n = n * 10u + (unsigned int)(**p - '0');
        if (n > 15) return 0;
        ++*p; digits = 1;
    }
    *value = (uint8_t)n; return digits;
}
static void reboot(void)
{
    __asm__ volatile ("cli");
    while (inb(0x64) & 0x02) { }
    outb(0x64, 0xFE);
    for (;;) __asm__ volatile ("hlt");
}
static void print_path(void)
{
    int parts[FS_MAX_NODES], count = 0, node = fs_cwd();
    while (node && count < FS_MAX_NODES) { parts[count++] = node; node = fs_parent(node); }
    vga_putc('/');
    while (count) { vga_puts(fs_name(parts[--count])); if (count) vga_putc('/'); }
}

static void prompt(void)
{
    uint8_t original = vga_get_color();
    uint8_t bg = (uint8_t)(original >> 4);
    if (!bg) vga_set_text_color(VGA_LIGHT_GREEN, bg);
    vga_puts("boreal@tty1:");
    if (!bg) vga_set_text_color(VGA_LIGHT_CYAN, bg);
    print_path();
    vga_set_text_color((uint8_t)(original & 15u), bg);
    vga_puts("$ ");
}

static void list_entry(const char *name, int dir)
{
    vga_puts(name); if (dir) vga_putc('/'); vga_putc('\n');
}
static void edit_file(const char *path)
{
    if (!*path) { vga_puts("Usage: edit <file>\n"); return; }
    int node = fs_resolve(path);
    if (node >= 0 && fs_is_dir(node)) { vga_puts("Not a file.\n"); return; }
    char text[FS_FILE_MAX + 1], line[LINE_SIZE];
    size_t len = 0;
    text[0] = '\0';
    vga_puts("Enter replacement text; a single . on a line saves. /cancel aborts.\n");
    for (;;) {
        vga_puts(": "); read_line(line, 0);
        if (equal(line, "/cancel")) { vga_puts("Cancelled.\n"); return; }
        if (equal(line, ".")) break;
        size_t n = length(line);
        if (len + n + 1 > FS_FILE_MAX) { vga_puts("File full; save or cancel.\n"); continue; }
        for (size_t i = 0; i < n; ++i) text[len++] = line[i];
        text[len++] = '\n'; text[len] = '\0';
    }
    if ((node < 0 && fs_touch(path) < 0) || fs_write(path, text) < 0)
        vga_puts("Could not save file.\n");
    else vga_puts("Saved in memory (use disk save for persistence).\n");
}
static int address_space_test(void)
{
    const uint32_t virt = 0x80002000u;
    uint32_t first = 0, second = 0, a = 0, b = 0;
    int ok = 0;
    a = frame_alloc(); b = frame_alloc();
    first = paging_space_create(); second = paging_space_create();
    if (!a || !b || !first || !second) goto done;
    *(uint32_t *)a = 0x11112222u; *(uint32_t *)b = 0x33334444u;
    if (paging_space_map_user(first, virt, a, 1) || paging_space_map_user(second, virt, b, 0)) goto done;
    if (!paging_space_readable(first, virt, 4) || !paging_space_writable(first, virt, 4) ||
        paging_space_writable(second, virt, 4) || paging_space_readable(first, virt - 1, 2) ||
        paging_space_readable(first, 0x00100000u, 1)) goto done;
    paging_space_activate(first);
    if (*(volatile uint32_t *)virt == 0x11112222u) {
        paging_space_activate(second);
        if (*(volatile uint32_t *)virt == 0x33334444u) ok = 1;
    }
    paging_activate_kernel();
done:
    if (first) paging_space_destroy(first);
    if (second) paging_space_destroy(second);
    if (a) frame_free(a);
    if (b) frame_free(b);
    return ok;
}
static void selftest(void)
{
    uint32_t before = memory_free_frames();
    uint32_t frame = frame_alloc();
    int ok = frame && !(frame & 4095u) && memory_free_frames() + 1 == before;
    if (frame) {
        const uint32_t address = 0x40000000u;
        if (paging_map(address, frame) != 0) ok = 0;
        else {
            *(volatile uint32_t *)address = 0xB0EA1u;
            if (*(volatile uint32_t *)frame != 0xB0EA1u) ok = 0;
            if (paging_map(address, frame) == 0) ok = 0;
            if (paging_unmap(address) != 0 || paging_unmap(address) == 0) ok = 0;
        }
        frame_free(frame);
    }
    if (!address_space_test() || memory_free_frames() != before) ok = 0;
    void *a = kmalloc(13), *b = kmalloc(1000);
    if (!a || !b || ((size_t)a & 7u) || ((size_t)b & 7u)) ok = 0;
    kfree(a); kfree(b);
    void *large = kmalloc(60000);
    if (!large) ok = 0;
    kfree(large);
    vga_puts(ok ? "Memory self-test passed.\n" : "Memory self-test failed.\n");
}
static void report_slots(const struct disk_report *report, enum disk_result result)
{
    for (unsigned int i = 0; i < 2; ++i) {
        vga_puts("Slot "); console_u32(i); vga_puts(": ");
        if (report->slots[i].state == DISK_SLOT_VALID) {
            vga_puts("valid, generation "); console_u32(report->slots[i].generation); vga_putc('\n');
        } else if (report->slots[i].state == DISK_SLOT_INVALID) vga_puts("invalid or empty\n");
        else if (report->slots[i].state == DISK_SLOT_IO_ERROR) vga_puts("read error\n");
        else vga_puts("not checked\n");
    }
    if (report->slots[0].state == DISK_SLOT_IO_ERROR || report->slots[1].state == DISK_SLOT_IO_ERROR)
        vga_puts("Newest slot unknown due to read error.\n");
    else if (result == DISK_AMBIGUOUS) vga_puts("Newest slot unknown: ambiguous generations.\n");
    else if (report->newest < 0) vga_puts("No valid snapshot found.\n");
    else { vga_puts("Newest valid slot: "); console_u32((uint32_t)report->newest); vga_putc('\n'); }
}
static void report_ata_error(void)
{
    struct ata_error error; ata_last_error(&error);
    if (error.reason == ATA_ERROR_NONE) return;
    vga_puts("ATA ");
    if (error.phase == ATA_PHASE_IDENTIFY) vga_puts("identify");
    else if (error.phase == ATA_PHASE_READ) vga_puts("read");
    else if (error.phase == ATA_PHASE_WRITE) vga_puts("write");
    else if (error.phase == ATA_PHASE_FLUSH) vga_puts("flush");
    else vga_puts("operation");
    vga_puts(error.reason == ATA_ERROR_TIMEOUT ? " timed out; status " : " failed; status ");
    console_hex(error.status); vga_putc('\n');
}
static void disk_command(const char *args)
{
    enum disk_result result;
    int selected_slot = -1;
    struct disk_report report;
    struct disk_load_info load_info;
    int reported_load = 0;
    int had_uncertain_write = disk_write_uncertain();
    if (equal(args, "verify")) {
        result = disk_verify(&report);
        if (result == DISK_OK || report.slots[0].state != DISK_SLOT_UNKNOWN) {
            report_slots(&report, result);
            if (result == DISK_IO_ERROR) report_ata_error();
            if (disk_write_uncertain()) vga_puts("Write outcome uncertain; review slots before retrying a save.\n");
            vga_puts("Read-only check; RAM filesystem was not changed.\n");
            return;
        }
    } else if (equal(args, "compare")) {
        struct disk_comparison comparison;
        result = disk_compare(&comparison);
        if (result == DISK_OK) {
            vga_puts("Newest snapshot: slot "); console_u32(comparison.slot);
            vga_puts(", generation "); console_u32(comparison.generation); vga_putc('\n');
            vga_puts(comparison.matches ? "RAM files match the newest snapshot.\n" :
                                       "RAM files differ from the newest snapshot.\n");
            vga_puts("Read-only comparison; RAM change flag unchanged.\n");
            return;
        }
    } else if (equal(args, "status")) result = disk_status();
    else if (equal(args, "format erase")) result = disk_format();
    else if (equal(args, "save")) result = disk_save();
    else if (equal(args, "acknowledge risk")) result = disk_acknowledge_write();
    else if (equal(args, "load") || equal(args, "load discard")) {
        reported_load = 1; result = disk_load_report(equal(args, "load discard"), &load_info);
    }
    else if (equal(args, "load 0") || equal(args, "load 0 discard")) {
        selected_slot = 0; result = disk_load_slot(0, equal(args, "load 0 discard"));
    } else if (equal(args, "load 1") || equal(args, "load 1 discard")) {
        selected_slot = 1; result = disk_load_slot(1, equal(args, "load 1 discard"));
    } else {
        vga_puts("disk status | disk verify | disk compare | disk save | disk load [discard]\n"
                 "disk load <0|1> [discard] | disk acknowledge risk\n"
                 "disk format erase (destructive)\n"
                 "WARNING: format destroys data on the primary IDE master.\n"
                 "Use ONLY a dedicated virtual disk; load replaces RAM files.\n");
        return;
    }
    if (equal(args, "status")) {
        vga_puts(fs_has_unsaved_changes() ? "RAM filesystem: unsaved changes.\n" :
                 "RAM filesystem: no changes since boot or last save/load.\n");
        if (disk_write_uncertain()) vga_puts("Write outcome uncertain; save blocked until review.\n");
    }
    if (result == DISK_UNSAVED) vga_puts("Unsaved RAM changes: save or add discard to disk load.\n");
    else if (result == DISK_NO_DEVICE) vga_puts("No supported primary IDE disk (or disk too small).\n");
    else if (result == DISK_UNFORMATTED) vga_puts("Disk is not formatted for Boreal; no data written.\n");
    else if (result == DISK_NO_SNAPSHOT) vga_puts(selected_slot >= 0 ?
        "Selected slot invalid or empty.\n" : "No valid saved snapshot found.\n");
    else if (result == DISK_WRITE_UNCERTAIN)
        vga_puts("Write outcome uncertain; save blocked. Verify and review snapshots.\n"
                 "Then use disk acknowledge risk to permit future saves.\n");
    else if (result == DISK_AMBIGUOUS)
        vga_puts("Ambiguous snapshot generations; newest cannot be determined.\n"
                 "No save or automatic load. Preview or explicitly load a slot.\n");
    else if (result == DISK_IO_ERROR) {
        vga_puts("Disk I/O or verification error; previous save may still be available.\n");
        report_ata_error();
        if (disk_write_uncertain())
            vga_puts("Write may have completed; verify and review before retrying.\n");
    }
    else if (equal(args, "status")) vga_puts("Boreal disk ready on primary IDE master.\n");
    else if (equal(args, "format erase")) vga_puts("Disk formatted; previous contents destroyed.\n");
    else if (equal(args, "save")) vga_puts("RAM filesystem saved to disk.\n");
    else if (equal(args, "acknowledge risk"))
        vga_puts(had_uncertain_write ? "Risk acknowledged; future saves may replace a snapshot.\n" :
                                      "No write risk is pending in this session.\n");
    else {
        vga_puts("Disk snapshot loaded; RAM filesystem replaced.\n");
        if (reported_load) {
            vga_puts("Loaded slot "); console_u32(load_info.slot);
            vga_puts(", generation "); console_u32(load_info.generation); vga_puts(".\n");
            if (load_info.fallback_or_uncertain)
                vga_puts("Warning: fallback or read error; newest snapshot not confirmed.\n");
        }
    }
}
static void execute(char *line)
{
    char *cmd = line;
    while (*cmd == ' ') ++cmd;
    char *args = cmd;
    while (*args && *args != ' ') ++args;
    if (*args) { *args++ = '\0'; while (*args == ' ') ++args; }
    if (!*cmd) return;
    if (equal(cmd, "help")) {
        if (*args) vga_puts("Usage: help\n");
        else help_run();
    } else if (equal(cmd, "dashboard")) {
        const char *chosen = dashboard_run();
        if (chosen) {
            char selected[32];
            copy(selected, chosen);
            prompt(); vga_puts(chosen); vga_putc('\n');
            execute(selected);
        }
    } else if (equal(cmd, "storage")) storage_run();
    else if (equal(cmd, "sysmon")) sysmon_run();
    else if (equal(cmd, "files")) browser_run();
    else if (equal(cmd, "clear")) vga_clear();
    else if (equal(cmd, "echo")) { vga_puts(args); vga_putc('\n'); }
    else if (equal(cmd, "about")) vga_puts("Boreal: a 32-bit x86 hobby operating system.\n");
    else if (equal(cmd, "version")) vga_puts("Boreal OS v1.0\n");
    else if (equal(cmd, "color")) {
        const char *p = args; uint8_t fg, bg;
        if (!parse_color(&p, &fg) || (*p != ' ' && *p != '\t')) {
            vga_puts("Usage: color <fg 0-15> <bg 0-15>\n"); return;
        }
        skip_spaces(&p);
        if (!parse_color(&p, &bg)) { vga_puts("Usage: color <fg 0-15> <bg 0-15>\n"); return; }
        skip_spaces(&p);
        if (*p) vga_puts("Usage: color <fg 0-15> <bg 0-15>\n"); else vga_set_color(fg, bg);
    } else if (equal(cmd, "banner")) banner();
    else if (equal(cmd, "reboot") || equal(cmd, "halt")) {
        if (*args && !equal(args, "discard")) {
            vga_puts("Usage: "); vga_puts(cmd); vga_puts(" [discard]\n"); return;
        }
        if (fs_has_unsaved_changes() && !equal(args, "discard")) {
            vga_puts("Unsaved RAM changes. Use disk save or ");
            vga_puts(cmd); vga_puts(" discard.\n"); return;
        }
        if (disk_write_uncertain() && !equal(args, "discard")) {
            vga_puts("Uncertain disk write; restart loses the session warning.\n"
                     "Review storage or use ");
            vga_puts(cmd); vga_puts(" discard to proceed.\n"); return;
        }
        if (equal(cmd, "reboot")) { vga_puts("Rebooting...\n"); reboot(); }
        vga_puts("System halted.\n"); __asm__ volatile ("cli");
        for (;;) __asm__ volatile ("hlt");
    } else if (equal(cmd, "uptime")) {
        console_u32(timer_ticks() / TIMER_HZ); vga_puts(" seconds\n");
    } else if (equal(cmd, "mem")) {
        vga_puts("Free / managed physical memory: "); console_u32(memory_free_frames() * 4);
        vga_puts(" / "); console_u32(memory_total_frames() * 4);
        vga_puts(" KiB (first 128 MiB, excluding kernel and reserved regions)\n");
    } else if (equal(cmd, "fsinfo")) {
        if (*args) { vga_puts("Usage: fsinfo\n"); return; }
        struct fs_usage usage; fs_get_usage(&usage);
        vga_puts("RAM nodes: "); console_u32(usage.nodes); vga_puts(" / "); console_u32(FS_MAX_NODES);
        vga_puts(" (root included)\nFiles: "); console_u32(usage.files);
        vga_puts("  Directories: "); console_u32(usage.directories);
        vga_puts("  Text bytes: "); console_u32(usage.text_bytes);
        vga_puts("\nMaximum per file: "); console_u32(FS_FILE_MAX);
        vga_puts(" bytes; persistence is manual.\n");
    } else if (equal(cmd, "run")) user_run_builtin(args);
    else if (equal(cmd, "parallel")) user_run_parallel(args);
    else if (equal(cmd, "runhex")) user_run_hex(args);
    else if (equal(cmd, "runelf")) user_run_elf(args);
    else if (equal(cmd, "example")) user_install_example();
    else if (equal(cmd, "disk")) disk_command(args);
    else if (equal(cmd, "dmesg")) log_print();
    else if (equal(cmd, "selftest")) selftest();
    else if (equal(cmd, "pwd")) { print_path(); vga_putc('\n'); }
    else if (equal(cmd, "ls")) {
        int node = *args ? fs_resolve(args) : fs_cwd();
        if (!fs_is_dir(node)) vga_puts("Directory not found.\n"); else fs_list(node, list_entry);
    } else if (equal(cmd, "cd")) {
        if (fs_cd(*args ? args : "/") < 0) vga_puts("Directory not found.\n");
    } else if (equal(cmd, "mkdir")) {
        if (fs_mkdir(args) < 0) vga_puts("Cannot create directory.\n");
    } else if (equal(cmd, "touch")) {
        if (fs_touch(args) < 0) vga_puts("Cannot create file.\n");
    } else if (equal(cmd, "cat")) {
        const char *text = fs_read(fs_resolve(args));
        if (!text) vga_puts("File not found.\n");
        else { vga_puts(text); if (!*text || text[length(text) - 1] != '\n') vga_putc('\n'); }
    } else if (equal(cmd, "cp") || equal(cmd, "mv")) {
        char *target = args;
        while (*target && *target != ' ') ++target;
        if (!*args || !*target) {
            vga_puts("Usage: "); vga_puts(cmd); vga_puts(" <source> <destination>\n"); return;
        }
        *target++ = '\0'; while (*target == ' ') ++target;
        char *end = target;
        while (*end && *end != ' ') ++end;
        while (*end == ' ') ++end;
        if (!*target || *end) {
            vga_puts("Usage: "); vga_puts(cmd); vga_puts(" <source> <destination>\n"); return;
        }
        /* Trim optional trailing spaces without accepting a third argument. */
        end = target; while (*end && *end != ' ') ++end; *end = '\0';
        int ok = equal(cmd, "cp") ? fs_copy(args, target) : fs_move(args, target);
        if (ok < 0) vga_puts("Cannot copy/move: invalid source or destination.\n");
    } else if (equal(cmd, "rm")) {
        if (fs_remove(args) < 0) vga_puts("Cannot remove: missing, current, root, or nonempty directory.\n");
    } else if (equal(cmd, "write")) {
        char *text = args;
        while (*text && *text != ' ') ++text;
        if (!*args || !*text) { vga_puts("Usage: write <file> <text>\n"); return; }
        *text++ = '\0'; while (*text == ' ') ++text;
        int node = fs_resolve(args);
        if ((node < 0 && fs_touch(args) < 0) || fs_write(args, text) < 0) vga_puts("Cannot write file.\n");
    } else if (equal(cmd, "edit")) edit_file(args);
    else if (equal(cmd, "vedit")) editor_run(args);
    else { vga_puts("Unknown command: "); vga_puts(cmd); vga_putc('\n'); }
}
void shell_run(void)
{
    char line[LINE_SIZE];
    uint8_t original = vga_get_color();
    vga_putc('\n');
    vga_set_text_color(VGA_LIGHT_CYAN, VGA_BLACK);
    vga_puts("  BOREAL OS ");
    vga_set_text_color(VGA_WHITE, VGA_BLACK);
    vga_puts("v1.0  /  tty1\n");
    vga_set_text_color(VGA_DARK_GREY, VGA_BLACK);
    vga_puts("  32-bit x86  |  protected mode  |  VGA terminal\n\n");
    vga_set_text_color((uint8_t)(original & 15u), (uint8_t)(original >> 4));
    vga_puts("  Type help for commands, or dashboard for the system panel.\n");
    vga_puts("  RAM files are lost unless saved with disk save.\n\n");
    for (;;) {
        prompt(); read_line(line, 1); remember(line); execute(line);
    }
}
