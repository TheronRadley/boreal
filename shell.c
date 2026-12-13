#include "shell.h"
#include "keyboard.h"
#include "vga.h"
#include "io.h"
#include <stddef.h>
#include <stdint.h>

#define LINE_SIZE 256

static int equal(const char *a, const char *b)
{
    while (*a && *a == *b) { ++a; ++b; }
    return *a == *b;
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

static void skip_spaces(const char **p)
{
    while (**p == ' ' || **p == '\t') ++*p;
}

static int parse_color(const char **p, uint8_t *value)
{
    unsigned int n = 0;
    int digits = 0;
    while (**p >= '0' && **p <= '9') {
        n = n * 10u + (unsigned int)(**p - '0');
        if (n > 15) return 0;
        ++*p;
        digits = 1;
    }
    *value = (uint8_t)n;
    return digits;
}

static void reboot(void)
{
    __asm__ volatile ("cli");
    /* Wait for the 8042 input buffer to become empty before issuing reset. */
    while (inb(0x64) & 0x02) { }
    outb(0x64, 0xFE);
    for (;;) __asm__ volatile ("hlt");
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
        vga_puts("Commands: help clear echo about version color banner reboot halt\n"
                 "color <foreground 0-15> <background 0-15>\n");
    } else if (equal(cmd, "clear")) {
        vga_clear();
    } else if (equal(cmd, "echo")) {
        vga_puts(args); vga_putc('\n');
    } else if (equal(cmd, "about")) {
        vga_puts("Boreal: a 32-bit x86 hobby operating system.\n");
    } else if (equal(cmd, "version")) {
        vga_puts("Boreal OS v1.0\n");
    } else if (equal(cmd, "color")) {
        const char *p = args;
        uint8_t fg, bg;
        if (!parse_color(&p, &fg) || (*p != ' ' && *p != '\t')) {
            vga_puts("Usage: color <fg 0-15> <bg 0-15>\n");
            return;
        }
        skip_spaces(&p);
        if (!parse_color(&p, &bg)) {
            vga_puts("Usage: color <fg 0-15> <bg 0-15>\n");
            return;
        }
        skip_spaces(&p);
        if (*p) vga_puts("Usage: color <fg 0-15> <bg 0-15>\n");
        else vga_set_color(fg, bg);
    } else if (equal(cmd, "banner")) {
        banner();
    } else if (equal(cmd, "reboot")) {
        vga_puts("Rebooting...\n");
        reboot();
    } else if (equal(cmd, "halt")) {
        vga_puts("System halted.\n");
        __asm__ volatile ("cli");
        for (;;) __asm__ volatile ("hlt");
    } else {
        vga_puts("Unknown command: "); vga_puts(cmd); vga_putc('\n');
    }
}

void shell_run(void)
{
    char line[LINE_SIZE];
    banner();
    for (;;) {
        size_t length = 0;
        vga_puts("boreal> ");
        for (;;) {
            char c = keyboard_getchar();
            if (c == '\n') {
                vga_putc('\n');
                line[length] = '\0';
                execute(line);
                break;
            }
            if (c == '\b') {
                if (length) { --length; vga_putc('\b'); }
            } else if (c >= ' ' && c <= '~' && length < LINE_SIZE - 1) {
                line[length++] = c;
                vga_putc(c);
            }
        }
    }
}
