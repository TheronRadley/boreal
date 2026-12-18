#include "framebuffer_console.h"
#include <stdint.h>
#include <stddef.h>

#define CELL_WIDTH 8u
#define CELL_HEIGHT 16u
#define MAX_DIMENSION 4096u
static const uint8_t font[256][8] = {
#include "font_cp437.inc"
};
/* VGA palette, with brown in place of dark yellow. */
static const uint32_t palette[16] = {
    0x000000, 0x0000aa, 0x00aa00, 0x00aaaa, 0xaa0000, 0xaa00aa, 0xaa5500, 0xaaaaaa,
    0x555555, 0x5555ff, 0x55ff55, 0x55ffff, 0xff5555, 0xff55ff, 0xffff55, 0xffffff
};
static void pixel(const struct splash_surface *surface, uint32_t x, uint32_t y, uint32_t color)
{
    volatile uint8_t *p = surface->pixels + (size_t)y * surface->pitch + (size_t)x * 4u;
    p[0] = (uint8_t)color; p[1] = (uint8_t)(color >> 8); p[2] = (uint8_t)(color >> 16); p[3] = 0;
}
int framebuffer_console_begin(struct framebuffer_console *console, const struct splash_surface *surface)
{
    if (!console) return -1;
    console->ready = 0;
    if (!surface || !surface->pixels || surface->width < FB_CONSOLE_COLS * CELL_WIDTH ||
        surface->height < FB_CONSOLE_ROWS * CELL_HEIGHT || surface->width > MAX_DIMENSION ||
        surface->height > MAX_DIMENSION || surface->pitch < surface->width * 4u ||
        (size_t)surface->pitch > surface->size / surface->height) return -1;
    console->surface = *surface;
    uint32_t sx = surface->width / (FB_CONSOLE_COLS * CELL_WIDTH);
    uint32_t sy = surface->height / (FB_CONSOLE_ROWS * CELL_HEIGHT);
    console->scale = sx < sy ? sx : sy;
    console->x = (surface->width - FB_CONSOLE_COLS * CELL_WIDTH * console->scale) / 2u;
    console->y = (surface->height - FB_CONSOLE_ROWS * CELL_HEIGHT * console->scale) / 2u;
    for (uint32_t y = 0; y < surface->height; ++y)
        for (uint32_t x = 0; x < surface->width; ++x) pixel(surface, x, y, 0);
    console->ready = 1;
    return 0;
}
void framebuffer_console_cell(struct framebuffer_console *console, uint32_t x, uint32_t y,
                              uint16_t cell, int cursor)
{
    if (!console || !console->ready || x >= FB_CONSOLE_COLS || y >= FB_CONSOLE_ROWS) return;
    uint32_t scale = console->scale, left = console->x + x * CELL_WIDTH * scale;
    uint32_t top = console->y + y * CELL_HEIGHT * scale;
    uint32_t foreground = palette[(cell >> 8) & 15u], background = palette[(cell >> 12) & 15u];
    uint8_t character = (uint8_t)cell;
    for (uint32_t cy = 0; cy < CELL_HEIGHT; ++cy) {
        uint8_t row = font[character][cy / 2u];
        for (uint32_t cx = 0; cx < CELL_WIDTH; ++cx) {
            uint32_t color = ((row >> cx) & 1u) || (cursor && cy >= 14u) ? foreground : background;
            for (uint32_t dy = 0; dy < scale; ++dy)
                for (uint32_t dx = 0; dx < scale; ++dx)
                    pixel(&console->surface, left + cx * scale + dx, top + cy * scale + dy, color);
        }
    }
}
void framebuffer_console_redraw(struct framebuffer_console *console, const uint16_t *cells,
                                uint32_t cursor_x, uint32_t cursor_y)
{
    if (!console || !console->ready || !cells) return;
    for (uint32_t y = 0; y < FB_CONSOLE_ROWS; ++y)
        for (uint32_t x = 0; x < FB_CONSOLE_COLS; ++x)
            framebuffer_console_cell(console, x, y, cells[y * FB_CONSOLE_COLS + x],
                                     x == cursor_x && y == cursor_y);
}
void framebuffer_console_end(struct framebuffer_console *console)
{
    if (console) console->ready = 0;
}
