#ifndef BOREAL_USER_H
#define BOREAL_USER_H
#include <stddef.h>
#include <stdint.h>
struct syscall_frame {
    uint32_t edi, esi, ebp, saved_esp, ebx, edx, ecx, eax;
    uint32_t eip, cs, eflags, user_esp, user_ss;
};
void user_run_builtin(const char *name);
void user_run_hex(const char *path);
void user_run_elf(const char *path);
void user_install_example(void);
int user_active(void);
int user_timeout_check(void);
void user_fault(uint32_t vector, uint32_t error, uint32_t eip);
int syscall_dispatch(struct syscall_frame *frame);
#endif
