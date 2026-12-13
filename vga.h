#ifndef BOREAL_VGA_H
#define BOREAL_VGA_H

#include <stdint.h>

enum vga_color {
    VGA_BLACK, VGA_BLUE, VGA_GREEN, VGA_CYAN, VGA_RED, VGA_MAGENTA,
    VGA_BROWN, VGA_LIGHT_GREY, VGA_DARK_GREY, VGA_LIGHT_BLUE,
    VGA_LIGHT_GREEN, VGA_LIGHT_CYAN, VGA_LIGHT_RED, VGA_LIGHT_MAGENTA,
    VGA_LIGHT_BROWN, VGA_WHITE
};

void vga_set_color(uint8_t fg, uint8_t bg);
void vga_clear(void);
void vga_putc(char c);
void vga_puts(const char *s);

#endif
