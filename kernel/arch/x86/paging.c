#include "paging.h"
#include "memory.h"
#include <stdint.h>

#define PAGE_SIZE 4096u
#define PRESENT 1u
#define WRITABLE 2u
#define USER 4u
#define IDENTITY_TABLES 32u /* 128 MiB */
#define DYNAMIC_START 0x40000000u

static uint32_t directory[1024] __attribute__((aligned(PAGE_SIZE)));
static uint32_t identity[IDENTITY_TABLES][1024] __attribute__((aligned(PAGE_SIZE)));

void paging_init(void)
{
    for (uint32_t i = 0; i < IDENTITY_TABLES; ++i) {
        for (uint32_t j = 0; j < 1024; ++j)
            identity[i][j] = ((i * 1024u + j) * PAGE_SIZE) | PRESENT | WRITABLE;
        directory[i] = (uint32_t)identity[i] | PRESENT | WRITABLE;
    }
    identity[0][0] = 0; /* catch null-pointer dereferences */
    __asm__ volatile ("mov %0, %%cr3" : : "r" ((uint32_t)directory) : "memory");
    uint32_t cr0;
    __asm__ volatile ("mov %%cr0, %0" : "=r" (cr0));
    cr0 |= 0x8001000Cu; /* paging, write-protect, and disabled FPU (EM/TS) */
    __asm__ volatile ("mov %0, %%cr0" : : "r" (cr0) : "memory");
    /* No FPU/SIMD state switching exists yet; trap x87 and disable SSE/XSAVE. */
    uint32_t cr4;
    __asm__ volatile ("mov %%cr4, %0" : "=r" (cr4));
    cr4 &= ~((1u << 9) | (1u << 10) | (1u << 18));
    __asm__ volatile ("mov %0, %%cr4" : : "r" (cr4) : "memory");
}

static int map(uint32_t virt, uint32_t phys, int user, int writable)
{
    if (virt < DYNAMIC_START || (virt & 4095u) || (phys & 4095u)) return -1;
    uint32_t pde = virt >> 22, pte = (virt >> 12) & 1023u;
    uint32_t *table;
    if (!(directory[pde] & PRESENT)) {
        uint32_t frame = frame_alloc();
        if (!frame) return -1;
        table = (uint32_t *)frame;
        for (uint32_t i = 0; i < 1024; ++i) table[i] = 0;
        directory[pde] = frame | PRESENT | WRITABLE | (user ? USER : 0);
    } else {
        if (!!(directory[pde] & USER) != !!user) return -1;
        table = (uint32_t *)(directory[pde] & ~4095u);
    }
    if (table[pte] & PRESENT) return -1;
    table[pte] = phys | PRESENT | (writable ? WRITABLE : 0) | (user ? USER : 0);
    __asm__ volatile ("invlpg (%0)" : : "r" (virt) : "memory");
    return 0;
}

int paging_map(uint32_t virt, uint32_t phys) { return map(virt, phys, 0, 1); }

int paging_unmap(uint32_t virt)
{
    if (virt < DYNAMIC_START || (virt & 4095u)) return -1;
    uint32_t pde = virt >> 22, pte = (virt >> 12) & 1023u;
    if (!(directory[pde] & PRESENT)) return -1;
    uint32_t *table = (uint32_t *)(directory[pde] & ~4095u);
    if (!(table[pte] & PRESENT)) return -1;
    table[pte] = 0;
    __asm__ volatile ("invlpg (%0)" : : "r" (virt) : "memory");
    for (uint32_t i = 0; i < 1024; ++i) if (table[i] & PRESENT) return 0;
    directory[pde] = 0;
    frame_free((uint32_t)table);
    return 0;
}

/* A user address space gets its own directory and user page tables; only the
   immutable supervisor identity-map entries are shared with the kernel. */
uint32_t paging_space_create(void)
{
    uint32_t space = frame_alloc();
    if (!space) return 0;
    uint32_t *dir = (uint32_t *)space;
    for (uint32_t i = 0; i < 1024; ++i) dir[i] = i < IDENTITY_TABLES ? directory[i] : 0;
    return space;
}

int paging_space_map_user(uint32_t space, uint32_t virt, uint32_t phys, int writable)
{
    if (!space || (space & 4095u) || virt < 0x80000000u || virt >= 0x80400000u ||
        (virt & 4095u) || (phys & 4095u)) return -1;
    uint32_t *dir = (uint32_t *)space;
    uint32_t pde = virt >> 22, pte = (virt >> 12) & 1023u;
    uint32_t *table;
    if (!(dir[pde] & PRESENT)) {
        uint32_t frame = frame_alloc();
        if (!frame) return -1;
        table = (uint32_t *)frame;
        for (uint32_t i = 0; i < 1024; ++i) table[i] = 0;
        dir[pde] = frame | PRESENT | WRITABLE | USER;
    } else {
        if (!(dir[pde] & USER)) return -1;
        table = (uint32_t *)(dir[pde] & ~4095u);
    }
    if (table[pte] & PRESENT) return -1;
    table[pte] = phys | PRESENT | USER | (writable ? WRITABLE : 0);
    return 0; /* address space is not active during construction */
}

static int space_accessible(uint32_t space, uint32_t address, uint32_t length, int write)
{
    const uint32_t start = 0x80000000u, end = 0x80400000u;
    if (!space || address < start || address > end || length > end - address) return 0;
    if (!length) return 1;
    uint32_t *dir = (uint32_t *)space;
    uint32_t flags = PRESENT | USER | (write ? WRITABLE : 0);
    uint32_t last = address + length - 1u;
    uint32_t page = address & ~4095u;
    for (;;) {
        uint32_t entry = dir[page >> 22];
        if ((entry & flags) != flags) return 0;
        uint32_t *table = (uint32_t *)(entry & ~4095u);
        if ((table[(page >> 12) & 1023u] & flags) != flags) return 0;
        if (page == (last & ~4095u)) return 1;
        page += PAGE_SIZE;
    }
}

int paging_space_readable(uint32_t space, uint32_t address, uint32_t length)
{
    return space_accessible(space, address, length, 0);
}
int paging_space_writable(uint32_t space, uint32_t address, uint32_t length)
{
    return space_accessible(space, address, length, 1);
}

void paging_space_activate(uint32_t space)
{
    __asm__ volatile ("mov %0, %%cr3" : : "r" (space) : "memory");
}
void paging_activate_kernel(void)
{
    paging_space_activate((uint32_t)directory);
}
void paging_space_destroy(uint32_t space)
{
    if (!space) return;
    uint32_t active;
    __asm__ volatile ("mov %%cr3, %0" : "=r" (active));
    if (active == space) return; /* Never free the active directory. */
    uint32_t *dir = (uint32_t *)space;
    /* Only the dedicated user PDE can be allocated by space_map_user. */
    if (dir[0x80000000u >> 22] & PRESENT)
        frame_free(dir[0x80000000u >> 22] & ~4095u);
    frame_free(space);
}
