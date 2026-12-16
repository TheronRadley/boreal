#include "paging.h"
#include "framebuffer_paging.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define FRAME_SIZE 4096u
#define FRAME_COUNT 12u
static uint8_t frames[FRAME_COUNT][FRAME_SIZE] __attribute__((aligned(FRAME_SIZE)));
static uint8_t allocated[FRAME_COUNT];
static unsigned int live;
uint32_t *paging_test_directory(void);
uint32_t frame_alloc(void)
{
    for (unsigned int i = 0; i < FRAME_COUNT; ++i) if (!allocated[i]) {
        uintptr_t address = (uintptr_t)frames[i]; assert(address <= UINT32_MAX);
        allocated[i] = 1; ++live; return (uint32_t)address;
    }
    return 0;
}
void frame_free(uint32_t address)
{
    for (unsigned int i = 0; i < FRAME_COUNT; ++i) if ((uintptr_t)frames[i] == address) {
        assert(allocated[i]); allocated[i] = 0; --live; return;
    }
    assert(!"unexpected free of a shared or unknown page table");
}
static void late_mapping_refused(void)
{
    uint32_t space = paging_space_create(), address = 0xabcdu;
    assert(space && live == 1);
    assert(paging_map_framebuffer(0xe0001000u, 4096, &address) < 0 && address == 0xabcdu);
    paging_space_destroy(space); assert(live == 0);
    /* The one-time initialization window stays closed after a space existed. */
    assert(paging_map_framebuffer(0xe0001000u, 4096, &address) < 0);
}
static void shared_mapping(void)
{
    const uint32_t index = FRAMEBUFFER_WINDOW_BASE >> 22;
    uint32_t mapped = 0xabcdu, *kernel = paging_test_directory();
    assert(paging_map_framebuffer(0xe0000000u, 4096, NULL) < 0);
    assert(paging_map_framebuffer(0x07fff000u, 4096, &mapped) < 0 && mapped == 0xabcdu);
    assert(paging_map(FRAMEBUFFER_WINDOW_BASE, 0x1000) < 0);
    assert(paging_unmap(FRAMEBUFFER_WINDOW_BASE) < 0);
    assert(paging_map_framebuffer(0xe0000123u, 8192, &mapped) == 0);
    assert(mapped == FRAMEBUFFER_WINDOW_BASE + 0x123u && live == 0);
    uint32_t entry = kernel[index]; assert((entry & 0xfffu) == 3u);
    uint32_t *table = (uint32_t *)(uintptr_t)(entry & ~4095u);
    assert(table[0] == 0xe000001bu && table[2] == 0xe000201bu);
    assert(paging_map_framebuffer(0xe0000000u, 4096, &mapped) < 0);
    assert(paging_unmap(FRAMEBUFFER_WINDOW_BASE) < 0);
    uint32_t first = paging_space_create(), second = paging_space_create();
    assert(first && second && live == 2);
    uint32_t *a = (uint32_t *)(uintptr_t)first, *b = (uint32_t *)(uintptr_t)second;
    for (uint32_t i = 0; i < FRAMEBUFFER_TABLE_COUNT; ++i) {
        assert(a[index + i] == kernel[index + i] && b[index + i] == kernel[index + i]);
        assert(!(a[index + i] & 4u));
    }
    assert(!paging_space_readable(first, mapped, 4) && !paging_space_writable(first, mapped, 4));
    uint32_t user_frame = frame_alloc(); assert(user_frame);
    assert(paging_space_map_user(first, 0x80000000u, user_frame, 1) == 0);
    assert(paging_space_readable(first, 0x80000000u, 4));
    assert(paging_space_writable(first, 0x80000000u, 4));
    paging_space_activate(first);
    paging_space_destroy(first); /* Active directory must not be freed. */
    assert(live == 4);
    paging_activate_kernel();
    paging_space_destroy(first); paging_space_destroy(second); frame_free(user_frame);
    assert(live == 0 && kernel[index] == entry && table[0] == 0xe000001bu);
    /* Ordinary kernel dynamic mappings still work outside the reserved window. */
    uint32_t frame = frame_alloc(); assert(frame);
    assert(paging_map(0x40000000u, frame) == 0 && live == 2);
    assert(paging_map(0x40000000u, frame) < 0);
    assert(paging_unmap(0x40000000u) == 0 && live == 1);
    frame_free(frame); assert(live == 0);
}
int main(int argc, char **argv)
{
    paging_init();
    if (argc > 1 && !strcmp(argv[1], "late")) late_mapping_refused(); else shared_mapping();
    puts("Kernel framebuffer paging integration tests passed");
}
