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
    cr0 |= 0x80010000u; /* paging and supervisor write-protect */
    __asm__ volatile ("mov %0, %%cr0" : : "r" (cr0) : "memory");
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
int paging_map_user(uint32_t virt, uint32_t phys, int writable)
{
    /* Reserve one PDE exclusively for the active user program. */
    if (virt < 0x80000000u || virt >= 0x80400000u) return -1;
    return map(virt, phys, 1, writable);
}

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
