#include "framebuffer_console.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t get(const uint8_t *buffer, uint32_t pitch, uint32_t x, uint32_t y)
{
    const uint8_t *p = buffer + (size_t)y * pitch + x * 4u;
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16);
}
static void run(uint32_t w, uint32_t h, uint32_t scale)
{
    uint32_t pitch = w * 4u + 12u;
    size_t size = (size_t)pitch * h;
    uint8_t *mem = malloc(size + 32u); assert(mem); memset(mem, 0xa5, size + 32u);
    uint8_t *fb = mem + 16;
    struct splash_surface s = {fb, size, w, h, pitch};
    struct framebuffer_console con = {0};
    assert(framebuffer_console_begin(&con, &s) == 0 && con.scale == scale);
    assert(con.x == (w - 640u * scale) / 2 && con.y == (h - 400u * scale) / 2);
    assert(get(fb, pitch, 0, 0) == 0);
    /* Space renders a solid blue background; cursor renders white underline. */
    framebuffer_console_cell(&con, 0, 0, (uint16_t)(0x1fu << 8) | ' ', 1);
    assert(get(fb, pitch, con.x, con.y) == 0x0000aau);
    assert(get(fb, pitch, con.x, con.y + 15u * scale) == 0xffffffu);
    framebuffer_console_cell(&con, 0, 0, (uint16_t)(0x1fu << 8) | ' ', 0);
    assert(get(fb, pitch, con.x, con.y + 15u * scale) == 0x0000aau);
    /* The CP437 double-box top border used by the real VGA UI must draw. */
    framebuffer_console_cell(&con, 2, 1, (uint16_t)(0x07u << 8) | 0xcdu, 0);
    uint32_t white = 0, black = 0;
    for (uint32_t y = 0; y < 16u * scale; ++y)
        for (uint32_t x = 0; x < 8u * scale; ++x) {
            uint32_t c = get(fb, pitch, con.x + 16u * scale + x, con.y + 16u * scale + y);
            if (c == 0xaaaaaa) ++white;
            if (c == 0) ++black;
        }
    assert(white && black);
    uint16_t cells[FB_CONSOLE_COLS * FB_CONSOLE_ROWS];
    for (uint32_t i = 0; i < FB_CONSOLE_COLS * FB_CONSOLE_ROWS; ++i) cells[i] = 0x0720;
    cells[FB_CONSOLE_COLS * FB_CONSOLE_ROWS - 1] = 0x4f41;
    framebuffer_console_redraw(&con, cells, 79, 24);
    assert(get(fb, pitch, con.x + 79u * 8u * scale, con.y + 24u * 16u * scale + 15u * scale) == 0xffffffu);
    for (uint32_t y = 0; y < h; ++y) for (uint32_t x = w * 4; x < pitch; ++x) assert(fb[(size_t)y * pitch + x] == 0xa5);
    for (unsigned int i = 0; i < 16; ++i) assert(mem[i] == 0xa5 && mem[16 + size + i] == 0xa5);
    uint32_t before = get(fb, pitch, con.x, con.y);
    framebuffer_console_cell(&con, 80, 0, 0xffff, 1);
    framebuffer_console_cell(&con, 0, 25, 0xffff, 1);
    framebuffer_console_end(&con);
    framebuffer_console_cell(&con, 0, 0, 0xffff, 1);
    assert(get(fb, pitch, con.x, con.y) == before);
    free(mem);
}
int main(void)
{
    uint8_t data[64]; memset(data, 0xa5, sizeof(data));
    struct splash_surface bad = {data, sizeof(data), 640, 400, 2560};
    struct framebuffer_console con = {0};
    assert(framebuffer_console_begin(&con, &bad) < 0);
    for (unsigned int i = 0; i < sizeof(data); ++i) assert(data[i] == 0xa5);
    assert(framebuffer_console_begin(NULL, &bad) < 0);
    run(640, 400, 1); run(1024, 768, 1); run(1920, 1080, 2);
    puts("Framebuffer text console colors, cursor, CP437 and bounds tests passed");
}
