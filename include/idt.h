#ifndef BOREAL_IDT_H
#define BOREAL_IDT_H

#include <stdint.h>
#include "trap.h"

typedef void (*irq_handler_t)(void);

void idt_init(void);
void irq_register_handler(uint8_t irq, irq_handler_t handler);
struct irq_frame {
    struct trap_registers regs;
    uint32_t irq, eip, cs, eflags, user_esp, user_ss;
};
int irq_dispatch(struct irq_frame *frame);
struct exception_frame {
    struct trap_registers regs;
    uint32_t vector, error, eip, cs, eflags, user_esp, user_ss;
};
int exception_dispatch(struct exception_frame *frame);

#endif
