#include "vga.h"
#ifdef BOREAL_VGA_TEST
#include "vga_test_io.h"
#else
#include "io.h"
#endif
#include "framebuffer_console.h"
#include <stddef.h>

#define WIDTH VGA_WIDTH
#define HEIGHT VGA_HEIGHT
#ifdef BOREAL_VGA_TEST
extern uint16_t test_vga_memory[VGA_WIDTH * VGA_HEIGHT];
static volatile uint16_t *video = test_vga_memory;
#else
static volatile uint16_t *video = (volatile uint16_t *)0xB8000;
#endif
static uint16_t framebuffer_cells[WIDTH * HEIGHT];
static struct framebuffer_console fb_console;
static int fb_active, shadow_ready, cursor_visible = 1;
static size_t last_cursor_row, last_cursor_column;
static size_t row, column;
static uint8_t color = (VGA_BLACK << 4) | VGA_LIGHT_GREY;

static uint16_t cell(char c)
{
    return (uint16_t)(uint8_t)c | ((uint16_t)color << 8);
}

/* Keep a RAM copy from the first clear. A graphics mode may make the legacy
   VGA text aperture unreadable, so a later handoff must not read from it. */
static void store(size_t index, uint16_t value)
{
    framebuffer_cells[index] = value;
    video[index] = value;
}
static void fb_redraw(void)
{
    if (fb_active)
        framebuffer_console_redraw(&fb_console, framebuffer_cells,
                                   cursor_visible ? (uint32_t)column : WIDTH,
                                   cursor_visible ? (uint32_t)row : HEIGHT);
}
static void fb_cell(size_t x, size_t y, int cursor)
{
    if (fb_active && x < WIDTH && y < HEIGHT)
        framebuffer_console_cell(&fb_console, (uint32_t)x, (uint32_t)y,
                                 framebuffer_cells[y * WIDTH + x], cursor);
}
int vga_attach_framebuffer(const struct splash_surface *surface)
{
    /* Initialize a temporary state so a failed rebind keeps the old console. */
    struct framebuffer_console next = {0};
    if (!shadow_ready || framebuffer_console_begin(&next, surface)) return -1;
    fb_console = next; video = framebuffer_cells; fb_active = 1;
    last_cursor_row = row; last_cursor_column = column;
    fb_redraw();
    return 0;
}
static void update_cursor(void)
{
    if (fb_active) {
        fb_cell(last_cursor_column, last_cursor_row, 0);
        fb_cell(column, row, cursor_visible);
        last_cursor_row = row; last_cursor_column = column;
        return;
    }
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
        store(i, framebuffer_cells[i + WIDTH]);
    for (size_t i = (HEIGHT - 1) * WIDTH; i < HEIGHT * WIDTH; ++i)
        store(i, cell(' '));
    row = HEIGHT - 1;
    fb_redraw();
}

void vga_set_color(uint8_t fg, uint8_t bg)
{
    /* Attribute bit 7 selects bright backgrounds instead of blinking. */
    if (!fb_active) {
        (void)inb(0x3DA); /* reset the attribute controller's flip-flop */
        outb(0x3C0, 0x10);
        uint8_t mode = inb(0x3C1);
        outb(0x3C0, (uint8_t)(mode & ~0x08u));
        (void)inb(0x3DA);
        outb(0x3C0, 0x20); /* re-enable display output */
    }
    color = (uint8_t)(((bg & 15u) << 4) | (fg & 15u));
    for (size_t i = 0; i < WIDTH * HEIGHT; ++i)
        store(i, (uint16_t)((framebuffer_cells[i] & 0xFFu) | ((uint16_t)color << 8)));
    fb_redraw();
}

void vga_set_text_color(uint8_t fg, uint8_t bg)
{
    color = (uint8_t)(((bg & 15u) << 4) | (fg & 15u));
}

uint8_t vga_get_color(void) { return color; }

void vga_draw_cell(unsigned int x, unsigned int y, char c, uint8_t fg, uint8_t bg)
{
    if (x >= WIDTH || y >= HEIGHT) return;
    uint8_t attribute = (uint8_t)(((bg & 15u) << 4) | (fg & 15u));
    store(y * WIDTH + x, (uint16_t)(uint8_t)c | ((uint16_t)attribute << 8));
    fb_cell(x, y, cursor_visible && x == column && y == row);
}

void vga_capture(struct vga_snapshot *snapshot)
{
    for (size_t i = 0; i < WIDTH * HEIGHT; ++i) snapshot->cells[i] = framebuffer_cells[i];
    snapshot->row = (uint8_t)row;
    snapshot->column = (uint8_t)column;
    snapshot->color = color;
}

void vga_restore(const struct vga_snapshot *snapshot)
{
    for (size_t i = 0; i < WIDTH * HEIGHT; ++i) store(i, snapshot->cells[i]);
    shadow_ready = 1;
    row = snapshot->row < HEIGHT ? snapshot->row : HEIGHT - 1;
    column = snapshot->column < WIDTH ? snapshot->column : WIDTH - 1;
    color = snapshot->color;
    fb_redraw();
    update_cursor();
}

void vga_cursor_visible(int visible)
{
    cursor_visible = !!visible;
    if (fb_active) { fb_cell(column, row, cursor_visible); return; }
    outb(0x3D4, 0x0A);
    uint8_t start = inb(0x3D5);
    outb(0x3D5, visible ? (uint8_t)(start & ~0x20u) : (uint8_t)(start | 0x20u));
}

void vga_clear(void)
{
    for (size_t i = 0; i < WIDTH * HEIGHT; ++i) store(i, cell(' '));
    shadow_ready = 1;
    row = column = 0;
    fb_redraw();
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
        store(row * WIDTH + column, cell(' '));
    } else if (c == '\t') {
        size_t spaces = 8 - (column % 8);
        while (spaces--) vga_putc(' ');
        return;
    } else {
        store(row * WIDTH + column, cell(c));
        if (++column == WIDTH) { column = 0; ++row; }
    }
    scroll();
    update_cursor();
}

void vga_puts(const char *s)
{
    while (*s) vga_putc(*s++);
}
