#include "idt.h"
#include "io.h"
#include "vga.h"
#include "console.h"
#include "user.h"
#include <stddef.h>

/* Keep C layouts in sync with irq.asm's 32-bit push/iret frames. */
typedef char trap_layout_check[(sizeof(struct trap_registers) == 48) ? 1 : -1];
typedef char irq_layout_check[(offsetof(struct irq_frame, eip) == 52 && offsetof(struct irq_frame, user_ss) == 68) ? 1 : -1];
typedef char exception_layout_check[(offsetof(struct exception_frame, eip) == 56 && offsetof(struct exception_frame, user_ss) == 72) ? 1 : -1];
typedef char syscall_layout_check[(offsetof(struct syscall_frame, eip) == 48 && offsetof(struct syscall_frame, user_ss) == 64) ? 1 : -1];

struct idt_entry {
    uint16_t offset_low;
    uint16_t selector;
    uint8_t zero;
    uint8_t flags;
    uint16_t offset_high;
} __attribute__((packed));

struct idt_pointer {
    uint16_t limit;
    uint32_t base;
} __attribute__((packed));

static struct idt_entry idt[256];
static irq_handler_t handlers[16];

#define DECL_IRQ(n) extern void irq##n(void)
DECL_IRQ(0); DECL_IRQ(1); DECL_IRQ(2); DECL_IRQ(3);
DECL_IRQ(4); DECL_IRQ(5); DECL_IRQ(6); DECL_IRQ(7);
DECL_IRQ(8); DECL_IRQ(9); DECL_IRQ(10); DECL_IRQ(11);
DECL_IRQ(12); DECL_IRQ(13); DECL_IRQ(14); DECL_IRQ(15);
#define DECL_ISR(n) extern void isr##n(void)
DECL_ISR(0); DECL_ISR(1); DECL_ISR(2); DECL_ISR(3);
DECL_ISR(4); DECL_ISR(5); DECL_ISR(6); DECL_ISR(7);
DECL_ISR(8); DECL_ISR(9); DECL_ISR(10); DECL_ISR(11);
DECL_ISR(12); DECL_ISR(13); DECL_ISR(14); DECL_ISR(15);
DECL_ISR(16); DECL_ISR(17); DECL_ISR(18); DECL_ISR(19);
DECL_ISR(20); DECL_ISR(21); DECL_ISR(22); DECL_ISR(23);
DECL_ISR(24); DECL_ISR(25); DECL_ISR(26); DECL_ISR(27);
DECL_ISR(28); DECL_ISR(29); DECL_ISR(30); DECL_ISR(31);
extern void isr_default(void);
extern void syscall_entry(void);

static void set_gate(unsigned int vector, void (*entry)(void))
{
    uint32_t address = (uint32_t)entry;
    idt[vector].offset_low = (uint16_t)address;
    idt[vector].selector = 0x08;
    idt[vector].zero = 0;
    idt[vector].flags = 0x8E; /* present, ring 0, 32-bit interrupt gate */
    idt[vector].offset_high = (uint16_t)(address >> 16);
}

static void pic_remap(void)
{
    /* Mask all IRQs during initialization. */
    outb(0x21, 0xFF); outb(0xA1, 0xFF);
    outb(0x20, 0x11); io_wait();
    outb(0xA0, 0x11); io_wait();
    outb(0x21, 0x20); io_wait();
    outb(0xA1, 0x28); io_wait();
    outb(0x21, 0x04); io_wait();
    outb(0xA1, 0x02); io_wait();
    outb(0x21, 0x01); io_wait();
    outb(0xA1, 0x01); io_wait();
    outb(0x21, 0xFF);
    outb(0xA1, 0xFF);
}

void idt_init(void)
{
    static void (*const exceptions[32])(void) = {
        isr0, isr1, isr2, isr3, isr4, isr5, isr6, isr7,
        isr8, isr9, isr10, isr11, isr12, isr13, isr14, isr15,
        isr16, isr17, isr18, isr19, isr20, isr21, isr22, isr23,
        isr24, isr25, isr26, isr27, isr28, isr29, isr30, isr31
    };
    static void (*const irqs[16])(void) = {
        irq0, irq1, irq2, irq3, irq4, irq5, irq6, irq7,
        irq8, irq9, irq10, irq11, irq12, irq13, irq14, irq15
    };
    for (unsigned int i = 0; i < 256; ++i) set_gate(i, isr_default);
    for (unsigned int i = 0; i < 32; ++i) set_gate(i, exceptions[i]);
    for (unsigned int i = 0; i < 16; ++i) set_gate(i + 0x20, irqs[i]);
    set_gate(0x80, syscall_entry);
    idt[0x80].flags = 0xEE; /* DPL 3 interrupt gate */
    pic_remap();
    struct idt_pointer pointer = { (uint16_t)(sizeof(idt) - 1), (uint32_t)idt };
    __asm__ volatile ("lidt %0" : : "m" (pointer));
}

void irq_register_handler(uint8_t irq, irq_handler_t handler)
{
    if (irq >= 16) return;
    handlers[irq] = handler;
    uint16_t port = irq < 8 ? 0x21 : 0xA1;
    uint8_t bit = (uint8_t)(1u << (irq & 7));
    uint8_t mask = inb(port);
    outb(port, handler ? (uint8_t)(mask & ~bit) : (uint8_t)(mask | bit));
    if (irq >= 8 && handler) outb(0x21, (uint8_t)(inb(0x21) & ~(1u << 2)));
}

int irq_dispatch(struct irq_frame *frame)
{
    uint32_t irq = frame->irq;
    if (irq >= 16) return 0;
    /* A spurious IRQ7 needs no EOI; a spurious IRQ15 only acknowledges the
       master's cascade line. Read the PIC in-service register to distinguish. */
    if (irq == 7 || irq == 15) {
        uint16_t port = irq == 7 ? 0x20 : 0xA0;
        outb(port, 0x0B);
        if (!(inb(port) & 0x80)) {
            if (irq == 15) outb(0x20, 0x20);
            return 0;
        }
    }
    if (handlers[irq]) handlers[irq]();
    if (irq >= 8) outb(0xA0, 0x20);
    outb(0x20, 0x20);
    return irq == 0 && (frame->cs & 3u) == 3u && user_timer_interrupt(frame);
}

int exception_dispatch(struct exception_frame *frame)
{
    __asm__ volatile ("cli");
    if ((frame->cs & 3u) == 3u && user_active()) {
        return user_fault(frame);
    }
    vga_puts("\nCPU exception "); console_hex(frame->vector);
    vga_puts(" error "); console_hex(frame->error);
    vga_puts("\nEIP "); console_hex(frame->eip);
    vga_puts(" CS "); console_hex(frame->cs);
    vga_puts(" EFLAGS "); console_hex(frame->eflags);
    vga_puts("\nEAX "); console_hex(frame->regs.eax);
    vga_puts(" EBX "); console_hex(frame->regs.ebx);
    vga_puts(" ECX "); console_hex(frame->regs.ecx);
    vga_puts(" EDX "); console_hex(frame->regs.edx);
    vga_puts("\nESI "); console_hex(frame->regs.esi);
    vga_puts(" EDI "); console_hex(frame->regs.edi);
    vga_puts(" EBP "); console_hex(frame->regs.ebp);
    if (frame->vector == 14) {
        uint32_t address;
        __asm__ volatile ("mov %%cr2, %0" : "=r" (address));
        vga_puts("\nFault address "); console_hex(address);
    }
    vga_puts("\nSystem halted.\n");
    for (;;) __asm__ volatile ("hlt");
}
