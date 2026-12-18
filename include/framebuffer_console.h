#ifndef BOREAL_FRAMEBUFFER_CONSOLE_H
#define BOREAL_FRAMEBUFFER_CONSOLE_H
#include "splash_raster.h"
#include <stdint.h>

/* Rasterizes existing VGA character/attribute cells onto an already mapped
   XRGB8888 surface. This does not access VGA hardware or retain cell state. */
#define FB_CONSOLE_COLS 80u
#define FB_CONSOLE_ROWS 25u
struct framebuffer_console {
    struct splash_surface surface;
    uint32_t x, y, scale;
    int ready;
};
/* Clear and center an 80x25 console. Reject invalid surfaces before writing. */
int framebuffer_console_begin(struct framebuffer_console *console, const struct splash_surface *surface);
/* Redraw one cell; cursor adds an underline. Out-of-range coordinates are ignored. */
void framebuffer_console_cell(struct framebuffer_console *console, uint32_t x, uint32_t y,
                              uint16_t cell, int cursor);
/* Draw a complete snapshot. A cursor outside the grid is hidden. */
void framebuffer_console_redraw(struct framebuffer_console *console, const uint16_t *cells,
                                uint32_t cursor_x, uint32_t cursor_y);
void framebuffer_console_end(struct framebuffer_console *console);
#endif
