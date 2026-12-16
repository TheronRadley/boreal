#include "vga.h"
#include "splash_raster.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

uint16_t test_vga_memory[VGA_WIDTH * VGA_HEIGHT];
static uint8_t pixels[640u * 400u * 4u];
static int io_count;
uint8_t inb(uint16_t port) { (void)port; ++io_count; return 0; }
void outb(uint16_t port, uint8_t value) { (void)port; (void)value; ++io_count; }
static uint32_t pixel(uint32_t x, uint32_t y)
{
    const uint8_t *p = pixels + (y * 640u + x) * 4u;
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16);
}
int main(void)
{
    struct splash_surface initial = {pixels, sizeof(pixels), 640, 400, 2560};
    assert(vga_attach_framebuffer(&initial) == -1); /* No shadow before clear. */
    vga_clear(); vga_puts("Hello");
    struct vga_snapshot before = {0}, after = {0};
    vga_capture(&before);
    struct splash_surface bad = {pixels, sizeof(pixels) - 1, 640, 400, 2560};
    assert(vga_attach_framebuffer(&bad) == -1);
    vga_capture(&after); assert(!memcmp(&before, &after, sizeof(before)));
    struct splash_surface good = {pixels, sizeof(pixels), 640, 400, 2560};
    /* Simulate a mode switch destroying the hardware text aperture. */
    memset(test_vga_memory, 0, sizeof(test_vga_memory));
    assert(vga_attach_framebuffer(&good) == 0);
    int old_io = io_count;
    assert(vga_attach_framebuffer(&bad) == -1);
    vga_capture(&after); assert(!memcmp(&before, &after, sizeof(before)));
    assert(pixel(5u * 8u, 15) == 0xaaaaaau); /* Cursor underline. */
    vga_cursor_visible(0); assert(pixel(5u * 8u, 15) == 0);
    vga_set_text_color(VGA_WHITE, VGA_BLUE);
    vga_putc(' ');
    assert(pixel(5u * 8u, 0) == 0x0000aau);
    vga_draw_cell(79, 24, ' ', VGA_WHITE, VGA_RED);
    assert(pixel(79u * 8u, 24u * 16u) == 0xaa0000u);
    vga_restore(&before);
    vga_capture(&after); assert(!memcmp(&before, &after, sizeof(before)));
    vga_cursor_visible(1); assert(pixel(5u * 8u, 15) == 0xaaaaaau);
    vga_set_color(VGA_LIGHT_BROWN, VGA_BLACK);
    for (int i = 0; i < 30; ++i) vga_putc('\n');
    vga_capture(&after); assert(after.row == 24 && after.column == 0);
    assert(io_count == old_io); /* No VGA port I/O after graphics handoff. */
    puts("VGA framebuffer handoff, cursor, restore and scroll tests passed");
}
