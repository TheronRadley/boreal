#include "timer.h"
#include "idt.h"
#include "io.h"

static volatile uint32_t ticks;
static void timer_irq(void) { ++ticks; }

void timer_init(void)
{
    const uint16_t divisor = (uint16_t)(1193182u / TIMER_HZ);
    outb(0x43, 0x36); /* channel 0, low/high byte, square wave */
    outb(0x40, (uint8_t)divisor);
    outb(0x40, (uint8_t)(divisor >> 8));
    irq_register_handler(0, timer_irq);
}

uint32_t timer_ticks(void) { return ticks; }
