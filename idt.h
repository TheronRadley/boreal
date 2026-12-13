#ifndef BOREAL_IDT_H
#define BOREAL_IDT_H

#include <stdint.h>

typedef void (*irq_handler_t)(void);

void idt_init(void);
void irq_register_handler(uint8_t irq, irq_handler_t handler);
void irq_dispatch(uint32_t irq);
struct exception_frame {
    uint32_t edi, esi, ebp, saved_esp, ebx, edx, ecx, eax;
    uint32_t vector, error, eip, cs, eflags;
};
void exception_dispatch(const struct exception_frame *frame);

#endif
