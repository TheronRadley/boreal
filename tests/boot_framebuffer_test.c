#include "boot_framebuffer.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static void put32(uint8_t *p, uint32_t n)
{
    for (unsigned int i = 0; i < 4; ++i) p[i] = (uint8_t)(n >> (8u * i));
}
static void valid_info(uint8_t *p)
{
    memset(p, 0, 116); put32(p, 1u << 12);
    put32(p + 88, 0xe0000000u); put32(p + 96, 4096);
    put32(p + 100, 1024); put32(p + 104, 768);
    p[108] = 32; p[109] = 1;
    p[110] = 16; p[111] = 8; p[112] = 8; p[113] = 8; p[114] = 0; p[115] = 8;
}
static void rejected(const uint8_t *p, size_t len)
{
    struct boot_framebuffer out = {1, 2, 3, 4, 5}, sentinel = out;
    assert(boot_framebuffer_parse(p, len, &out) == -1);
    assert(!memcmp(&out, &sentinel, sizeof(out)));
}
int main(void)
{
    uint8_t p[116]; valid_info(p);
    struct boot_framebuffer fb;
    assert(boot_framebuffer_parse(p, sizeof(p), &fb) == 0);
    assert(fb.address == 0xe0000000u && fb.size == 4096u * 768u && fb.width == 1024 && fb.height == 768 && fb.pitch == 4096);
    for (size_t i = 0; i < sizeof(p); ++i) rejected(p, i);
    rejected(NULL, sizeof(p)); assert(boot_framebuffer_parse(p, sizeof(p), NULL) < 0);
    valid_info(p); put32(p, 0); rejected(p, sizeof(p));
    valid_info(p); put32(p + 92, 1); rejected(p, sizeof(p));
    valid_info(p); put32(p + 88, 0xfffff000u); rejected(p, sizeof(p));
    valid_info(p); put32(p + 88, 0x000a0000u); rejected(p, sizeof(p));
    valid_info(p); put32(p + 88, 0xffd00000u); assert(boot_framebuffer_parse(p, sizeof(p), &fb) == 0);
    valid_info(p); put32(p + 96, 4095); rejected(p, sizeof(p));
    valid_info(p); put32(p + 96, 0xffffffffu); rejected(p, sizeof(p));
    valid_info(p); put32(p + 100, 0xffffffffu); rejected(p, sizeof(p));
    valid_info(p); put32(p + 104, 0); rejected(p, sizeof(p));
    valid_info(p); p[108] = 24; rejected(p, sizeof(p));
    valid_info(p); p[109] = 2; rejected(p, sizeof(p));
    uint32_t address = 0, size = 0;
    assert(boot_framebuffer_region(p, sizeof(p), &address, &size) == 0);
    assert(address == 0xe0000000u && size == 4096u * 768u);
    put32(p + 96, 0xffffffffu);
    assert(boot_framebuffer_region(p, sizeof(p), &address, &size) < 0);
    assert(address == 0xe0000000u && size == 4096u * 768u);
    for (int n = 110; n <= 115; ++n) { valid_info(p); p[n] ^= 1; rejected(p, sizeof(p)); }
    puts("Multiboot framebuffer validation and overflow tests passed");
}
