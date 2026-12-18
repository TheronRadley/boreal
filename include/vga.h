#ifndef BOREAL_VGA_H
#define BOREAL_VGA_H

#include <stdint.h>

#define VGA_WIDTH 80u
#define VGA_HEIGHT 25u

struct vga_snapshot {
    uint16_t cells[VGA_WIDTH * VGA_HEIGHT];
    uint8_t row, column, color;
};

enum vga_color {
    VGA_BLACK, VGA_BLUE, VGA_GREEN, VGA_CYAN, VGA_RED, VGA_MAGENTA,
    VGA_BROWN, VGA_LIGHT_GREY, VGA_DARK_GREY, VGA_LIGHT_BLUE,
    VGA_LIGHT_GREEN, VGA_LIGHT_CYAN, VGA_LIGHT_RED, VGA_LIGHT_MAGENTA,
    VGA_LIGHT_BROWN, VGA_WHITE
};

struct splash_surface;
/* After vga_clear or vga_restore, attach an already mapped XRGB8888 display.
   Returns -1 without switching on
   failure. The caller must ensure the mapping remains valid and is not shared
   with an active splash renderer or VGA memory. Rebinding redraws the current
   console. The caller must serialize against interrupts and other rendering;
   attaching does not change video mode or restore a hardware text mode. */
int vga_attach_framebuffer(const struct splash_surface *surface);
void vga_set_color(uint8_t fg, uint8_t bg);
/* Set only the attribute used by subsequent output; do not recolor the screen. */
void vga_set_text_color(uint8_t fg, uint8_t bg);
uint8_t vga_get_color(void);
void vga_draw_cell(unsigned int x, unsigned int y, char c, uint8_t fg, uint8_t bg);
void vga_capture(struct vga_snapshot *snapshot);
void vga_restore(const struct vga_snapshot *snapshot);
void vga_cursor_visible(int visible);
void vga_clear(void);
void vga_putc(char c);
void vga_puts(const char *s);

#endif
