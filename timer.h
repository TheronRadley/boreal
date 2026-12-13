#ifndef BOREAL_TIMER_H
#define BOREAL_TIMER_H
#include <stdint.h>
#define TIMER_HZ 100u
void timer_init(void);
uint32_t timer_ticks(void);
#endif
