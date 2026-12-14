#include "tss.h"
#include <stdint.h>

struct tss {
    uint32_t previous, esp0, ss0, esp1, ss1, esp2, ss2, cr3, eip, eflags;
    uint32_t eax, ecx, edx, ebx, esp, ebp, esi, edi;
    uint32_t es, cs, ss, ds, fs, gs, ldt;
    uint16_t trap, iomap_base;
} __attribute__((packed));
extern uint8_t gdt_tss[];
static struct tss tss;
static uint8_t interrupt_stack[16384] __attribute__((aligned(16)));
void tss_init(void)
{
    uint32_t base = (uint32_t)&tss;
    uint32_t limit = sizeof(tss) - 1;
    tss.ss0 = 0x10;
    tss.esp0 = (uint32_t)(interrupt_stack + sizeof(interrupt_stack));
    tss.iomap_base = sizeof(tss); /* no I/O permission bitmap */
    gdt_tss[0] = (uint8_t)limit;
    gdt_tss[1] = (uint8_t)(limit >> 8);
    gdt_tss[2] = (uint8_t)base;
    gdt_tss[3] = (uint8_t)(base >> 8);
    gdt_tss[4] = (uint8_t)(base >> 16);
    gdt_tss[5] = 0x89; /* present, DPL 0, 32-bit available TSS */
    gdt_tss[6] = (uint8_t)((limit >> 16) & 0x0F);
    gdt_tss[7] = (uint8_t)(base >> 24);
    __asm__ volatile ("ltr %0" : : "r" ((uint16_t)0x28));
}
