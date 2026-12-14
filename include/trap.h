#ifndef BOREAL_TRAP_H
#define BOREAL_TRAP_H
#include <stdint.h>
/* Stack order created by ENTER_C in irq.asm. Segment pushes occupy 4 bytes. */
struct trap_registers {
    uint32_t gs, fs, es, ds;
    uint32_t edi, esi, ebp, saved_esp, ebx, edx, ecx, eax;
};
#endif
