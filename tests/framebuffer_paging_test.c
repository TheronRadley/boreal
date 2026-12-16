#include "framebuffer_paging.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define PDE (FRAMEBUFFER_WINDOW_BASE >> 22)
#define ENTRIES (FRAMEBUFFER_TABLE_COUNT * FRAMEBUFFER_TABLE_ENTRIES)
static uint32_t directory[1024], before_directory[1024], tables[ENTRIES], before_tables[ENTRIES], user[1024];
static void clear(void) { memset(directory, 0, sizeof(directory)); memset(tables, 0, sizeof(tables)); }
static void reject(uint32_t table_phys, uint32_t physical, uint32_t size)
{
    uint32_t result = 0x12345678u;
    memcpy(before_directory, directory, sizeof(directory)); memcpy(before_tables, tables, sizeof(tables));
    assert(framebuffer_paging_build(directory, tables, table_phys, physical, size, &result) == -1);
    assert(result == 0x12345678u && !memcmp(directory, before_directory, sizeof(directory)) &&
           !memcmp(tables, before_tables, sizeof(tables)));
}
int main(void)
{
    uint32_t result = 0;
    clear();
    reject(0, 0xe0000000u, 4096); reject(0x1001, 0xe0000000u, 4096);
    reject(0xfffff000u, 0xe0000000u, 4096); reject(0x1000, 0x07ffffffu, 4096);
    reject(0x1000, 0xe0000000u, 0); reject(0x1000, 0xe0000000u, FRAMEBUFFER_MAX_BYTES + 1);
    reject(0x1000, 0xfffff001u, 4096); reject(0x1000, 0xffffffffu, 2);
    assert(framebuffer_paging_build(NULL, tables, 0x1000, 0xe0000000u, 4096, &result) < 0);
    assert(framebuffer_paging_build(directory, NULL, 0x1000, 0xe0000000u, 4096, &result) < 0);
    assert(framebuffer_paging_build(directory, tables, 0x1000, 0xe0000000u, 4096, NULL) < 0);
    directory[PDE + FRAMEBUFFER_TABLE_COUNT - 1] = 1;
    reject(0x1000, 0xe0000000u, 4096);
    clear();
    assert(framebuffer_paging_build(directory, tables, 0x100000u, 0xe0000123u, 8192, &result) == 0);
    assert(result == FRAMEBUFFER_WINDOW_BASE + 0x123u);
    assert(directory[PDE] == 0x100003u && directory[PDE + 1] == 0);
    assert(tables[0] == 0xe000001bu && tables[1] == 0xe000101bu && tables[2] == 0xe000201bu && tables[3] == 0);
    /* Copied PDEs remain supervisor-only, and other user entries are untouched. */
    for (uint32_t i = 0; i < 1024; ++i) user[i] = 0xabcdef00u;
    framebuffer_paging_share(user, directory);
    for (uint32_t i = 0; i < 1024; ++i) {
        if (i >= PDE && i < PDE + FRAMEBUFFER_TABLE_COUNT) assert(user[i] == directory[i] && !(user[i] & 4u));
        else assert(user[i] == 0xabcdef00u);
    }
    reject(0x1000, 0xf0000000u, 4096); /* Already mapped. */
    clear();
    /* Maximum size with an unaligned start needs exactly 17 tables. */
    assert(framebuffer_paging_build(directory, tables, 0x100000u, 0x10000001u,
                                     FRAMEBUFFER_MAX_BYTES, &result) == 0);
    assert(result == FRAMEBUFFER_WINDOW_BASE + 1u);
    assert(directory[PDE + 16] == 0x110003u && tables[16384] == 0x1400001bu && tables[16385] == 0);
    for (uint32_t i = 0; i < 16385; ++i) assert((tables[i] & 0xfffu) == 0x1bu);
    clear();
    assert(framebuffer_paging_build(directory, tables, 0x1000, 0xfffff001u, 4095, &result) == 0);
    assert(tables[0] == 0xfffff01bu && tables[1] == 0);
    puts("Framebuffer page-table bounds, device flags, and shared supervisor mapping tests passed");
}
