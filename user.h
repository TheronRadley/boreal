#ifndef BOREAL_USER_H
#define BOREAL_USER_H
#include <stddef.h>
#include <stdint.h>
#include "trap.h"
struct syscall_frame {
    struct trap_registers regs;
    uint32_t eip, cs, eflags, user_esp, user_ss;
};
void user_run_builtin(const char *name);
void user_run_hex(const char *path);
void user_run_elf(const char *path);
void user_install_example(void);
void user_run_parallel(char *args);
int user_active(void);
struct irq_frame;
struct exception_frame;
int user_timer_interrupt(struct irq_frame *frame);
int user_fault(struct exception_frame *frame);
int syscall_dispatch(struct syscall_frame *frame);
#endif
