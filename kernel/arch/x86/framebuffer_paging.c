#include "framebuffer_paging.h"
#include <stdint.h>
#include <stddef.h>

#define PAGE_SIZE 4096u
#define PRESENT 1u
#define WRITABLE 2u
#define DEVICE_FLAGS (PRESENT | WRITABLE | 8u | 16u) /* PWT + PCD */
#define WINDOW_PDE (FRAMEBUFFER_WINDOW_BASE >> 22)

int framebuffer_paging_build(uint32_t *directory, uint32_t *tables, uint32_t tables_physical,
                             uint32_t physical, uint32_t size, uint32_t *virtual_address)
{
    if (!directory || !tables || !virtual_address || !tables_physical || (tables_physical & (PAGE_SIZE - 1u)) ||
        tables_physical > UINT32_MAX - (FRAMEBUFFER_TABLE_COUNT * PAGE_SIZE - 1u) ||
        physical < 128u * 1024u * 1024u || !size || size > FRAMEBUFFER_MAX_BYTES ||
        physical > UINT32_MAX - (size - 1u)) return -1;
    for (uint32_t i = 0; i < FRAMEBUFFER_TABLE_COUNT; ++i)
        if (directory[WINDOW_PDE + i] & PRESENT) return -1;
    uint32_t offset = physical & (PAGE_SIZE - 1u);
    uint32_t pages = (offset + size + PAGE_SIZE - 1u) / PAGE_SIZE;
    uint32_t used_tables = (pages + FRAMEBUFFER_TABLE_ENTRIES - 1u) / FRAMEBUFFER_TABLE_ENTRIES;
    uint32_t base = physical & ~(PAGE_SIZE - 1u);
    for (uint32_t i = 0; i < used_tables * FRAMEBUFFER_TABLE_ENTRIES; ++i)
        tables[i] = i < pages ? (base + i * PAGE_SIZE) | DEVICE_FLAGS : 0;
    for (uint32_t i = 0; i < used_tables; ++i)
        directory[WINDOW_PDE + i] = (tables_physical + i * PAGE_SIZE) | PRESENT | WRITABLE;
    *virtual_address = FRAMEBUFFER_WINDOW_BASE + offset;
    return 0;
}
void framebuffer_paging_share(uint32_t *destination, const uint32_t *source)
{
    for (uint32_t i = 0; i < FRAMEBUFFER_TABLE_COUNT; ++i)
        destination[WINDOW_PDE + i] = source[WINDOW_PDE + i];
}
