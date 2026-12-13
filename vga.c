#include "vga.h"
#include "io.h"
#include <stddef.h>

#define WIDTH 80u
#define HEIGHT 25u
static volatile uint16_t *const video = (volatile uint16_t *)0xB8000;
static size_t row, column;
static uint8_t color = (VGA_BLACK << 4) | VGA_LIGHT_GREY;

static uint16_t cell(char c)
{
    return (uint16_t)(uint8_t)c | ((uint16_t)color << 8);
}

static void update_cursor(void)
{
    uint16_t pos = (uint16_t)(row * WIDTH + column);
    outb(0x3D4, 0x0F);
    outb(0x3D5, (uint8_t)pos);
    outb(0x3D4, 0x0E);
    outb(0x3D5, (uint8_t)(pos >> 8));
}

static void scroll(void)
{
    if (row < HEIGHT) return;
    for (size_t i = 0; i < (HEIGHT - 1) * WIDTH; ++i)
        video[i] = video[i + WIDTH];
    for (size_t i = (HEIGHT - 1) * WIDTH; i < HEIGHT * WIDTH; ++i)
        video[i] = cell(' ');
    row = HEIGHT - 1;
}

void vga_set_color(uint8_t fg, uint8_t bg)
{
    /* Attribute bit 7 selects bright backgrounds instead of blinking. */
    (void)inb(0x3DA); /* reset the attribute controller's flip-flop */
    outb(0x3C0, 0x10);
    uint8_t mode = inb(0x3C1);
    outb(0x3C0, (uint8_t)(mode & ~0x08u));
    (void)inb(0x3DA);
    outb(0x3C0, 0x20); /* re-enable display output */
    color = (uint8_t)(((bg & 15u) << 4) | (fg & 15u));
    for (size_t i = 0; i < WIDTH * HEIGHT; ++i)
        video[i] = (uint16_t)((video[i] & 0xFFu) | ((uint16_t)color << 8));
}

void vga_clear(void)
{
    for (size_t i = 0; i < WIDTH * HEIGHT; ++i) video[i] = cell(' ');
    row = column = 0;
    update_cursor();
}

void vga_putc(char c)
{
    if (c == '\n') {
        column = 0;
        ++row;
    } else if (c == '\r') {
        column = 0;
    } else if (c == '\b') {
        if (column) --column;
        else if (row) { --row; column = WIDTH - 1; }
        else { update_cursor(); return; }
        video[row * WIDTH + column] = cell(' ');
    } else if (c == '\t') {
        size_t spaces = 8 - (column % 8);
        while (spaces--) vga_putc(' ');
        return;
    } else {
        video[row * WIDTH + column] = cell(c);
        if (++column == WIDTH) { column = 0; ++row; }
    }
    scroll();
    update_cursor();
}

void vga_puts(const char *s)
{
    while (*s) vga_putc(*s++);
}
